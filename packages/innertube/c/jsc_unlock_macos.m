#if __has_include(<Foundation/Foundation.h>)
#include "jsc_unlock.h"
#import <Foundation/Foundation.h>
#import <JavaScriptCore/JavaScriptCore.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static JSContext *g_ctx;
static JSValue *g_solver;
static NSString *g_path;
static struct timespec g_mtime;

static BOOL same_mtime(struct timespec a, struct timespec b) {
    return a.tv_sec == b.tv_sec && a.tv_nsec == b.tv_nsec;
}

static BOOL cache_hits(NSString *path, struct stat *st) {
    if (!g_solver || !g_path) return NO;
    return [g_path isEqualToString:path] && same_mtime(g_mtime, st->st_mtimespec);
}

static void drop_cache(void) {
    g_ctx = nil;
    g_solver = nil;
    g_path = nil;
    g_mtime = (struct timespec){0, 0};
}

static BOOL eval_solver(NSString *path, struct timespec mtime) {
    NSString *code = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
    if (!code.length) return NO;
    JSContext *ctx = [JSContext new];
    NSString *wrapped = [NSString stringWithFormat:@"(function(){var _result={};%@;return _result;})()", code];
    JSValue *solver = [ctx evaluateScript:wrapped];
    if (ctx.exception || !solver.isObject) return NO;
    g_ctx = ctx;
    g_solver = solver;
    g_path = [path copy];
    g_mtime = mtime;
    return YES;
}

static BOOL load_solver(NSString *path) {
    struct stat st;
    if (stat(path.UTF8String, &st) != 0 || !S_ISREG(st.st_mode)) return NO;
    if (cache_hits(path, &st)) return YES;
    drop_cache();
    return eval_solver(path, st.st_mtimespec);
}

static NSString *call_solver(NSString *method, NSString *arg) {
    g_ctx.exception = nil;
    JSValue *val = [g_solver invokeMethod:method withArguments:@[arg]];
    if (g_ctx.exception || !val.isString) return nil;
    NSString *str = val.toString;
    return str.length ? str : nil;
}

static int32_t write_pair(NSString *first, NSString *second, uint8_t *out, int32_t cap) {
    int n = snprintf((char *)out, (size_t)cap, "%s\n%s\n", first.UTF8String, second.UTF8String);
    return n > 0 && n < cap ? (int32_t)n : -1;
}

static BOOL has_text(const char *s) {
    return s && s[0];
}

static NSString *utf8_str(const char *s) {
    return has_text(s) ? [NSString stringWithUTF8String:s] : nil;
}

static BOOL valid_args(const char *script, const char *sig, const char *pace, uint8_t *out, int32_t cap) {
    return has_text(script) && has_text(sig) && has_text(pace) && out && cap > 4;
}

static int32_t solve_pair(NSString *sig, NSString *pace, uint8_t *out, int32_t cap) {
    NSString *first = call_solver(@"sig", sig);
    NSString *second = first ? call_solver(@"n", pace) : nil;
    if (first && second) return write_pair(first, second, out, cap);
    drop_cache();
    return -1;
}

static int32_t run_unlock(const char *script, const char *sig, const char *pace, uint8_t *out, int32_t cap) {
    NSString *path = utf8_str(script);
    NSString *s_arg = utf8_str(sig);
    NSString *p_arg = utf8_str(pace);
    if (!path || !s_arg || !p_arg) return -1;
    if (!load_solver(path)) return -1;
    return solve_pair(s_arg, p_arg, out, cap);
}

int32_t bym_jsc_unlock(const char *script, const char *sig, const char *pace, uint8_t *out, int32_t cap) {
    if (!valid_args(script, sig, pace, out, cap)) return -1;
    pthread_mutex_lock(&g_mu);
    int32_t written = -1;
    @autoreleasepool {
        written = run_unlock(script, sig, pace, out, cap);
    }
    pthread_mutex_unlock(&g_mu);
    return written;
}

#else
#include "jsc_unlock.h"

int32_t bym_jsc_unlock(const char *script, const char *sig, const char *pace, uint8_t *out, int32_t cap) {
    (void)script;
    (void)sig;
    (void)pace;
    (void)out;
    (void)cap;
    return -1;
}
#endif
