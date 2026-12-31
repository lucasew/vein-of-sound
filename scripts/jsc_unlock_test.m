#include "jsc_unlock.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static void write_script(const char *path, const char *body, time_t sec) {
    FILE *f = fopen(path, "wb");
    assert(f);
    fwrite(body, 1, strlen(body), f);
    fclose(f);
    struct timeval tv[2] = { { sec, 0 }, { sec, 0 } };
    assert(utimes(path, tv) == 0);
}

static void check_solves_and_reloads(const char *path) {
    uint8_t out[256];
    const char *v1 = "var calls=0;_result.sig=function(s){calls++;return 's1:'+calls+':'+s;};_result.n=function(n){return 'n1:'+n;};";
    write_script(path, v1, 1700000001);
    int32_t n1 = bym_jsc_unlock(path, "abc", "xyz", out, sizeof(out));
    assert(n1 > 0 && strcmp((char *)out, "s1:1:abc\nn1:xyz\n") == 0);
    int32_t n2 = bym_jsc_unlock(path, "def", "uvw", out, sizeof(out));
    assert(n2 > 0 && strcmp((char *)out, "s1:2:def\nn1:uvw\n") == 0);
    const char *v2 = "_result.sig=function(s){return 's2:'+s;};_result.n=function(n){return 'n2:'+n;};";
    write_script(path, v2, 1700000002);
    int32_t n3 = bym_jsc_unlock(path, "ghi", "rst", out, sizeof(out));
    assert(n3 > 0 && strcmp((char *)out, "s2:ghi\nn2:rst\n") == 0);
}

static void check_refusals(const char *dir) {
    uint8_t out[64];
    char bad[256];
    snprintf(bad, sizeof(bad), "%s/bad.js", dir);
    write_script(bad, "syntax error {{{", 1700000003);
    assert(bym_jsc_unlock(NULL, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("", "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock("/nonexistent/vein.js", "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(bad, "a", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(bad, "\xff\xfe", "b", out, sizeof(out)) == -1);
    assert(bym_jsc_unlock(bad, "a", "b", out, 4) == -1);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    char path[256];
    snprintf(path, sizeof(path), "%s/player.js", argv[1]);
    check_solves_and_reloads(path);
    check_refusals(argv[1]);
    return 0;
}
