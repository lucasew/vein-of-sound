#if __has_include(<Cocoa/Cocoa.h>)
#import <Cocoa/Cocoa.h>
#import <Security/Security.h>
#import <WebKit/WebKit.h>
#include <libproc.h>
#include <unistd.h>

static NSString *const kService = @"vein-of-sound";
static NSString *const kAccount = @"youtube-music";
static NSString *const kStart = @"https://accounts.google.com/ServiceLogin?service=youtube&continue=https%3A%2F%2Fmusic.youtube.com%2F";

static NSDictionary *vault_key(void) {
    return @{
        (__bridge id)kSecClass: (__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrService: kService,
        (__bridge id)kSecAttrAccount: kAccount,
    };
}

static BOOL vault_clear(void) {
    OSStatus rc = SecItemDelete((__bridge CFDictionaryRef)vault_key());
    return rc == errSecSuccess || rc == errSecItemNotFound;
}

static BOOL vault_save(NSString *cookie) {
    if (!vault_clear()) return NO;
    NSMutableDictionary *item = [vault_key() mutableCopy];
    item[(__bridge id)kSecValueData] = [cookie dataUsingEncoding:NSUTF8StringEncoding];
    item[(__bridge id)kSecAttrLabel] = @"Vein of Sound YouTube Music session";
    return SecItemAdd((__bridge CFDictionaryRef)item, NULL) == errSecSuccess;
}

static NSString *vault_load(void) {
    NSMutableDictionary *query = [vault_key() mutableCopy];
    query[(__bridge id)kSecReturnData] = @YES;
    CFTypeRef found = NULL;
    if (SecItemCopyMatching((__bridge CFDictionaryRef)query, &found) != errSecSuccess) return nil;
    return [[NSString alloc] initWithData:CFBridgingRelease(found) encoding:NSUTF8StringEncoding];
}

static NSString *path_of(pid_t pid) {
    char path[PROC_PIDPATHINFO_MAXSIZE] = {0};
    return proc_pidpath(pid, path, sizeof(path)) > 0 ? @(path) : @"";
}

static BOOL asked_by_vein(void) {
    NSString *home = path_of(getpid()).stringByDeletingLastPathComponent;
    NSString *parent = path_of(getppid());
    return [parent isEqualToString:[home stringByAppendingPathComponent:@"vein-gui"]] ||
           [parent isEqualToString:[home stringByAppendingPathComponent:@"vein"]];
}

static int hand_over(NSString *cookie) {
    if (!cookie.length) return 1;
    puts(cookie.UTF8String);
    return fflush(stdout) == 0 ? 0 : 1;
}

static BOOL is_youtube(NSString *domain) {
    return [domain isEqualToString:@"youtube.com"] || [domain hasSuffix:@".youtube.com"];
}

static NSString *session_from(NSArray<NSHTTPCookie *> *cookies) {
    NSMutableArray<NSString *> *pairs = [NSMutableArray array];
    BOOL signed_in = NO;
    for (NSHTTPCookie *c in cookies) {
        if (!is_youtube(c.domain)) continue;
        [pairs addObject:[NSString stringWithFormat:@"%@=%@", c.name, c.value]];
        if ([c.name isEqualToString:@"SAPISID"]) signed_in = YES;
    }
    return signed_in ? [pairs componentsJoinedByString:@"; "] : nil;
}

@interface SignIn : NSObject <NSApplicationDelegate, NSWindowDelegate, WKNavigationDelegate, WKUIDelegate>
@property(nonatomic) NSWindow *window;
@property(nonatomic) WKWebView *web;
@property(nonatomic) dispatch_source_t parent;
@end

@implementation SignIn

- (void)addMenu {
    NSMenu *bar = [NSMenu new];
    NSMenuItem *app = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    app.submenu = [NSMenu new];
    [app.submenu addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
    [app.submenu addItemWithTitle:@"Cancel Sign In" action:@selector(terminate:) keyEquivalent:@"q"];
    NSMenuItem *edit = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    edit.submenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [edit.submenu addItemWithTitle:@"Undo" action:@selector(undo:) keyEquivalent:@"z"];
    [edit.submenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [edit.submenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [edit.submenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [edit.submenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    NSApp.mainMenu = bar;
}

- (void)leaveWithParent {
    self.parent = dispatch_source_create(DISPATCH_SOURCE_TYPE_PROC, (uintptr_t)getppid(), DISPATCH_PROC_EXIT, dispatch_get_main_queue());
    dispatch_source_set_event_handler(self.parent, ^{ exit(1); });
    dispatch_resume(self.parent);
}

- (void)stayWithParent {
    pid_t front = NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;
    BOOL ours = front == getppid() || front == getpid();
    self.window.level = ours ? NSFloatingWindowLevel : NSNormalWindowLevel;
    if (!ours) return;
    [NSApp unhideWithoutActivation];
    [self.window orderFrontRegardless];
}

- (void)followParent {
    NSNotificationCenter *center = NSWorkspace.sharedWorkspace.notificationCenter;
    for (NSNotificationName name in @[NSWorkspaceDidActivateApplicationNotification, NSWorkspaceActiveSpaceDidChangeNotification])
        [center addObserver:self selector:@selector(stayWithParent) name:name object:nil];
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    [self addMenu];
    [self leaveWithParent];
    [self followParent];
    WKWebViewConfiguration *config = [WKWebViewConfiguration new];
    config.websiteDataStore = [WKWebsiteDataStore nonPersistentDataStore];
    config.applicationNameForUserAgent = @"Version/26.0 Safari/605.1.15";
    NSRect frame = NSMakeRect(0, 0, 520, 720);
    self.web = [[WKWebView alloc] initWithFrame:frame configuration:config];
    self.web.navigationDelegate = self;
    self.web.UIDelegate = self;
    NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
    self.window = [[NSWindow alloc] initWithContentRect:frame styleMask:style backing:NSBackingStoreBuffered defer:NO];
    self.window.releasedWhenClosed = NO;
    self.window.title = @"Sign in to YouTube Music";
    self.window.contentView = self.web;
    self.window.delegate = self;
    self.window.level = NSFloatingWindowLevel;
    self.window.collectionBehavior = NSWindowCollectionBehaviorMoveToActiveSpace | NSWindowCollectionBehaviorFullScreenAuxiliary;
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self.web loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:kStart]]];
}

- (void)windowWillClose:(NSNotification *)note { exit(1); }

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app { exit(1); }

- (void)webView:(WKWebView *)web didCommitNavigation:(WKNavigation *)nav {
    self.window.subtitle = web.URL.host ?: @"";
}

- (void)webView:(WKWebView *)web didFinishNavigation:(WKNavigation *)nav {
    if (![web.URL.host isEqualToString:@"music.youtube.com"]) return;
    [web.configuration.websiteDataStore.httpCookieStore getAllCookies:^(NSArray<NSHTTPCookie *> *cookies) {
        NSString *session = session_from(cookies);
        if (!session) return;
        if (!vault_save(session)) fputs("the Keychain did not keep the session\n", stderr);
        exit(hand_over(session));
    }];
}

- (void)webView:(WKWebView *)web didFailProvisionalNavigation:(WKNavigation *)nav withError:(NSError *)error {
    if (error.code == NSURLErrorCancelled) return;
    self.window.subtitle = error.localizedDescription;
}

- (WKWebView *)webView:(WKWebView *)web createWebViewWithConfiguration:(WKWebViewConfiguration *)config forNavigationAction:(WKNavigationAction *)action windowFeatures:(WKWindowFeatures *)features {
    [web loadRequest:action.request];
    return nil;
}

@end

static int run_window(void) {
    NSApplication *app = NSApplication.sharedApplication;
    SignIn *delegate = [SignIn new];
    app.delegate = delegate;
    [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [app run];
    return 1;
}

static int run_verb(NSString *verb) {
    if ([verb isEqualToString:@"signin"]) return run_window();
    if ([verb isEqualToString:@"session"]) return hand_over(vault_load());
    if ([verb isEqualToString:@"signout"]) return vault_clear() ? 0 : 1;
    return 2;
}

int vein_signin_cmd(const char *verb_c) {
    @autoreleasepool {
        if (!asked_by_vein()) {
            fputs("vein signin is started by vein\n", stderr);
            return 2;
        }
        if (!verb_c) {
            fputs("vein signin is started by vein\n", stderr);
            return 2;
        }
        return run_verb([NSString stringWithUTF8String:verb_c]);
    }
}

#else
#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef void *VP;

typedef struct {
    const char *name;
    size_t off;
    size_t size;
} AuthSym;

typedef struct {
    void *objc_lib;
    void *sec_lib;
    void *cf_lib;
    VP (*get_class)(const char *);
    VP (*sel)(const char *);
    void *msg;
    VP (*pool_push)(void);
    void (*pool_pop)(VP);
    int (*sec_copy)(VP, VP *);
    int (*sec_delete)(VP);
    VP k_class;
    VP k_generic;
    VP k_service;
    VP k_account;
    VP k_return;
    VP k_true;
    VP cls_dict;
    VP cls_str;
    int ready;
} Auth;

static Auth auth;
static pthread_once_t auth_once = PTHREAD_ONCE_INIT;

static VP a_send0(VP obj, const char *name) {
    return ((VP (*)(VP, VP))auth.msg)(obj, auth.sel(name));
}

static VP a_send_cstr(VP obj, const char *name, const char *arg) {
    return ((VP (*)(VP, VP, const char *))auth.msg)(obj, auth.sel(name), arg);
}

static void a_send2v(VP obj, const char *name, VP a, VP b) {
    ((void (*)(VP, VP, VP, VP))auth.msg)(obj, auth.sel(name), a, b);
}

static unsigned long a_send_ulong(VP obj, const char *name) {
    return ((unsigned long (*)(VP, VP))auth.msg)(obj, auth.sel(name));
}

static const void *a_send_ptr(VP obj, const char *name) {
    return ((const void *(*)(VP, VP))auth.msg)(obj, auth.sel(name));
}

static int take_auth_sym(VP lib, const char *name, void *slot, size_t size) {
    void *sym = dlsym(lib, name);
    if (!sym) return 0;
    memcpy(slot, &sym, size);
    return 1;
}

static VP read_auth_const(VP lib, const char *name) {
    void *sym = dlsym(lib, name);
    VP value = NULL;
    if (sym) memcpy(&value, sym, sizeof(value));
    return value;
}

static int load_auth_core(void) {
    auth.objc_lib = dlopen("/usr/lib/libobjc.A.dylib", RTLD_LAZY | RTLD_LOCAL);
    auth.sec_lib = dlopen("/System/Library/Frameworks/Security.framework/Security", RTLD_LAZY | RTLD_LOCAL);
    auth.cf_lib = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_LAZY | RTLD_LOCAL);
    if (!auth.objc_lib || !auth.sec_lib || !auth.cf_lib) return 0;
    static const AuthSym objc_syms[] = {
        { "objc_getClass", offsetof(Auth, get_class), sizeof(auth.get_class) },
        { "sel_registerName", offsetof(Auth, sel), sizeof(auth.sel) },
        { "objc_msgSend", offsetof(Auth, msg), sizeof(auth.msg) },
        { "objc_autoreleasePoolPush", offsetof(Auth, pool_push), sizeof(auth.pool_push) },
        { "objc_autoreleasePoolPop", offsetof(Auth, pool_pop), sizeof(auth.pool_pop) },
    };
    for (size_t i = 0; i < sizeof(objc_syms) / sizeof(objc_syms[0]); i++) {
        if (!take_auth_sym(auth.objc_lib, objc_syms[i].name, (char *)&auth + objc_syms[i].off, objc_syms[i].size)) return 0;
    }
    static const AuthSym sec_syms[] = {
        { "SecItemCopyMatching", offsetof(Auth, sec_copy), sizeof(auth.sec_copy) },
        { "SecItemDelete", offsetof(Auth, sec_delete), sizeof(auth.sec_delete) },
    };
    for (size_t i = 0; i < sizeof(sec_syms) / sizeof(sec_syms[0]); i++) {
        if (!take_auth_sym(auth.sec_lib, sec_syms[i].name, (char *)&auth + sec_syms[i].off, sec_syms[i].size)) return 0;
    }
    return 1;
}

static int load_auth_consts(void) {
    static const struct { const char *name; size_t off; int cf; } items[] = {
        { "kSecClass", offsetof(Auth, k_class), 0 },
        { "kSecClassGenericPassword", offsetof(Auth, k_generic), 0 },
        { "kSecAttrService", offsetof(Auth, k_service), 0 },
        { "kSecAttrAccount", offsetof(Auth, k_account), 0 },
        { "kSecReturnData", offsetof(Auth, k_return), 0 },
        { "kCFBooleanTrue", offsetof(Auth, k_true), 1 },
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
        VP value = read_auth_const(items[i].cf ? auth.cf_lib : auth.sec_lib, items[i].name);
        if (!value) return 0;
        *(VP *)((char *)&auth + items[i].off) = value;
    }
    return 1;
}

static int load_auth_classes(void) {
    auth.cls_dict = auth.get_class("NSMutableDictionary");
    auth.cls_str = auth.get_class("NSString");
    return auth.cls_dict != NULL && auth.cls_str != NULL;
}

static void init_auth(void) {
    if (!load_auth_core()) return;
    if (!load_auth_consts()) return;
    if (!load_auth_classes()) return;
    auth.ready = 1;
}

static VP vault_dict(void) {
    VP dict = a_send0(auth.cls_dict, "dictionary");
    if (!dict) return NULL;
    VP service = a_send_cstr(auth.cls_str, "stringWithUTF8String:", "vein-of-sound");
    VP account = a_send_cstr(auth.cls_str, "stringWithUTF8String:", "youtube-music");
    a_send2v(dict, "setObject:forKey:", auth.k_generic, auth.k_class);
    a_send2v(dict, "setObject:forKey:", service, auth.k_service);
    a_send2v(dict, "setObject:forKey:", account, auth.k_account);
    return dict;
}

static int signin_session(void) {
    if (!auth.ready) return 1;
    VP pool = auth.pool_push();
    VP dict = vault_dict();
    if (dict) a_send2v(dict, "setObject:forKey:", auth.k_true, auth.k_return);
    VP found = NULL;
    int rc = dict ? auth.sec_copy((VP)dict, &found) : -1;
    int ok = 1;
    if (rc == 0 && found) {
        const void *bytes = a_send_ptr(found, "bytes");
        unsigned long len = a_send_ulong(found, "length");
        if (bytes && len) fwrite(bytes, 1, len, stdout);
        fputc('\n', stdout);
        ok = fflush(stdout) == 0 ? 0 : 1;
    }
    auth.pool_pop(pool);
    return ok;
}

static int signin_signout(void) {
    if (!auth.ready) return 1;
    VP pool = auth.pool_push();
    VP dict = vault_dict();
    int rc = dict ? auth.sec_delete((VP)dict) : -1;
    auth.pool_pop(pool);
    return rc == 0 || rc == -25300 ? 0 : 1;
}

int vein_signin_cmd(const char *verb) {
    if (!verb) return 2;
    pthread_once(&auth_once, init_auth);
    if (strcmp(verb, "session") == 0) return signin_session();
    if (strcmp(verb, "signout") == 0) return signin_signout();
    return 2;
}
#endif
