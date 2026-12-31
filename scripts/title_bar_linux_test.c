#define BYM_XCB_DIRECT 1
#define BYM_WAYLAND_DIRECT 1
#include "title_bar_linux.c"
#undef NDEBUG
#include <assert.h>

static struct {
    const char *offers;
    int wayland_answers, x11_answers;
    const struct wl_registry_listener *listener;
    void *found;
} fake;

static int token;

const struct wl_interface wl_registry_interface;

struct wl_display *wl_display_connect(const char *name) { (void)name; return (void *)&token; }
void wl_display_disconnect(struct wl_display *d) { (void)d; }
uint32_t wl_proxy_get_version(struct wl_proxy *p) { (void)p; return 1; }
void wl_proxy_destroy(struct wl_proxy *p) { (void)p; }

struct wl_proxy *wl_proxy_marshal_flags(struct wl_proxy *p, uint32_t op, const struct wl_interface *i, uint32_t version, uint32_t flags, ...) {
    (void)op; (void)i; (void)version; (void)flags;
    return p;
}

int wl_proxy_add_listener(struct wl_proxy *p, void (**listener)(void), void *found) {
    (void)p;
    fake.listener = (const void *)listener;
    fake.found = found;
    return 0;
}

int wl_display_roundtrip(struct wl_display *d) {
    (void)d;
    if (!fake.wayland_answers) return -1;
    fake.listener->global(fake.found, NULL, 1, "xdg_wm_base", 1);
    if (fake.offers) fake.listener->global(fake.found, NULL, 2, fake.offers, 1);
    return 2;
}

xcb_connection_t *xcb_connect(const char *name, int *screen) { (void)name; (void)screen; return (void *)&token; }
int xcb_connection_has_error(xcb_connection_t *c) { (void)c; return !fake.x11_answers; }
void xcb_disconnect(xcb_connection_t *c) { (void)c; }

static bool stays_on_wayland(const char *offers, int wayland_answers, int x11_answers) {
    fake.offers = offers;
    fake.wayland_answers = wayland_answers;
    fake.x11_answers = x11_answers;
    setenv("WAYLAND_DISPLAY", "wayland-0", 1);
    bym_glass_keep_title_bar();
    return getenv("WAYLAND_DISPLAY") != NULL;
}

int main(void) {
    assert(!stays_on_wayland(NULL, 1, 1));
    assert(stays_on_wayland("zxdg_decoration_manager_v1", 1, 1));
    assert(stays_on_wayland(NULL, 1, 0));
    assert(stays_on_wayland(NULL, 0, 1));
    return 0;
}
