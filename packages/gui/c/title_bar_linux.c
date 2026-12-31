#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "wayland_min.h"
#include "xcb_min.h"

static void on_global(void *found, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
    (void)registry; (void)name; (void)version;
    if (strcmp(interface, "zxdg_decoration_manager_v1") == 0) *(bool *)found = true;
}

static void on_global_remove(void *found, struct wl_registry *registry, uint32_t name) {
    (void)found; (void)registry; (void)name;
}

static const struct wl_registry_listener listener = { on_global, on_global_remove };

static bool wayland_lacks_title_bars(void) {
    struct wl_display *display = wl_display_connect(NULL);
    if (!display) return false;
    bool found = false;
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &listener, &found);
    bool answered = wl_display_roundtrip(display) >= 0;
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return answered && !found;
}

static bool x11_opens(void) {
    xcb_connection_t *link = xcb_connect(NULL, NULL);
    bool opened = xcb_connection_has_error(link) == 0;
    xcb_disconnect(link);
    return opened;
}

void bym_glass_keep_title_bar(void) {
    if (getenv("WAYLAND_DISPLAY") && wayland_lacks_title_bars() && x11_opens()) unsetenv("WAYLAND_DISPLAY");
}
