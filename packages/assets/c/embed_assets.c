#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const uint8_t asset_0[] = {
#embed "../../../assets/fonts/Geist-OFL.txt"
};
static const uint8_t asset_1[] = {
#embed "../../../assets/fonts/GrenzeGotisch-OFL.txt"
};
static const uint8_t asset_2[] = {
#embed "../../../assets/fonts/Hind-OFL.txt"
};
static const uint8_t asset_3[] = {
#embed "../../../assets/fonts/geist-bold.ttf"
};
static const uint8_t asset_4[] = {
#embed "../../../assets/fonts/geist-half.ttf"
};
static const uint8_t asset_5[] = {
#embed "../../../assets/fonts/geist-medium.ttf"
};
static const uint8_t asset_6[] = {
#embed "../../../assets/fonts/geist-regular.ttf"
};
static const uint8_t asset_7[] = {
#embed "../../../assets/fonts/gothic-title.ttf"
};
static const uint8_t asset_8[] = {
#embed "../../../assets/fonts/hind-bold.ttf"
};
static const uint8_t asset_9[] = {
#embed "../../../assets/fonts/hind-regular.ttf"
};
static const uint8_t asset_10[] = {
#embed "../../../assets/licenses/Blood-LICENSE.txt"
};
static const uint8_t asset_11[] = {
#embed "../../../assets/licenses/Blood-THIRD-PARTY-NOTICES.md"
};
static const uint8_t asset_12[] = {
#embed "../../../assets/licenses/Blood-UNICODE-LICENSE.txt"
};
static const uint8_t asset_13[] = {
#embed "../../../assets/solver/LICENSE"
};
static const uint8_t asset_14[] = {
#embed "../../../assets/solver/core.min.js"
};
static const uint8_t asset_15[] = {
#embed "../../../assets/solver/lib.min.js"
};

typedef struct { const char *path; const uint8_t *data; size_t len; } Asset;
static const Asset ASSETS[] = {
    { "fonts/Geist-OFL.txt", asset_0, sizeof(asset_0) },
    { "fonts/GrenzeGotisch-OFL.txt", asset_1, sizeof(asset_1) },
    { "fonts/Hind-OFL.txt", asset_2, sizeof(asset_2) },
    { "fonts/geist-bold.ttf", asset_3, sizeof(asset_3) },
    { "fonts/geist-half.ttf", asset_4, sizeof(asset_4) },
    { "fonts/geist-medium.ttf", asset_5, sizeof(asset_5) },
    { "fonts/geist-regular.ttf", asset_6, sizeof(asset_6) },
    { "fonts/gothic-title.ttf", asset_7, sizeof(asset_7) },
    { "fonts/hind-bold.ttf", asset_8, sizeof(asset_8) },
    { "fonts/hind-regular.ttf", asset_9, sizeof(asset_9) },
    { "licenses/Blood-LICENSE.txt", asset_10, sizeof(asset_10) },
    { "licenses/Blood-THIRD-PARTY-NOTICES.md", asset_11, sizeof(asset_11) },
    { "licenses/Blood-UNICODE-LICENSE.txt", asset_12, sizeof(asset_12) },
    { "solver/LICENSE", asset_13, sizeof(asset_13) },
    { "solver/core.min.js", asset_14, sizeof(asset_14) },
    { "solver/lib.min.js", asset_15, sizeof(asset_15) },
};

static int ensure_dir(const char *path) {
    if (mkdir(path, 0755) == 0) return 1;
    return errno == EEXIST && access(path, W_OK) == 0;
}

static int write_bytes(const char *path, const uint8_t *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, len, f) == len;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int write_asset(const char *root, const Asset *a) {
    char path[1024];
    int n = snprintf(path, sizeof path, "%s/%s", root, a->path);
    if (n <= 0 || (size_t)n >= sizeof path) return 0;
    return write_bytes(path, a->data, a->len);
}

static int write_dirs(const char *root) {
    static const char *dirs[] = { "fonts", "solver", "licenses" };
    char path[1024];
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
        int n = snprintf(path, sizeof path, "%s/%s", root, dirs[i]);
        if (n <= 0 || (size_t)n >= sizeof path) return 0;
        if (!ensure_dir(path)) return 0;
    }
    return 1;
}

static int write_all(const char *root) {
    for (size_t i = 0; i < sizeof(ASSETS) / sizeof(ASSETS[0]); i++) {
        if (!write_asset(root, &ASSETS[i])) return 0;
    }
    return 1;
}

int32_t bym_assets_write(const uint8_t *root, size_t root_len) {
    if (!root || root_len == 0 || root_len >= 900) return 0;
    char base[1024];
    memcpy(base, root, root_len);
    base[root_len] = 0;
    if (!ensure_dir(base)) return 0;
    if (!write_dirs(base)) return 0;
    return write_all(base);
}
