#define _POSIX_C_SOURCE 200809L
#ifdef TEST_MISSING_LIB
#include <dlfcn.h>
#include <stddef.h>
static void *no_dlopen(const char *name, int flags) {
    (void)name;
    (void)flags;
    return NULL;
}
#define dlopen no_dlopen
#include "jsc_unlock_linux.c"
#undef NDEBUG
#include <assert.h>
int main(int argc, char **argv) {
    assert(argc == 2);
    uint8_t out[64];
    assert(bym_jsc_unlock(argv[1], "abc", "xyz", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(argv[1], "abc", "xyz", out, sizeof(out)) == -1);
    return 0;
}
#else
#include "jsc_unlock.h"
#undef NDEBUG
#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static void write_script(const char *path, const void *body, size_t len, time_t sec) {
    FILE *f = fopen(path, "wb");
    assert(f);
    if (len > 0) assert(fwrite(body, 1, len, f) == len);
    assert(fclose(f) == 0);
    struct timespec ts[2] = { { sec, 0 }, { sec, 0 } };
    assert(utimensat(AT_FDCWD, path, ts, 0) == 0);
}

static void write_text(const char *path, const char *body, time_t sec) {
    write_script(path, body, strlen(body), sec);
}

static void check_solves_and_reloads(const char *path) {
    uint8_t out[256];
    const char *v1 = "var calls=0;_result.sig=function(s){calls++;return 's1:'+calls+':'+s;};_result.n=function(n){return 'n1:'+n;};";
    write_text(path, v1, 1700000001);
    int32_t n1 = bym_jsc_unlock(path, "abc", "xyz", out, sizeof(out));
    assert(n1 > 0 && strcmp((char *)out, "s1:1:abc\nn1:xyz\n") == 0);
    int32_t n2 = bym_jsc_unlock(path, "def", "uvw", out, sizeof(out));
    assert(n2 > 0 && strcmp((char *)out, "s1:2:def\nn1:uvw\n") == 0);
    assert(bym_jsc_unlock(path, "def", "uvw", out, 10) == -1);
    int32_t n3 = bym_jsc_unlock(path, "ghi", "rst", out, sizeof(out));
    assert(n3 > 0 && strcmp((char *)out, "s1:4:ghi\nn1:rst\n") == 0);
    const char *v2 = "_result.sig=function(s){return 's2:'+s;};_result.n=function(n){return 'n2:'+n;}; // tail";
    write_text(path, v2, 1700000002);
    int32_t n4 = bym_jsc_unlock(path, "ghi", "rst", out, sizeof(out));
    assert(n4 > 0 && strcmp((char *)out, "s2:ghi\nn2:rst\n") == 0);
}

static void check_bad_scripts(const char *dir) {
    uint8_t out[64];
    char bad[256], half[256], bin[256], empty[256], throws[256];
    snprintf(bad, sizeof(bad), "%s/bad.js", dir);
    snprintf(half, sizeof(half), "%s/half.js", dir);
    snprintf(bin, sizeof(bin), "%s/bin.js", dir);
    snprintf(empty, sizeof(empty), "%s/empty.js", dir);
    snprintf(throws, sizeof(throws), "%s/throws.js", dir);
    write_text(bad, "syntax error {{{", 1700000003);
    write_text(half, "_result.sig=function(s){return s;};_result.n=function(){return '';};", 1700000004);
    write_script(bin, "\xff\xfe", 2, 1700000005);
    write_script(empty, "", 0, 1700000006);
    write_text(throws, "_result.sig=function(){throw new Error('boom');};_result.n=function(n){return n;};", 1700000007);
    assert(bym_jsc_unlock(bad, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(half, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(bin, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(empty, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(throws, "a", "b", out, sizeof(out)) == -1);
}

static void check_refusals(const char *dir) {
    uint8_t out[64];
    assert(bym_jsc_unlock(NULL, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("", "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("/nonexistent/vein.js", "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("/nonexistent/vein.js", "\xff\xfe", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("/nonexistent/vein.js", "a", "\xff\xfe", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("/nonexistent/vein.js", "a", "b", out, 4) == -1);
    assert(bym_jsc_unlock("/nonexistent/vein.js", "a", "b", NULL, sizeof(out)) == -1);
    check_bad_scripts(dir);
}

typedef struct {
    const char *path;
    int id;
} ThreadJob;

static void *unlock_worker(void *arg) {
    ThreadJob *job = (ThreadJob *)arg;
    char sig[32], pace[32], want[96];
    uint8_t out[128];
    for (int i = 0; i < 40; i++) {
        snprintf(sig, sizeof(sig), "t%d-%d", job->id, i);
        snprintf(pace, sizeof(pace), "p%d-%d", job->id, i);
        snprintf(want, sizeof(want), "s2:%s\nn2:%s\n", sig, pace);
        int32_t n = bym_jsc_unlock(job->path, sig, pace, out, sizeof(out));
        assert(n == (int32_t)strlen(want) && strcmp((char *)out, want) == 0);
    }
    return NULL;
}

static void check_threads(const char *path) {
    pthread_t th[4];
    ThreadJob jobs[4];
    for (int i = 0; i < 4; i++) {
        jobs[i] = (ThreadJob){ path, i };
        assert(pthread_create(&th[i], NULL, unlock_worker, &jobs[i]) == 0);
    }
    for (int i = 0; i < 4; i++) assert(pthread_join(th[i], NULL) == 0);
}

static void dummy_handler(int sig) { (void)sig; }

static void check_signals(const char *path) {
    static const int sigs[4] = { SIGINT, SIGTERM, SIGWINCH, SIGUSR2 };
    struct sigaction before[4], after[4], custom;
    memset(&custom, 0, sizeof(custom));
    custom.sa_handler = dummy_handler;
    assert(sigaction(SIGUSR2, &custom, NULL) == 0);
    for (int i = 0; i < 4; i++) assert(sigaction(sigs[i], NULL, &before[i]) == 0);
    uint8_t out[128];
    assert(bym_jsc_unlock(path, "sig", "pace", out, sizeof(out)) > 0);
    for (int i = 0; i < 4; i++) {
        assert(sigaction(sigs[i], NULL, &after[i]) == 0);
        assert(before[i].sa_handler == after[i].sa_handler);
    }
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char path[256];
    snprintf(path, sizeof(path), "%s/player.js", argv[1]);
    write_text(path, "_result.sig=function(s){return 's0:'+s;};_result.n=function(n){return 'n0:'+n;};", 1700000000);
    check_signals(path);
    check_solves_and_reloads(path);
    check_refusals(argv[1]);
    write_text(path, "_result.sig=function(s){return 's2:'+s;};_result.n=function(n){return 'n2:'+n;};", 1700000008);
    check_threads(path);
    return 0;
}
#endif
