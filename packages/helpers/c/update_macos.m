#if __has_include(<Foundation/Foundation.h>)
#import <CommonCrypto/CommonDigest.h>
#import <Foundation/Foundation.h>
#import <Security/Security.h>
#include <libproc.h>
#include <spawn.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef VEIN_FEED
#define VEIN_FEED "https://api.github.com/repos/lucasew/vein-of-sound/releases/latest"
#endif

static NSString *const kPage = @"https://github.com/lucasew/vein-of-sound/releases/latest";
static NSString *const kImage = @"Vein-of-Sound.dmg";
static NSString *const kApp = @"Vein of Sound.app";
static NSString *const kReopen = @"n=0; while /bin/kill -0 \"$0\" 2>/dev/null && [ $n -lt 300 ]; do n=$((n+1)); /bin/sleep 0.1; done; exec /usr/bin/open \"$1\"";

@interface Release : NSObject
@property(nonatomic) NSString *version;
@property(nonatomic) NSURL *image;
@property(nonatomic) NSString *digest;
@end

@implementation Release
@end

static NSString *path_of(pid_t pid) {
    char path[PROC_PIDPATHINFO_MAXSIZE] = {0};
    return proc_pidpath(pid, path, sizeof(path)) > 0 ? @(path) : @"";
}

static NSString *home_dir(void) { return path_of(getpid()).stringByDeletingLastPathComponent; }

static BOOL asked_by_vein(void) {
    NSString *parent = path_of(getppid());
    return [parent isEqualToString:[home_dir() stringByAppendingPathComponent:@"vein-gui"]] ||
           [parent isEqualToString:[home_dir() stringByAppendingPathComponent:@"vein"]];
}

static NSString *app_path(void) { return home_dir().stringByDeletingLastPathComponent.stringByDeletingLastPathComponent; }

static NSString *shelf(void) {
    const char *home = getenv("HOME");
    return [@(home ? home : "/nonexistent") stringByAppendingPathComponent:@"Library/Caches/vein-of-sound/update"];
}

static NSString *staged_app(void) { return [shelf() stringByAppendingPathComponent:kApp]; }

static BOOL make_shelf(void) {
    NSDictionary *mine = @{NSFilePosixPermissions: @0700};
    return [NSFileManager.defaultManager createDirectoryAtPath:shelf() withIntermediateDirectories:YES attributes:mine error:NULL];
}

static void drop(NSString *path) { [NSFileManager.defaultManager removeItemAtPath:path error:NULL]; }

static int say(NSString *line) {
    puts(line.UTF8String);
    return fflush(stdout) == 0 ? 0 : 1;
}

static BOOL is_version(NSString *text) {
    return [text rangeOfString:@"^[0-9]{1,6}(\\.[0-9]{1,6}){1,3}$" options:NSRegularExpressionSearch].location == 0;
}

static NSString *version_of(NSString *app) {
    NSURL *plist = [NSURL fileURLWithPath:[app stringByAppendingPathComponent:@"Contents/Info.plist"]];
    id found = [NSDictionary dictionaryWithContentsOfURL:plist error:NULL][@"CFBundleShortVersionString"];
    return [found isKindOfClass:NSString.class] && is_version(found) ? found : nil;
}

static BOOL is_newer(NSString *version) {
    NSString *mine = version_of(app_path());
    return mine && version && [version compare:mine options:NSNumericSearch] == NSOrderedDescending;
}

static SecStaticCodeRef open_code(NSString *app) {
    SecStaticCodeRef code = NULL;
    NSURL *url = [NSURL fileURLWithPath:app];
    return SecStaticCodeCreateWithPath((__bridge CFURLRef)url, kSecCSDefaultFlags, &code) == errSecSuccess ? code : NULL;
}

static BOOL names_a_signer(SecRequirementRef rule) {
    CFStringRef text = NULL;
    if (SecRequirementCopyString(rule, kSecCSDefaultFlags, &text) != errSecSuccess) return NO;
    return ![(__bridge_transfer NSString *)text containsString:@"cdhash"];
}

static SecRequirementRef copy_own_rule(void) {
    SecStaticCodeRef code = open_code(app_path());
    if (!code) return NULL;
    SecRequirementRef rule = NULL;
    OSStatus rc = SecCodeCopyDesignatedRequirement(code, kSecCSDefaultFlags, &rule);
    CFRelease(code);
    if (rc != errSecSuccess) return NULL;
    if (names_a_signer(rule)) return rule;
    CFRelease(rule);
    return NULL;
}

static BOOL is_genuine(NSString *app) {
    SecRequirementRef rule = copy_own_rule();
    if (!rule) return NO;
    SecStaticCodeRef code = open_code(app);
    SecCSFlags flags = kSecCSStrictValidate | kSecCSCheckAllArchitectures | kSecCSCheckNestedCode;
    BOOL good = code && SecStaticCodeCheckValidity(code, flags, rule) == errSecSuccess;
    if (code) CFRelease(code);
    CFRelease(rule);
    return good;
}

static BOOL share_disk(NSString *a, NSString *b) {
    struct stat x, y;
    return stat(a.fileSystemRepresentation, &x) == 0 && stat(b.fileSystemRepresentation, &y) == 0 && x.st_dev == y.st_dev;
}

static BOOL can_replace(void) {
    NSString *app = app_path();
    NSString *parent = app.stringByDeletingLastPathComponent;
    if (access(app.fileSystemRepresentation, W_OK) != 0 || access(parent.fileSystemRepresentation, W_OK) != 0) return NO;
    if (!make_shelf() || !share_disk(app, shelf())) return NO;
    SecRequirementRef rule = copy_own_rule();
    if (rule) CFRelease(rule);
    return rule != NULL;
}

static NSURLSessionConfiguration *manners(void) {
    NSURLSessionConfiguration *config = NSURLSessionConfiguration.ephemeralSessionConfiguration;
    config.timeoutIntervalForRequest = 30;
    config.HTTPAdditionalHeaders = @{@"User-Agent": @"Vein of Sound", @"Accept": @"application/vnd.github+json"};
    return config;
}

static NSInteger status_of(NSURLResponse *answer) {
    return [answer isKindOfClass:NSHTTPURLResponse.class] ? ((NSHTTPURLResponse *)answer).statusCode : 200;
}

static NSData *read_feed(NSInteger *status) {
    __block NSData *body = nil;
    __block NSInteger code = 0;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    NSURLSession *session = [NSURLSession sessionWithConfiguration:manners()];
    [[session dataTaskWithURL:[NSURL URLWithString:@VEIN_FEED] completionHandler:^(NSData *data, NSURLResponse *answer, NSError *error) {
        if (!error) {
            body = data;
            code = status_of(answer);
        }
        dispatch_semaphore_signal(done);
    }] resume];
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    *status = code;
    return body;
}

static NSString *text_in(NSDictionary *from, NSString *key) {
    id found = [from isKindOfClass:NSDictionary.class] ? from[key] : nil;
    return [found isKindOfClass:NSString.class] ? found : @"";
}

static void take_image(Release *release, id assets) {
    if (![assets isKindOfClass:NSArray.class]) return;
    for (NSDictionary *asset in assets) {
        if (![text_in(asset, @"name") isEqualToString:kImage]) continue;
        NSString *digest = text_in(asset, @"digest");
        if (![digest hasPrefix:@"sha256:"]) return;
        release.digest = [digest substringFromIndex:7].lowercaseString;
        release.image = [NSURL URLWithString:text_in(asset, @"browser_download_url")];
    }
}

static Release *parse_feed(NSData *body) {
    id root = body ? [NSJSONSerialization JSONObjectWithData:body options:0 error:NULL] : nil;
    NSString *tag = text_in(root, @"tag_name");
    NSString *version = [tag hasPrefix:@"v"] ? [tag substringFromIndex:1] : tag;
    if (!is_version(version)) return nil;
    Release *release = [Release new];
    release.version = version;
    take_image(release, root[@"assets"]);
    return release;
}

static BOOL is_staged(NSString *version) {
    NSString *kept = version_of(staged_app());
    if (kept && [kept isEqualToString:version] && is_newer(kept) && is_genuine(staged_app())) return YES;
    drop(staged_app());
    return NO;
}

static Release *ask_feed(NSInteger *status) {
    NSData *body = read_feed(status);
    return *status == 200 ? parse_feed(body) : nil;
}

static BOOL can_fetch(Release *release) { return release.image && can_replace(); }

static int offer(Release *release) {
    if (!is_newer(release.version)) {
        drop(staged_app());
        return say(@"none");
    }
    if (!can_fetch(release)) return say([@"manual " stringByAppendingString:release.version]);
    return say([is_staged(release.version) ? @"ready " : @"offer " stringByAppendingString:release.version]);
}

static int check(void) {
    NSInteger status = 0;
    Release *release = ask_feed(&status);
    return release ? offer(release) : 1;
}

@interface Porter : NSObject <NSURLSessionDownloadDelegate>
@property(nonatomic) NSString *into;
@property(nonatomic) dispatch_semaphore_t done;
@property(nonatomic) int64_t told;
@property(nonatomic) BOOL landed;
@end

@implementation Porter

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)task didWriteData:(int64_t)bytes totalBytesWritten:(int64_t)got totalBytesExpectedToWrite:(int64_t)all {
    int64_t percent = all > 0 ? got * 100 / all : 0;
    if (percent == self.told) return;
    self.told = percent;
    say([NSString stringWithFormat:@"%lld", percent]);
}

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)task didFinishDownloadingToURL:(NSURL *)file {
    if (status_of(task.response) != 200) return;
    drop(self.into);
    self.landed = [NSFileManager.defaultManager moveItemAtURL:file toURL:[NSURL fileURLWithPath:self.into] error:NULL];
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error {
    dispatch_semaphore_signal(self.done);
}

@end

static BOOL carry(NSURL *from, NSString *into) {
    Porter *porter = [Porter new];
    porter.into = into;
    porter.done = dispatch_semaphore_create(0);
    NSURLSession *session = [NSURLSession sessionWithConfiguration:manners() delegate:porter delegateQueue:nil];
    [[session downloadTaskWithURL:from] resume];
    dispatch_semaphore_wait(porter.done, DISPATCH_TIME_FOREVER);
    [session finishTasksAndInvalidate];
    return porter.landed;
}

static BOOL has_digest(NSString *file, NSString *wanted) {
    NSData *data = [NSData dataWithContentsOfFile:file options:NSDataReadingMappedIfSafe error:NULL];
    if (!data) return NO;
    unsigned char sum[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes, (CC_LONG)data.length, sum);
    NSMutableString *hex = [NSMutableString string];
    for (int i = 0; i < CC_SHA256_DIGEST_LENGTH; i++) [hex appendFormat:@"%02x", sum[i]];
    return [hex isEqualToString:wanted];
}

static BOOL hdiutil(NSArray<NSString *> *args) {
    NSTask *task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/hdiutil"];
    task.arguments = args;
    task.standardInput = task.standardOutput = task.standardError = NSFileHandle.fileHandleWithNullDevice;
    if (![task launchAndReturnError:NULL]) return NO;
    [task waitUntilExit];
    return task.terminationStatus == 0;
}

static BOOL unpack(NSString *image) {
    NSString *mount = [shelf() stringByAppendingPathComponent:@"image"];
    if (!hdiutil(@[@"attach", @"-quiet", @"-nobrowse", @"-readonly", @"-noautoopen", @"-mountpoint", mount, image])) return NO;
    BOOL good = [NSFileManager.defaultManager copyItemAtPath:[mount stringByAppendingPathComponent:kApp] toPath:staged_app() error:NULL];
    if (!hdiutil(@[@"detach", @"-quiet", mount])) hdiutil(@[@"detach", @"-quiet", @"-force", mount]);
    drop(mount);
    return good;
}

static BOOL bring(Release *release) {
    NSString *image = [shelf() stringByAppendingPathComponent:kImage];
    drop(staged_app());
    BOOL good = carry(release.image, image) && has_digest(image, release.digest) && unpack(image);
    drop(image);
    return good && is_staged(release.version);
}

static int fetch(void) {
    NSInteger status = 0;
    Release *release = ask_feed(&status);
    if (!is_newer(release.version) || !can_fetch(release)) return 1;
    return bring(release) ? say([@"ready " stringByAppendingString:release.version]) : 1;
}

static BOOL reopen_after(pid_t old, NSString *app) {
    NSString *pid = [NSString stringWithFormat:@"%d", old];
    const char *args[] = {"/bin/sh", "-c", kReopen.UTF8String, pid.UTF8String, app.fileSystemRepresentation, NULL};
    const char *env[] = {"PATH=/usr/bin:/bin", NULL};
    posix_spawn_file_actions_t files;
    posix_spawnattr_t traits;
    posix_spawn_file_actions_init(&files);
    posix_spawnattr_init(&traits);
    posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&files, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&files, 2, "/dev/null", O_WRONLY, 0);
    posix_spawnattr_setflags(&traits, POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT);
    pid_t child = 0;
    int rc = posix_spawn(&child, args[0], &files, &traits, (char *const *)args, (char *const *)env);
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&traits);
    return rc == 0;
}

static BOOL swap(NSString *a, NSString *b) {
    return renamex_np(a.fileSystemRepresentation, b.fileSystemRepresentation, RENAME_SWAP) == 0;
}

static int install(void) {
    pid_t old = getppid();
    NSString *kept = version_of(staged_app());
    if (!kept || !can_replace() || !is_staged(kept)) return 1;
    NSString *app = app_path();
    NSString *fresh = staged_app();
    if (!swap(app, fresh)) return 1;
    if (reopen_after(old, app)) return say(@"done");
    swap(app, fresh);
    return 1;
}

static int show_page(void) {
    NSTask *task = [NSTask new];
    task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/open"];
    task.arguments = @[kPage];
    return [task launchAndReturnError:NULL] ? 0 : 1;
}

static int run(NSString *verb) {
    if ([verb isEqualToString:@"check"]) return check();
    if ([verb isEqualToString:@"fetch"]) return fetch();
    if ([verb isEqualToString:@"install"]) return install();
    return [verb isEqualToString:@"page"] ? show_page() : 2;
}

int vein_update_cmd(const char *verb_c) {
    @autoreleasepool {
        if (!verb_c || !asked_by_vein()) {
            fputs("vein update is started by vein\n", stderr);
            return 2;
        }
        return run([NSString stringWithUTF8String:verb_c]);
    }
}

#else
int vein_update_cmd(const char *verb) {
    (void)verb;
    return 2;
}
#endif
