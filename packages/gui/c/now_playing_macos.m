#if __has_include(<MediaPlayer/MediaPlayer.h>)
#include "now_playing.h"
#import <Cocoa/Cocoa.h>
#import <MediaPlayer/MediaPlayer.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>

enum { ORDERS_KEPT = 16 };

static struct {
    pthread_mutex_t lock;
    BymNowOrder orders[ORDERS_KEPT];
    uint32_t count, allows;
    int32_t wake_fd;
} desk = { .lock = PTHREAD_MUTEX_INITIALIZER, .wake_fd = -1 };

static NSMutableArray<void (^)(void)> *removals;
static MPMediaItemArtwork *artwork;

static BOOL push_order(uint32_t kind, uint32_t needs, uint64_t pos_ms) {
    pthread_mutex_lock(&desk.lock);
    BOOL taken = desk.wake_fd >= 0 && (desk.allows & needs) && desk.count < ORDERS_KEPT;
    if (taken) {
        desk.orders[desk.count++] = (BymNowOrder){ .pos_ms = pos_ms, .kind = kind };
        ssize_t rung = write(desk.wake_fd, "", 1);
        (void)rung;
    }
    pthread_mutex_unlock(&desk.lock);
    return taken;
}

static MPRemoteCommandHandlerStatus answer(BOOL taken) {
    return taken ? MPRemoteCommandHandlerStatusSuccess : MPRemoteCommandHandlerStatusCommandFailed;
}

static void wire(MPRemoteCommand *command, MPRemoteCommandHandlerStatus (^handler)(MPRemoteCommandEvent *)) {
    id target = [command addTargetWithHandler:handler];
    [removals addObject:^{
        [command removeTarget:target];
        command.enabled = NO;
    }];
}

static void wire_plain(MPRemoteCommand *command, uint32_t kind, uint32_t needs) {
    wire(command, ^(MPRemoteCommandEvent *event) {
        (void)event;
        return answer(push_order(kind, needs, 0));
    });
}

static MPRemoteCommandHandlerStatus seek_to(NSTimeInterval at) {
    if (!isfinite(at) || at < 0 || at > 1e9) return MPRemoteCommandHandlerStatusCommandFailed;
    return answer(push_order(BYM_ORDER_SEEK, BYM_CAN_SEEK, (uint64_t)llround(at * 1000)));
}

static void set_wake(int32_t fd) {
    pthread_mutex_lock(&desk.lock);
    desk.wake_fd = fd;
    desk.count = 0;
    desk.allows = 0;
    pthread_mutex_unlock(&desk.lock);
}

static void set_allows(uint32_t allows) {
    pthread_mutex_lock(&desk.lock);
    desk.allows = allows;
    pthread_mutex_unlock(&desk.lock);
    MPRemoteCommandCenter *commands = MPRemoteCommandCenter.sharedCommandCenter;
    commands.nextTrackCommand.enabled = (allows & BYM_CAN_NEXT) != 0;
    commands.previousTrackCommand.enabled = (allows & BYM_CAN_PREV) != 0;
    commands.changePlaybackPositionCommand.enabled = (allows & BYM_CAN_SEEK) != 0;
}

int32_t bym_now_open(int32_t wake_fd) {
    @autoreleasepool {
        bym_now_close();
        set_wake(wake_fd);
        removals = [NSMutableArray array];
        MPRemoteCommandCenter *commands = MPRemoteCommandCenter.sharedCommandCenter;
        wire_plain(commands.playCommand, BYM_ORDER_PLAY, BYM_CAN_PLAY);
        wire_plain(commands.pauseCommand, BYM_ORDER_PAUSE, BYM_CAN_PLAY);
        wire_plain(commands.togglePlayPauseCommand, BYM_ORDER_TOGGLE, BYM_CAN_PLAY);
        wire_plain(commands.nextTrackCommand, BYM_ORDER_NEXT, BYM_CAN_NEXT);
        wire_plain(commands.previousTrackCommand, BYM_ORDER_PREV, BYM_CAN_PREV);
        wire(commands.changePlaybackPositionCommand, ^(MPRemoteCommandEvent *event) {
            return seek_to(((MPChangePlaybackPositionCommandEvent *)event).positionTime);
        });
        commands.playCommand.enabled = YES;
        commands.pauseCommand.enabled = YES;
        commands.togglePlayPauseCommand.enabled = YES;
        set_allows(0);
        return 1;
    }
}

static void clear_center(void) {
    artwork = nil;
    MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
    center.nowPlayingInfo = nil;
    center.playbackState = MPNowPlayingPlaybackStateStopped;
}

void bym_now_close(void) {
    @autoreleasepool {
        if (!removals) return;
        set_wake(-1);
        for (void (^removal)(void) in removals) removal();
        removals = nil;
        clear_center();
    }
}

static NSString *text_of(const uint8_t *bytes, size_t len) {
    if (!len) return @"";
    return [[NSString alloc] initWithBytes:bytes length:len encoding:NSUTF8StringEncoding] ?: @"";
}

static MPNowPlayingPlaybackState playback_of(uint32_t state) {
    return state == BYM_NOW_PAUSED ? MPNowPlayingPlaybackStatePaused : MPNowPlayingPlaybackStatePlaying;
}

void bym_now_show(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                  const uint8_t *album, size_t album_len, const BymNowFacts *facts) {
    @autoreleasepool {
        if (!removals) return;
        set_allows(facts->allows);
        if (facts->state == BYM_NOW_STOPPED) return clear_center();
        NSMutableDictionary<NSString *, id> *info = [@{
            MPNowPlayingInfoPropertyMediaType : @(MPNowPlayingInfoMediaTypeAudio),
            MPMediaItemPropertyTitle : text_of(title, title_len),
            MPMediaItemPropertyArtist : text_of(artist, artist_len),
            MPMediaItemPropertyAlbumTitle : text_of(album, album_len),
            MPNowPlayingInfoPropertyElapsedPlaybackTime : @(facts->pos_ms / 1000.0),
            MPNowPlayingInfoPropertyPlaybackRate : @(facts->state == BYM_NOW_PLAYING ? 1.0 : 0.0),
            MPNowPlayingInfoPropertyDefaultPlaybackRate : @1.0,
        } mutableCopy];
        if (facts->dur_ms) info[MPMediaItemPropertyPlaybackDuration] = @(facts->dur_ms / 1000.0);
        if (artwork) info[MPMediaItemPropertyArtwork] = artwork;
        MPNowPlayingInfoCenter *center = MPNowPlayingInfoCenter.defaultCenter;
        center.nowPlayingInfo = info;
        center.playbackState = playback_of(facts->state);
    }
}

static NSImage *image_of(const uint8_t *rgba, uint32_t side) {
    NSData *pixels = [NSData dataWithBytes:rgba length:(size_t)side * side * 4];
    CGDataProviderRef source = CGDataProviderCreateWithCFData((__bridge CFDataRef)pixels);
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef picture = CGImageCreate(side, side, 8, 32, (size_t)side * 4, space, (CGBitmapInfo)kCGImageAlphaLast, source, NULL, true, kCGRenderingIntentDefault);
    NSImage *image = picture ? [[NSImage alloc] initWithCGImage:picture size:NSMakeSize(side, side)] : nil;
    CGImageRelease(picture);
    CGColorSpaceRelease(space);
    CGDataProviderRelease(source);
    return image;
}

void bym_now_art(const uint8_t *rgba, size_t len, uint32_t side) {
    @autoreleasepool {
        artwork = nil;
        if (!side || len != (size_t)side * side * 4) return;
        NSImage *image = image_of(rgba, side);
        if (!image) return;
        artwork = [[MPMediaItemArtwork alloc] initWithBoundsSize:image.size
                                                  requestHandler:^NSImage *(CGSize size) {
                                                      (void)size;
                                                      return image;
                                                  }];
    }
}

int32_t bym_now_take(BymNowOrder *out) {
    pthread_mutex_lock(&desk.lock);
    BOOL any = desk.count > 0;
    if (any) {
        *out = desk.orders[0];
        memmove(desk.orders, desk.orders + 1, --desk.count * sizeof(BymNowOrder));
    }
    pthread_mutex_unlock(&desk.lock);
    return any;
}

#else
#include "now_playing.h"
/* Cross build: keep the media-key surface quiet without MediaPlayer headers. */
int32_t bym_now_open(int32_t wake_fd) {
    (void)wake_fd;
    return 0;
}

void bym_now_close(void) {}

void bym_now_show(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                  const uint8_t *album, size_t album_len, const BymNowFacts *facts) {
    (void)title;
    (void)title_len;
    (void)artist;
    (void)artist_len;
    (void)album;
    (void)album_len;
    (void)facts;
}

void bym_now_art(const uint8_t *rgba, size_t len, uint32_t side) {
    (void)rgba;
    (void)len;
    (void)side;
}

int32_t bym_now_take(BymNowOrder *out) {
    (void)out;
    return 0;
}
#endif
