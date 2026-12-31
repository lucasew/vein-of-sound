#define _POSIX_C_SOURCE 200809L

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xcb/xcb.h>

#define GLASS_MAX_WINS 16u
#define GLASS_WM_WITHDRAWN 0u
#define GLASS_WM_ICONIC 3u

static atomic_int glass_seen = 1;
static pthread_once_t glass_once = PTHREAD_ONCE_INIT;

typedef struct {
    xcb_connection_t *conn;
    xcb_window_t root;
    uint32_t pid;
    char host[256];
    xcb_atom_t net_wm_pid;
    xcb_atom_t wm_state;
    xcb_atom_t net_wm_state;
    xcb_atom_t net_wm_state_hidden;
    xcb_atom_t net_client_list;
    xcb_atom_t ping;
    xcb_window_t wins[GLASS_MAX_WINS];
    uint32_t win_n;
} GlassX11;

static bool glass_x11_state_hidden(uint8_t map_state, bool has_wm_state, uint32_t wm_state, bool has_net_hidden) {
    if (map_state != XCB_MAP_STATE_VIEWABLE) return true;
    if (has_wm_state && (wm_state == GLASS_WM_ICONIC || wm_state == GLASS_WM_WITHDRAWN)) return true;
    return has_net_hidden;
}

static bool glass_atoms_contain(const xcb_atom_t *atoms, uint32_t count, xcb_atom_t needle) {
    if (needle == XCB_ATOM_NONE) return false;
    for (uint32_t i = 0; i < count; i++) {
        if (atoms[i] == needle) return true;
    }
    return false;
}

static xcb_atom_t intern_atom(xcb_connection_t *conn, const char *name) {
    xcb_intern_atom_cookie_t ck = xcb_intern_atom(conn, 0, (uint16_t)strlen(name), name);
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(conn, ck, NULL);
    xcb_atom_t atom = r ? r->atom : XCB_ATOM_NONE;
    free(r);
    return atom;
}

static void init_atoms(GlassX11 *g) {
    g->net_wm_pid = intern_atom(g->conn, "_NET_WM_PID");
    g->wm_state = intern_atom(g->conn, "WM_STATE");
    g->net_wm_state = intern_atom(g->conn, "_NET_WM_STATE");
    g->net_wm_state_hidden = intern_atom(g->conn, "_NET_WM_STATE_HIDDEN");
    g->net_client_list = intern_atom(g->conn, "_NET_CLIENT_LIST");
    g->ping = intern_atom(g->conn, "_VEIN_GLASS_PING");
}

static bool prop_u32(xcb_connection_t *conn, xcb_window_t win, xcb_atom_t prop, xcb_atom_t type, uint32_t *out) {
    if (prop == XCB_ATOM_NONE) return false;
    xcb_get_property_cookie_t ck = xcb_get_property(conn, 0, win, prop, type, 0, 1);
    xcb_get_property_reply_t *r = xcb_get_property_reply(conn, ck, NULL);
    bool ok = r && r->format == 32 && xcb_get_property_value_length(r) >= 4;
    if (ok) memcpy(out, xcb_get_property_value(r), sizeof(*out));
    free(r);
    return ok;
}

static bool host_matches(const GlassX11 *g, xcb_window_t win) {
    if (!g->host[0]) return true;
    xcb_get_property_cookie_t ck = xcb_get_property(g->conn, 0, win, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_STRING, 0, 64);
    xcb_get_property_reply_t *r = xcb_get_property_reply(g->conn, ck, NULL);
    if (!r || r->type == XCB_ATOM_NONE) {
        free(r);
        return true;
    }
    int len = xcb_get_property_value_length(r);
    size_t want = strlen(g->host);
    bool ok = len == (int)want && memcmp(xcb_get_property_value(r), g->host, want) == 0;
    free(r);
    return ok;
}

static bool is_own_window(const GlassX11 *g, xcb_window_t win) {
    uint32_t pid = 0;
    if (!prop_u32(g->conn, win, g->net_wm_pid, XCB_ATOM_CARDINAL, &pid)) return false;
    return pid == g->pid && host_matches(g, win);
}

static bool has_tracked(const GlassX11 *g, xcb_window_t win) {
    for (uint32_t i = 0; i < g->win_n; i++) {
        if (g->wins[i] == win) return true;
    }
    return false;
}

static bool track_window(GlassX11 *g, xcb_window_t win) {
    if (has_tracked(g, win) || g->win_n >= GLASS_MAX_WINS) return false;
    if (!is_own_window(g, win)) return false;
    g->wins[g->win_n++] = win;
    uint32_t mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(g->conn, win, XCB_CW_EVENT_MASK, &mask);
    xcb_flush(g->conn);
    return true;
}

static bool untrack_window(GlassX11 *g, xcb_window_t win) {
    for (uint32_t i = 0; i < g->win_n; i++) {
        if (g->wins[i] != win) continue;
        g->wins[i] = g->wins[--g->win_n];
        return true;
    }
    return false;
}

static bool has_net_hidden(const GlassX11 *g, xcb_window_t win) {
    if (g->net_wm_state == XCB_ATOM_NONE || g->net_wm_state_hidden == XCB_ATOM_NONE) return false;
    xcb_get_property_cookie_t ck = xcb_get_property(g->conn, 0, win, g->net_wm_state, XCB_ATOM_ATOM, 0, 64);
    xcb_get_property_reply_t *r = xcb_get_property_reply(g->conn, ck, NULL);
    bool hidden = false;
    if (r && r->format == 32) {
        uint32_t count = (uint32_t)xcb_get_property_value_length(r) / 4u;
        hidden = glass_atoms_contain((const xcb_atom_t *)xcb_get_property_value(r), count, g->net_wm_state_hidden);
    }
    free(r);
    return hidden;
}

static bool window_is_hidden(const GlassX11 *g, xcb_window_t win) {
    xcb_get_window_attributes_cookie_t ck = xcb_get_window_attributes(g->conn, win);
    xcb_get_window_attributes_reply_t *attr = xcb_get_window_attributes_reply(g->conn, ck, NULL);
    if (!attr) return false;
    uint8_t map_state = attr->map_state;
    free(attr);
    uint32_t wm_st = 0;
    bool has_wm = prop_u32(g->conn, win, g->wm_state, XCB_ATOM_ANY, &wm_st);
    return glass_x11_state_hidden(map_state, has_wm, wm_st, has_net_hidden(g, win));
}

static void ping_windows(const GlassX11 *g) {
    if (g->ping == XCB_ATOM_NONE) return;
    for (uint32_t i = 0; i < g->win_n; i++) {
        xcb_client_message_event_t ev;
        memset(&ev, 0, sizeof(ev));
        ev.response_type = XCB_CLIENT_MESSAGE;
        ev.format = 32;
        ev.window = g->wins[i];
        ev.type = g->ping;
        xcb_send_event(g->conn, 0, g->wins[i], 0, (const char *)&ev);
    }
    xcb_flush(g->conn);
}

static void refresh_x11(const GlassX11 *g) {
    int seen = g->win_n == 0 ? 1 : 0;
    for (uint32_t i = 0; i < g->win_n && !seen; i++) {
        if (!window_is_hidden(g, g->wins[i])) seen = 1;
    }
    if (atomic_exchange(&glass_seen, seen) != seen) ping_windows(g);
}

static bool scan_client_list(GlassX11 *g) {
    if (g->net_client_list == XCB_ATOM_NONE) return false;
    xcb_get_property_cookie_t ck = xcb_get_property(g->conn, 0, g->root, g->net_client_list, XCB_ATOM_WINDOW, 0, 1024);
    xcb_get_property_reply_t *r = xcb_get_property_reply(g->conn, ck, NULL);
    bool added = false;
    if (r && r->format == 32) {
        const xcb_window_t *list = (const xcb_window_t *)xcb_get_property_value(r);
        uint32_t count = (uint32_t)xcb_get_property_value_length(r) / 4u;
        for (uint32_t i = 0; i < count; i++) added |= track_window(g, list[i]);
    }
    free(r);
    return added;
}

static bool scan_tree(GlassX11 *g, xcb_window_t parent, int depth) {
    xcb_query_tree_cookie_t ck = xcb_query_tree(g->conn, parent);
    xcb_query_tree_reply_t *r = xcb_query_tree_reply(g->conn, ck, NULL);
    if (!r) return false;
    xcb_window_t *kids = xcb_query_tree_children(r);
    int n = xcb_query_tree_children_length(r);
    bool added = false;
    for (int i = 0; i < n; i++) {
        added |= track_window(g, kids[i]);
        if (depth > 0) added |= scan_tree(g, kids[i], depth - 1);
    }
    free(r);
    return added;
}

static bool handle_x11_prop(GlassX11 *g, const xcb_property_notify_event_t *pn) {
    if (pn->window == g->root) return pn->atom == g->net_client_list && scan_client_list(g);
    if (!has_tracked(g, pn->window)) return false;
    return pn->atom == g->wm_state || pn->atom == g->net_wm_state;
}

static bool handle_x11_map(GlassX11 *g, const xcb_map_notify_event_t *mn) {
    if (has_tracked(g, mn->window) || track_window(g, mn->window)) return true;
    return mn->event == g->root && g->win_n > 0;
}

static bool handle_x11_unmap(const GlassX11 *g, const xcb_unmap_notify_event_t *un) {
    return has_tracked(g, un->window) || (un->event == g->root && g->win_n > 0);
}

static bool handle_x11_structure(GlassX11 *g, uint8_t type, const xcb_generic_event_t *ev) {
    if (type == XCB_REPARENT_NOTIFY) {
        const xcb_reparent_notify_event_t *rn = (const xcb_reparent_notify_event_t *)ev;
        return has_tracked(g, rn->window) || track_window(g, rn->window);
    }
    if (type == XCB_DESTROY_NOTIFY) return untrack_window(g, ((const xcb_destroy_notify_event_t *)ev)->window);
    return false;
}

static bool handle_x11_event(GlassX11 *g, const xcb_generic_event_t *ev) {
    uint8_t type = ev->response_type & 0x7fu;
    if (type == XCB_PROPERTY_NOTIFY) return handle_x11_prop(g, (const xcb_property_notify_event_t *)ev);
    if (type == XCB_MAP_NOTIFY) return handle_x11_map(g, (const xcb_map_notify_event_t *)ev);
    if (type == XCB_UNMAP_NOTIFY) return handle_x11_unmap(g, (const xcb_unmap_notify_event_t *)ev);
    return handle_x11_structure(g, type, ev);
}

static xcb_window_t screen_root(xcb_connection_t *conn, int screen_num) {
    const xcb_setup_t *setup = xcb_get_setup(conn);
    if (!setup) return XCB_WINDOW_NONE;
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(setup);
    for (int i = 0; i < screen_num && it.rem; i++) xcb_screen_next(&it);
    return it.data ? it.data->root : XCB_WINDOW_NONE;
}

static void pump_x11_events(GlassX11 *g) {
    xcb_generic_event_t *ev;
    while ((ev = xcb_wait_for_event(g->conn)) != NULL) {
        bool dirty = handle_x11_event(g, ev);
        free(ev);
        while ((ev = xcb_poll_for_event(g->conn)) != NULL) {
            dirty |= handle_x11_event(g, ev);
            free(ev);
        }
        if (dirty) refresh_x11(g);
    }
}

static void run_x11_session(GlassX11 *g) {
    init_atoms(g);
    uint32_t mask = XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY | XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_change_window_attributes(g->conn, g->root, XCB_CW_EVENT_MASK, &mask);
    xcb_flush(g->conn);
    if (scan_client_list(g) || scan_tree(g, g->root, 1)) refresh_x11(g);
    pump_x11_events(g);
}

static void watch_x11(void) {
    int screen_num = 0;
    xcb_connection_t *conn = xcb_connect(NULL, &screen_num);
    if (!conn || xcb_connection_has_error(conn)) {
        if (conn) xcb_disconnect(conn);
        return;
    }
    GlassX11 g;
    memset(&g, 0, sizeof(g));
    g.conn = conn;
    g.root = screen_root(conn, screen_num);
    g.pid = (uint32_t)getpid();
    if (gethostname(g.host, sizeof(g.host) - 1u) != 0) g.host[0] = '\0';
    if (g.root != XCB_WINDOW_NONE) run_x11_session(&g);
    atomic_store(&glass_seen, 1);
    xcb_disconnect(conn);
}

static bool env_set(const char *name) {
    const char *value = getenv(name);
    return value && value[0];
}

static void *watch_main(void *arg) {
    (void)arg;
    watch_x11();
    return NULL;
}

static void start_watcher(void) {
    pthread_t th;
    if (pthread_create(&th, NULL, watch_main, NULL) == 0) pthread_detach(th);
}

void bym_glass_settle(void) {
    if (env_set("WAYLAND_DISPLAY") || !env_set("DISPLAY")) return;
    pthread_once(&glass_once, start_watcher);
}

int bym_glass_seen(void) {
    return atomic_load(&glass_seen);
}
