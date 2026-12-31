#include <stddef.h>

int vein_signin_cmd(const char *verb) {
    (void)verb;
    return 2;
}

int vein_update_cmd(const char *verb) {
    (void)verb;
    return 2;
}

int vein_unlock_prepare(const char *raw, const char *out) {
    (void)raw;
    (void)out;
    return 1;
}

int vein_unlock_solve(const char *script, const char *signature, const char *pace) {
    (void)script;
    (void)signature;
    (void)pace;
    return 1;
}
