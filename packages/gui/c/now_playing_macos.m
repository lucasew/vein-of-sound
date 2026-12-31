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
#include <dlfcn.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef void *VoidPtr;
typedef struct { double w, h; } Size2;
enum { ORDERS_KEPT = 16 };

typedef struct {
    const char *name;
    uint32_t kind;
    uint32_t needs;
} WireSpec;

typedef struct {
    const char *name;
    size_t off;
    size_t size;
} SymSpec;

typedef struct {
    VoidPtr objc_lib;
    VoidPtr mp_lib;
    VoidPtr (*get_class)(const char *);
    VoidPtr (*sel)(const char *);
    void *msg_send;
    VoidPtr (*pool_push)(void);
    void (*pool_pop)(VoidPtr);
    VoidPtr k_title;
    VoidPtr k_artist;
    VoidPtr k_album;
    VoidPtr k_duration;
    VoidPtr k_elapsed;
    VoidPtr k_rate;
    VoidPtr k_default_rate;
    VoidPtr k_media_type;
    VoidPtr k_artwork;
    VoidPtr cls_dict;
    VoidPtr cls_number;
    VoidPtr cls_string;
    VoidPtr cls_data;
    VoidPtr cls_image;
    VoidPtr cls_artwork;
    VoidPtr cg_lib;
    VoidPtr k_srgb;
    VoidPtr (*cg_space_name)(VoidPtr);
    VoidPtr (*cg_provider_data)(VoidPtr);
    VoidPtr (*cg_image_create)(unsigned long, unsigned long, unsigned long, unsigned long, unsigned long, VoidPtr, uint32_t, VoidPtr, VoidPtr, bool, int);
    void (*cg_image_release)(VoidPtr);
    void (*cg_space_release)(VoidPtr);
    void (*cg_provider_release)(VoidPtr);
    VoidPtr artwork;
    VoidPtr art_image;
    VoidPtr center;
    VoidPtr commands;
    VoidPtr cmds[6];
    VoidPtr targets[6];
    int ready;
} Runtime;

static Runtime rt;
static pthread_once_t rt_once = PTHREAD_ONCE_INIT;
static pthread_mutex_t desk_lock = PTHREAD_MUTEX_INITIALIZER;
static BymNowOrder desk_orders[ORDERS_KEPT];
static uint32_t desk_count;
static uint32_t desk_allows;
static int32_t desk_wake = -1;

static VoidPtr send0(VoidPtr obj, const char *name) {
    return ((VoidPtr (*)(VoidPtr, VoidPtr))rt.msg_send)(obj, rt.sel(name));
}

static VoidPtr send1(VoidPtr obj, const char *name, VoidPtr arg) {
    return ((VoidPtr (*)(VoidPtr, VoidPtr, VoidPtr))rt.msg_send)(obj, rt.sel(name), arg);
}

static void send1v(VoidPtr obj, const char *name, VoidPtr arg) {
    ((void (*)(VoidPtr, VoidPtr, VoidPtr))rt.msg_send)(obj, rt.sel(name), arg);
}

static void send2v(VoidPtr obj, const char *name, VoidPtr a, VoidPtr b) {
    ((void (*)(VoidPtr, VoidPtr, VoidPtr, VoidPtr))rt.msg_send)(obj, rt.sel(name), a, b);
}

static void send_bool(VoidPtr obj, const char *name, bool arg) {
    ((void (*)(VoidPtr, VoidPtr, bool))rt.msg_send)(obj, rt.sel(name), arg);
}

static void send_ulong(VoidPtr obj, const char *name, unsigned long arg) {
    ((void (*)(VoidPtr, VoidPtr, unsigned long))rt.msg_send)(obj, rt.sel(name), arg);
}

static VoidPtr send_double(VoidPtr obj, const char *name, double arg) {
    return ((VoidPtr (*)(VoidPtr, VoidPtr, double))rt.msg_send)(obj, rt.sel(name), arg);
}

static VoidPtr send_ll(VoidPtr obj, const char *name, long long arg) {
    return ((VoidPtr (*)(VoidPtr, VoidPtr, long long))rt.msg_send)(obj, rt.sel(name), arg);
}

static VoidPtr send_cstr(VoidPtr obj, const char *name, const char *arg) {
    return ((VoidPtr (*)(VoidPtr, VoidPtr, const char *))rt.msg_send)(obj, rt.sel(name), arg);
}

static double send_ret_double(VoidPtr obj, const char *name) {
    return ((double (*)(VoidPtr, VoidPtr))rt.msg_send)(obj, rt.sel(name));
}

static int take_sym(VoidPtr lib, const char *name, void *slot, size_t size) {
    void *sym = dlsym(lib, name);
    if (!sym) return 0;
    memcpy(slot, &sym, size);
    return 1;
}

static int load_core(void) {
    rt.objc_lib = dlopen("/usr/lib/libobjc.A.dylib", RTLD_LAZY | RTLD_LOCAL);
    if (!rt.objc_lib) return 0;
    rt.mp_lib = dlopen("/System/Library/Frameworks/MediaPlayer.framework/MediaPlayer", RTLD_LAZY | RTLD_LOCAL);
    if (!rt.mp_lib) return 0;
    static const SymSpec syms[] = {
        { "objc_getClass", offsetof(Runtime, get_class), sizeof(rt.get_class) },
        { "sel_registerName", offsetof(Runtime, sel), sizeof(rt.sel) },
        { "objc_msgSend", offsetof(Runtime, msg_send), sizeof(rt.msg_send) },
        { "objc_autoreleasePoolPush", offsetof(Runtime, pool_push), sizeof(rt.pool_push) },
        { "objc_autoreleasePoolPop", offsetof(Runtime, pool_pop), sizeof(rt.pool_pop) },
    };
    for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
        if (!take_sym(rt.objc_lib, syms[i].name, (char *)&rt + syms[i].off, syms[i].size)) return 0;
    }
    return 1;
}

static VoidPtr read_const_lib(VoidPtr lib, const char *name) {
    void *sym = dlsym(lib, name);
    VoidPtr value = NULL;
    if (sym) memcpy(&value, sym, sizeof(value));
    return value;
}

static VoidPtr read_const(const char *name) { return read_const_lib(rt.mp_lib, name); }

static int load_constants(void) {
    static const struct { const char *name; size_t off; } items[] = {
        { "MPMediaItemPropertyTitle", offsetof(Runtime, k_title) },
        { "MPMediaItemPropertyArtist", offsetof(Runtime, k_artist) },
        { "MPMediaItemPropertyAlbumTitle", offsetof(Runtime, k_album) },
        { "MPMediaItemPropertyPlaybackDuration", offsetof(Runtime, k_duration) },
        { "MPNowPlayingInfoPropertyElapsedPlaybackTime", offsetof(Runtime, k_elapsed) },
        { "MPNowPlayingInfoPropertyPlaybackRate", offsetof(Runtime, k_rate) },
        { "MPNowPlayingInfoPropertyDefaultPlaybackRate", offsetof(Runtime, k_default_rate) },
        { "MPNowPlayingInfoPropertyMediaType", offsetof(Runtime, k_media_type) },
        { "MPMediaItemPropertyArtwork", offsetof(Runtime, k_artwork) },
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        VoidPtr value = read_const(items[i].name);
        if (!value) return 0;
        *(VoidPtr *)((char *)&rt + items[i].off) = value;
    }
    return 1;
}

static int load_centers(void) {
    rt.cls_dict = rt.get_class("NSMutableDictionary");
    rt.cls_number = rt.get_class("NSNumber");
    rt.cls_string = rt.get_class("NSString");
    rt.cls_data = rt.get_class("NSData");
    rt.cls_image = rt.get_class("NSImage");
    rt.cls_artwork = rt.get_class("MPMediaItemArtwork");
    VoidPtr cls_center = rt.get_class("MPNowPlayingInfoCenter");
    VoidPtr cls_commands = rt.get_class("MPRemoteCommandCenter");
    if (!rt.cls_dict || !rt.cls_number || !rt.cls_string) return 0;
    if (!rt.cls_data || !rt.cls_image || !rt.cls_artwork) return 0;
    if (!cls_center || !cls_commands) return 0;
    rt.center = send0(cls_center, "defaultCenter");
    rt.commands = send0(cls_commands, "sharedCommandCenter");
    return rt.center != NULL && rt.commands != NULL;
}

static int load_gfx(void) {
    rt.cg_lib = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics", RTLD_LAZY | RTLD_LOCAL);
    if (!rt.cg_lib) return 0;
    static const SymSpec syms[] = {
        { "CGColorSpaceCreateWithName", offsetof(Runtime, cg_space_name), sizeof(rt.cg_space_name) },
        { "CGDataProviderCreateWithCFData", offsetof(Runtime, cg_provider_data), sizeof(rt.cg_provider_data) },
        { "CGImageCreate", offsetof(Runtime, cg_image_create), sizeof(rt.cg_image_create) },
        { "CGImageRelease", offsetof(Runtime, cg_image_release), sizeof(rt.cg_image_release) },
        { "CGColorSpaceRelease", offsetof(Runtime, cg_space_release), sizeof(rt.cg_space_release) },
        { "CGDataProviderRelease", offsetof(Runtime, cg_provider_release), sizeof(rt.cg_provider_release) },
    };
    for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
        if (!take_sym(rt.cg_lib, syms[i].name, (char *)&rt + syms[i].off, syms[i].size)) return 0;
    }
    rt.k_srgb = read_const_lib(rt.cg_lib, "kCGColorSpaceSRGB");
    return rt.k_srgb != NULL;
}

static int push_order(uint32_t kind, uint32_t needs, uint64_t pos_ms) {
    pthread_mutex_lock(&desk_lock);
    int taken = desk_wake >= 0 && (desk_allows & needs) && desk_count < ORDERS_KEPT;
    if (taken) {
        desk_orders[desk_count++] = (BymNowOrder){ .pos_ms = pos_ms, .kind = kind };
        ssize_t rung = write(desk_wake, "", 1);
        (void)rung;
    }
    pthread_mutex_unlock(&desk_lock);
    return taken;
}

static long seek_event(VoidPtr event) {
    double at = send_ret_double(event, "positionTime");
    if (!(at >= 0.0)) return 0;
    if (at > 1e9) return 0;
    push_order(BYM_ORDER_SEEK, BYM_CAN_SEEK, (uint64_t)(at * 1000.0 + 0.5));
    return 0;
}

static void wire_plain(VoidPtr cmd, uint32_t kind, uint32_t needs, VoidPtr *target) {
    typedef long (^Handler)(VoidPtr);
    if (!cmd) return;
    Handler hand = ^long(VoidPtr event) {
        (void)event;
        return push_order(kind, needs, 0);
    };
    *target = send1(cmd, "addTargetWithHandler:", (VoidPtr)hand);
}

static void wire_commands(void) {
    static const WireSpec wires[] = {
        { "playCommand", BYM_ORDER_PLAY, BYM_CAN_PLAY },
        { "pauseCommand", BYM_ORDER_PAUSE, BYM_CAN_PLAY },
        { "togglePlayPauseCommand", BYM_ORDER_TOGGLE, BYM_CAN_PLAY },
        { "nextTrackCommand", BYM_ORDER_NEXT, BYM_CAN_NEXT },
        { "previousTrackCommand", BYM_ORDER_PREV, BYM_CAN_PREV },
    };
    for (size_t i = 0; i < sizeof(wires) / sizeof(wires[0]); i++) {
        rt.cmds[i] = send0(rt.commands, wires[i].name);
        wire_plain(rt.cmds[i], wires[i].kind, wires[i].needs, &rt.targets[i]);
    }
    rt.cmds[5] = send0(rt.commands, "changePlaybackPositionCommand");
    if (rt.cmds[5]) {
        typedef long (^SeekHandler)(VoidPtr);
        SeekHandler hand = ^long(VoidPtr event) { return seek_event(event); };
        rt.targets[5] = send1(rt.cmds[5], "addTargetWithHandler:", (VoidPtr)hand);
    }
}

static void init_runtime(void) {
    if (!load_core()) return;
    if (!load_constants()) return;
    if (!load_centers()) return;
    if (!load_gfx()) return;
    wire_commands();
    rt.ready = 1;
}

static void enable_cmd(VoidPtr cmd, int on) {
    if (cmd) send_bool(cmd, "setEnabled:", on != 0);
}

static void apply_allows(uint32_t allows) {
    pthread_mutex_lock(&desk_lock);
    desk_allows = allows;
    pthread_mutex_unlock(&desk_lock);
    enable_cmd(rt.cmds[1], (allows & BYM_CAN_PLAY) != 0);
    enable_cmd(rt.cmds[2], (allows & BYM_CAN_PLAY) != 0);
    enable_cmd(rt.cmds[3], (allows & BYM_CAN_NEXT) != 0);
    enable_cmd(rt.cmds[4], (allows & BYM_CAN_PREV) != 0);
    enable_cmd(rt.cmds[5], (allows & BYM_CAN_SEEK) != 0);
}

int32_t bym_now_open(int32_t wake_fd) {
    pthread_once(&rt_once, init_runtime);
    if (!rt.ready) return 0;
    pthread_mutex_lock(&desk_lock);
    desk_wake = wake_fd;
    desk_count = 0;
    desk_allows = 0;
    pthread_mutex_unlock(&desk_lock);
    apply_allows(0);
    return 1;
}

static void clear_center(void) {
    send1v(rt.center, "setNowPlayingInfo:", NULL);
    send_ulong(rt.center, "setPlaybackState:", 3);
}

void bym_now_close(void) {
    if (!rt.ready) return;
    pthread_mutex_lock(&desk_lock);
    desk_wake = -1;
    desk_count = 0;
    desk_allows = 0;
    pthread_mutex_unlock(&desk_lock);
    for (size_t i = 0; i < 6; i++) enable_cmd(rt.cmds[i], 0);
    clear_center();
}

static VoidPtr make_str(const uint8_t *bytes, size_t len) {
    char *buf = malloc(len + 1);
    if (!buf) return NULL;
    if (len > 0 && bytes) memcpy(buf, bytes, len);
    buf[len] = 0;
    VoidPtr str = send_cstr(rt.cls_string, "stringWithUTF8String:", buf);
    free(buf);
    return str;
}

static void put_str(VoidPtr dict, VoidPtr key, const uint8_t *bytes, size_t len) {
    VoidPtr val = make_str(bytes, len);
    if (dict && key && val) send2v(dict, "setObject:forKey:", val, key);
}

static void put_num(VoidPtr dict, VoidPtr key, double value) {
    VoidPtr val = send_double(rt.cls_number, "numberWithDouble:", value);
    if (dict && key && val) send2v(dict, "setObject:forKey:", val, key);
}

static void put_int(VoidPtr dict, VoidPtr key, long long value) {
    VoidPtr val = send_ll(rt.cls_number, "numberWithLongLong:", value);
    if (dict && key && val) send2v(dict, "setObject:forKey:", val, key);
}

static void put_obj(VoidPtr dict, VoidPtr key, VoidPtr value) {
    if (dict && key && value) send2v(dict, "setObject:forKey:", value, key);
}

static VoidPtr build_info(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                          const uint8_t *album, size_t album_len, const BymNowFacts *facts) {
    VoidPtr dict = send0(rt.cls_dict, "dictionary");
    if (!dict) return NULL;
    put_str(dict, rt.k_title, title, title_len);
    put_str(dict, rt.k_artist, artist, artist_len);
    put_str(dict, rt.k_album, album, album_len);
    put_int(dict, rt.k_media_type, 1);
    if (facts->dur_ms) put_num(dict, rt.k_duration, (double)facts->dur_ms / 1000.0);
    put_num(dict, rt.k_elapsed, (double)facts->pos_ms / 1000.0);
    put_num(dict, rt.k_rate, facts->state == BYM_NOW_PLAYING ? 1.0 : 0.0);
    put_num(dict, rt.k_default_rate, 1.0);
    put_obj(dict, rt.k_artwork, rt.artwork);
    return dict;
}

void bym_now_show(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                  const uint8_t *album, size_t album_len, const BymNowFacts *facts) {
    if (!rt.ready || !facts) return;
    apply_allows(facts->allows);
    if (facts->state == BYM_NOW_STOPPED) return clear_center();
    VoidPtr pool = rt.pool_push();
    VoidPtr dict = build_info(title, title_len, artist, artist_len, album, album_len, facts);
    send1v(rt.center, "setNowPlayingInfo:", dict);
    send_ulong(rt.center, "setPlaybackState:", facts->state == BYM_NOW_PAUSED ? 2 : 1);
    rt.pool_pop(pool);
}

static VoidPtr make_art(const uint8_t *rgba, uint32_t side) {
    unsigned long byte_len = (unsigned long)side * side * 4u;
    VoidPtr data = ((VoidPtr (*)(VoidPtr, VoidPtr, const void *, unsigned long))rt.msg_send)(
        rt.cls_data, rt.sel("dataWithBytes:length:"), rgba, byte_len);
    if (!data) return NULL;
    VoidPtr provider = rt.cg_provider_data(data);
    VoidPtr space = rt.cg_space_name(rt.k_srgb);
    if (!provider || !space) return NULL;
    VoidPtr picture = rt.cg_image_create(side, side, 8, 32, (unsigned long)side * 4u, space, 3u, provider, NULL, true, 0);
    rt.cg_provider_release(provider);
    rt.cg_space_release(space);
    if (!picture) return NULL;
    VoidPtr img = ((VoidPtr (*)(VoidPtr, VoidPtr, VoidPtr, Size2))rt.msg_send)(
        send0(rt.cls_image, "alloc"), rt.sel("initWithCGImage:size:"), picture, (Size2){ (double)side, (double)side });
    rt.cg_image_release(picture);
    if (!img) return NULL;
    rt.art_image = img;
    typedef VoidPtr (^ArtHandler)(Size2);
    ArtHandler hand = ^VoidPtr(Size2 size) {
        (void)size;
        return rt.art_image;
    };
    return ((VoidPtr (*)(VoidPtr, VoidPtr, Size2, VoidPtr))rt.msg_send)(
        send0(rt.cls_artwork, "alloc"), rt.sel("initWithBoundsSize:requestHandler:"), (Size2){ (double)side, (double)side }, (VoidPtr)hand);
}

void bym_now_art(const uint8_t *rgba, size_t len, uint32_t side) {
    if (!rt.ready) return;
    if (!rgba || side == 0 || len != (size_t)side * side * 4u) {
        rt.artwork = NULL;
        rt.art_image = NULL;
        return;
    }
    VoidPtr pool = rt.pool_push();
    rt.artwork = make_art(rgba, side);
    rt.pool_pop(pool);
}

int32_t bym_now_take(BymNowOrder *out) {
    if (!out) return 0;
    pthread_mutex_lock(&desk_lock);
    int any = desk_count > 0;
    if (any) {
        *out = desk_orders[0];
        desk_count -= 1;
        memmove(desk_orders, desk_orders + 1, desk_count * sizeof(BymNowOrder));
    }
    pthread_mutex_unlock(&desk_lock);
    return any;
}
#endif
