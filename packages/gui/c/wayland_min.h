#ifndef VEIN_WAYLAND_MIN_H
#define VEIN_WAYLAND_MIN_H

#include <dlfcn.h>
#include <stdint.h>

struct wl_display;
struct wl_registry;
struct wl_proxy;
struct wl_interface {
    const char *name;
    int version;
    int method_count;
    const void *methods;
    int event_count;
    const void *events;
};

struct wl_registry_listener {
    void (*global)(void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version);
    void (*global_remove)(void *data, struct wl_registry *registry, uint32_t name);
};

#ifdef BYM_WAYLAND_DIRECT
extern const struct wl_interface wl_registry_interface;
struct wl_display *wl_display_connect(const char *name);
void wl_display_disconnect(struct wl_display *display);
struct wl_proxy *wl_proxy_marshal_flags(struct wl_proxy *proxy, uint32_t opcode, const struct wl_interface *interface, uint32_t version, uint32_t flags, ...);
uint32_t wl_proxy_get_version(struct wl_proxy *proxy);
int wl_proxy_add_listener(struct wl_proxy *proxy, void (**implementation)(void), void *data);
void wl_proxy_destroy(struct wl_proxy *proxy);
int wl_display_roundtrip(struct wl_display *display);
#define BYM_WL_REGISTRY_INTERFACE (&wl_registry_interface)
#else
typedef struct {
    struct wl_display *(*display_connect)(const char *);
    void (*display_disconnect)(struct wl_display *);
    struct wl_proxy *(*marshal_flags)(struct wl_proxy *, uint32_t, const struct wl_interface *, uint32_t, uint32_t, ...);
    uint32_t (*get_version)(struct wl_proxy *);
    int (*add_listener)(struct wl_proxy *, void (**)(void), void *);
    void (*proxy_destroy)(struct wl_proxy *);
    int (*roundtrip)(struct wl_display *);
    const struct wl_interface *registry_interface;
} BymWlApi;

static BymWlApi bym_wl;
static int bym_wl_ready;

static int bym_wl_load(void) {
    if (bym_wl_ready) return bym_wl.display_connect != NULL;
    bym_wl_ready = 1;
    void *lib = dlopen("libwayland-client.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return 0;
#define BYM_WL_LOAD(field, name) do { *(void **)(&bym_wl.field) = dlsym(lib, name); } while (0)
    BYM_WL_LOAD(display_connect, "wl_display_connect");
    BYM_WL_LOAD(display_disconnect, "wl_display_disconnect");
    BYM_WL_LOAD(marshal_flags, "wl_proxy_marshal_flags");
    BYM_WL_LOAD(get_version, "wl_proxy_get_version");
    BYM_WL_LOAD(add_listener, "wl_proxy_add_listener");
    BYM_WL_LOAD(proxy_destroy, "wl_proxy_destroy");
    BYM_WL_LOAD(roundtrip, "wl_display_roundtrip");
    bym_wl.registry_interface = (const struct wl_interface *)dlsym(lib, "wl_registry_interface");
#undef BYM_WL_LOAD
    return bym_wl.display_connect != NULL;
}

static inline struct wl_display *wl_display_connect(const char *name) {
    return bym_wl_load() ? bym_wl.display_connect(name) : NULL;
}

static inline void wl_display_disconnect(struct wl_display *display) {
    if (bym_wl_load() && bym_wl.display_disconnect) bym_wl.display_disconnect(display);
}

static inline struct wl_proxy *wl_proxy_marshal_flags(struct wl_proxy *proxy, uint32_t opcode, const struct wl_interface *interface, uint32_t version, uint32_t flags, ...) {
    if (bym_wl_load() && bym_wl.marshal_flags) return bym_wl.marshal_flags(proxy, opcode, interface, version, flags, NULL);
    return NULL;
}

static inline uint32_t wl_proxy_get_version(struct wl_proxy *proxy) {
    return (bym_wl_load() && bym_wl.get_version) ? bym_wl.get_version(proxy) : 0;
}

static inline int wl_proxy_add_listener(struct wl_proxy *proxy, void (**implementation)(void), void *data) {
    return (bym_wl_load() && bym_wl.add_listener) ? bym_wl.add_listener(proxy, implementation, data) : -1;
}

static inline void wl_proxy_destroy(struct wl_proxy *proxy) {
    if (bym_wl_load() && bym_wl.proxy_destroy) bym_wl.proxy_destroy(proxy);
}

static inline int wl_display_roundtrip(struct wl_display *display) {
    return (bym_wl_load() && bym_wl.roundtrip) ? bym_wl.roundtrip(display) : -1;
}

#define BYM_WL_REGISTRY_INTERFACE (bym_wl.registry_interface)
#endif

static inline struct wl_registry *wl_display_get_registry(struct wl_display *display) {
    struct wl_proxy *registry = wl_proxy_marshal_flags((struct wl_proxy *)display, 1u, BYM_WL_REGISTRY_INTERFACE, wl_proxy_get_version((struct wl_proxy *)display), 0u, NULL);
    return (struct wl_registry *)registry;
}

static inline int wl_registry_add_listener(struct wl_registry *registry, const struct wl_registry_listener *listener, void *data) {
    return wl_proxy_add_listener((struct wl_proxy *)registry, (void (**)(void))listener, data);
}

static inline void wl_registry_destroy(struct wl_registry *registry) {
    wl_proxy_destroy((struct wl_proxy *)registry);
}

#endif
