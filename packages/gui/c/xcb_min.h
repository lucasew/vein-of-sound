#ifndef VEIN_XCB_MIN_H
#define VEIN_XCB_MIN_H

#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

typedef struct xcb_connection_t xcb_connection_t;
typedef uint32_t xcb_window_t;
typedef uint32_t xcb_atom_t;
typedef uint32_t xcb_colormap_t;
typedef uint32_t xcb_visualid_t;
typedef uint8_t xcb_keycode_t;
typedef uint32_t xcb_timestamp_t;

typedef struct { uint32_t sequence; } xcb_void_cookie_t;
typedef struct { uint32_t sequence; } xcb_intern_atom_cookie_t;
typedef struct { uint32_t sequence; } xcb_get_property_cookie_t;
typedef struct { uint32_t sequence; } xcb_query_tree_cookie_t;
typedef struct { uint32_t sequence; } xcb_get_window_attributes_cookie_t;

typedef struct {
    uint8_t response_type;
    uint8_t pad0;
    uint16_t sequence;
    uint32_t pad[7];
    uint32_t full_sequence;
} xcb_generic_event_t;

typedef struct {
    uint8_t response_type;
    uint8_t error_code;
    uint16_t sequence;
    uint32_t resource_id;
    uint16_t minor_code;
    uint8_t major_code;
    uint8_t pad0;
    uint32_t pad[5];
    uint32_t full_sequence;
} xcb_generic_error_t;

struct xcb_screen_t {
    xcb_window_t root;
    xcb_colormap_t default_colormap;
    uint32_t white_pixel;
    uint32_t black_pixel;
    uint32_t current_input_masks;
    uint16_t width_in_pixels;
    uint16_t height_in_pixels;
    uint16_t width_in_millimeters;
    uint16_t height_in_millimeters;
    uint16_t min_installed_maps;
    uint16_t max_installed_maps;
    xcb_visualid_t root_visual;
    uint8_t backing_stores;
    uint8_t save_unders;
    uint8_t root_depth;
    uint8_t allowed_depths_len;
};

typedef struct xcb_screen_t xcb_screen_t;

typedef struct {
    xcb_screen_t *data;
    int rem;
    int index;
} xcb_screen_iterator_t;

typedef struct xcb_setup_t {
    uint8_t status;
    uint8_t pad0;
    uint16_t protocol_major_version;
    uint16_t protocol_minor_version;
    uint16_t length;
    uint32_t release_number;
    uint32_t resource_id_base;
    uint32_t resource_id_mask;
    uint32_t motion_buffer_size;
    uint16_t vendor_len;
    uint16_t maximum_request_length;
    uint8_t roots_len;
    uint8_t pixmap_formats_len;
    uint8_t image_byte_order;
    uint8_t bitmap_format_bit_order;
    uint8_t bitmap_format_scanline_unit;
    uint8_t bitmap_format_scanline_pad;
    xcb_keycode_t min_keycode;
    xcb_keycode_t max_keycode;
    uint8_t pad1[4];
} xcb_setup_t;

typedef struct xcb_intern_atom_reply_t {
    uint8_t response_type;
    uint8_t pad0;
    uint16_t sequence;
    uint32_t length;
    xcb_atom_t atom;
} xcb_intern_atom_reply_t;

typedef struct xcb_get_property_reply_t {
    uint8_t response_type;
    uint8_t format;
    uint16_t sequence;
    uint32_t length;
    xcb_atom_t type;
    uint32_t bytes_after;
    uint32_t value_len;
    uint8_t pad0[12];
} xcb_get_property_reply_t;

typedef struct xcb_query_tree_reply_t xcb_query_tree_reply_t;

typedef struct xcb_get_window_attributes_reply_t {
    uint8_t response_type;
    uint8_t backing_store;
    uint16_t sequence;
    uint32_t length;
    xcb_visualid_t visual;
    uint16_t _class;
    uint8_t bit_gravity;
    uint8_t win_gravity;
    uint32_t backing_planes;
    uint32_t backing_pixel;
    uint8_t save_under;
    uint8_t map_is_installed;
    uint8_t map_state;
    uint8_t override_redirect;
    xcb_colormap_t colormap;
    uint32_t all_event_masks;
    uint32_t your_event_mask;
    uint16_t do_not_propagate_mask;
    uint8_t pad0[2];
} xcb_get_window_attributes_reply_t;

typedef struct {
    xcb_window_t event;
    xcb_window_t window;
} xcb_destroy_notify_event_t;

typedef struct {
    xcb_window_t event;
    xcb_window_t window;
    uint8_t from_configure;
    uint8_t pad1[3];
} xcb_unmap_notify_event_t;

typedef struct {
    xcb_window_t event;
    xcb_window_t window;
    uint8_t override_redirect;
    uint8_t pad1[3];
} xcb_map_notify_event_t;

typedef struct {
    xcb_window_t event;
    xcb_window_t window;
    xcb_window_t parent;
    int16_t x;
    int16_t y;
    uint8_t override_redirect;
    uint8_t pad1[3];
} xcb_reparent_notify_event_t;

typedef struct {
    xcb_window_t window;
    xcb_atom_t atom;
    xcb_timestamp_t time;
    uint8_t state;
    uint8_t pad1[3];
} xcb_property_notify_event_t;

typedef union {
    uint32_t data32[5];
} xcb_client_message_data_t;

typedef struct {
    uint8_t response_type;
    uint8_t format;
    uint16_t sequence;
    xcb_window_t window;
    xcb_atom_t type;
    xcb_client_message_data_t data;
} xcb_client_message_event_t;

#define XCB_NONE 0u
#define XCB_WINDOW_NONE 0u
#define XCB_ATOM_NONE 0u
#define XCB_ATOM_ANY 0u
#define XCB_ATOM_ATOM 4u
#define XCB_ATOM_CARDINAL 6u
#define XCB_ATOM_STRING 31u
#define XCB_ATOM_WM_CLIENT_MACHINE 36u
#define XCB_ATOM_WINDOW 33u
#define XCB_CLIENT_MESSAGE 33u
#define XCB_CW_EVENT_MASK 2048u
#define XCB_MAP_STATE_UNMAPPED 0u
#define XCB_MAP_STATE_UNVIEWABLE 1u
#define XCB_MAP_STATE_VIEWABLE 2u
#define XCB_DESTROY_NOTIFY 17u
#define XCB_UNMAP_NOTIFY 18u
#define XCB_MAP_NOTIFY 19u
#define XCB_REPARENT_NOTIFY 21u
#define XCB_PROPERTY_NOTIFY 28u
#define XCB_EVENT_MASK_STRUCTURE_NOTIFY 131072u
#define XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY 524288u
#define XCB_EVENT_MASK_PROPERTY_CHANGE 4194304u

#ifdef BYM_XCB_DIRECT
xcb_connection_t *xcb_connect(const char *displayname, int *screenp);
int xcb_connection_has_error(xcb_connection_t *c);
void xcb_disconnect(xcb_connection_t *c);
const xcb_setup_t *xcb_get_setup(xcb_connection_t *c);
xcb_screen_iterator_t xcb_setup_roots_iterator(const xcb_setup_t *R);
void xcb_screen_next(xcb_screen_iterator_t *i);
xcb_intern_atom_cookie_t xcb_intern_atom(xcb_connection_t *c, uint8_t only_if_exists, uint16_t name_len, const char *name);
xcb_intern_atom_reply_t *xcb_intern_atom_reply(xcb_connection_t *c, xcb_intern_atom_cookie_t cookie, xcb_generic_error_t **e);
xcb_get_property_cookie_t xcb_get_property(xcb_connection_t *c, uint8_t _delete, xcb_window_t window, xcb_atom_t property, xcb_atom_t type, uint32_t long_offset, uint32_t long_length);
xcb_get_property_reply_t *xcb_get_property_reply(xcb_connection_t *c, xcb_get_property_cookie_t cookie, xcb_generic_error_t **e);
void *xcb_get_property_value(const xcb_get_property_reply_t *R);
int xcb_get_property_value_length(const xcb_get_property_reply_t *R);
xcb_void_cookie_t xcb_change_window_attributes(xcb_connection_t *c, xcb_window_t window, uint32_t value_mask, const void *value_list);
int xcb_flush(xcb_connection_t *c);
xcb_void_cookie_t xcb_send_event(xcb_connection_t *c, uint8_t propagate, xcb_window_t destination, uint32_t event_mask, const char *event);
xcb_query_tree_cookie_t xcb_query_tree(xcb_connection_t *c, xcb_window_t window);
xcb_query_tree_reply_t *xcb_query_tree_reply(xcb_connection_t *c, xcb_query_tree_cookie_t cookie, xcb_generic_error_t **e);
xcb_window_t *xcb_query_tree_children(const xcb_query_tree_reply_t *R);
int xcb_query_tree_children_length(const xcb_query_tree_reply_t *R);
xcb_get_window_attributes_cookie_t xcb_get_window_attributes(xcb_connection_t *c, xcb_window_t window);
xcb_get_window_attributes_reply_t *xcb_get_window_attributes_reply(xcb_connection_t *c, xcb_get_window_attributes_cookie_t cookie, xcb_generic_error_t **e);
xcb_generic_event_t *xcb_wait_for_event(xcb_connection_t *c);
xcb_generic_event_t *xcb_poll_for_event(xcb_connection_t *c);
#else
typedef struct {
    xcb_connection_t *(*connect)(const char *, int *);
    int (*connection_has_error)(xcb_connection_t *);
    void (*disconnect)(xcb_connection_t *);
    const xcb_setup_t *(*get_setup)(xcb_connection_t *);
    xcb_screen_iterator_t (*setup_roots_iterator)(const xcb_setup_t *);
    void (*screen_next)(xcb_screen_iterator_t *);
    xcb_intern_atom_cookie_t (*intern_atom)(xcb_connection_t *, uint8_t, uint16_t, const char *);
    xcb_intern_atom_reply_t *(*intern_atom_reply)(xcb_connection_t *, xcb_intern_atom_cookie_t, xcb_generic_error_t **);
    xcb_get_property_cookie_t (*get_property)(xcb_connection_t *, uint8_t, xcb_window_t, xcb_atom_t, xcb_atom_t, uint32_t, uint32_t);
    xcb_get_property_reply_t *(*get_property_reply)(xcb_connection_t *, xcb_get_property_cookie_t, xcb_generic_error_t **);
    void *(*get_property_value)(const xcb_get_property_reply_t *);
    int (*get_property_value_length)(const xcb_get_property_reply_t *);
    xcb_void_cookie_t (*change_window_attributes)(xcb_connection_t *, xcb_window_t, uint32_t, const void *);
    int (*flush)(xcb_connection_t *);
    xcb_void_cookie_t (*send_event)(xcb_connection_t *, uint8_t, xcb_window_t, uint32_t, const char *);
    xcb_query_tree_cookie_t (*query_tree)(xcb_connection_t *, xcb_window_t);
    xcb_query_tree_reply_t *(*query_tree_reply)(xcb_connection_t *, xcb_query_tree_cookie_t, xcb_generic_error_t **);
    xcb_window_t *(*query_tree_children)(const xcb_query_tree_reply_t *);
    int (*query_tree_children_length)(const xcb_query_tree_reply_t *);
    xcb_get_window_attributes_cookie_t (*get_window_attributes)(xcb_connection_t *, xcb_window_t);
    xcb_get_window_attributes_reply_t *(*get_window_attributes_reply)(xcb_connection_t *, xcb_get_window_attributes_cookie_t, xcb_generic_error_t **);
    xcb_generic_event_t *(*wait_for_event)(xcb_connection_t *);
    xcb_generic_event_t *(*poll_for_event)(xcb_connection_t *);
} BymXcbApi;

static BymXcbApi bym_xcb;
static int bym_xcb_ready;

static int bym_xcb_load(void) {
    if (bym_xcb_ready) return bym_xcb.connect != NULL;
    bym_xcb_ready = 1;
    void *lib = dlopen("libxcb.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return 0;
#define BYM_XCB_LOAD(field, name) do { *(void **)(&bym_xcb.field) = dlsym(lib, name); } while (0)
    BYM_XCB_LOAD(connect, "xcb_connect");
    BYM_XCB_LOAD(connection_has_error, "xcb_connection_has_error");
    BYM_XCB_LOAD(disconnect, "xcb_disconnect");
    BYM_XCB_LOAD(get_setup, "xcb_get_setup");
    BYM_XCB_LOAD(setup_roots_iterator, "xcb_setup_roots_iterator");
    BYM_XCB_LOAD(screen_next, "xcb_screen_next");
    BYM_XCB_LOAD(intern_atom, "xcb_intern_atom");
    BYM_XCB_LOAD(intern_atom_reply, "xcb_intern_atom_reply");
    BYM_XCB_LOAD(get_property, "xcb_get_property");
    BYM_XCB_LOAD(get_property_reply, "xcb_get_property_reply");
    BYM_XCB_LOAD(get_property_value, "xcb_get_property_value");
    BYM_XCB_LOAD(get_property_value_length, "xcb_get_property_value_length");
    BYM_XCB_LOAD(change_window_attributes, "xcb_change_window_attributes");
    BYM_XCB_LOAD(flush, "xcb_flush");
    BYM_XCB_LOAD(send_event, "xcb_send_event");
    BYM_XCB_LOAD(query_tree, "xcb_query_tree");
    BYM_XCB_LOAD(query_tree_reply, "xcb_query_tree_reply");
    BYM_XCB_LOAD(query_tree_children, "xcb_query_tree_children");
    BYM_XCB_LOAD(query_tree_children_length, "xcb_query_tree_children_length");
    BYM_XCB_LOAD(get_window_attributes, "xcb_get_window_attributes");
    BYM_XCB_LOAD(get_window_attributes_reply, "xcb_get_window_attributes_reply");
    BYM_XCB_LOAD(wait_for_event, "xcb_wait_for_event");
    BYM_XCB_LOAD(poll_for_event, "xcb_poll_for_event");
#undef BYM_XCB_LOAD
    return bym_xcb.connect != NULL;
}

static inline xcb_connection_t *xcb_connect(const char *displayname, int *screenp) {
    return bym_xcb_load() ? bym_xcb.connect(displayname, screenp) : NULL;
}

static inline int xcb_connection_has_error(xcb_connection_t *c) {
    return (bym_xcb_load() && bym_xcb.connection_has_error) ? bym_xcb.connection_has_error(c) : 1;
}

static inline void xcb_disconnect(xcb_connection_t *c) {
    if (bym_xcb_load() && bym_xcb.disconnect) bym_xcb.disconnect(c);
}

static inline const xcb_setup_t *xcb_get_setup(xcb_connection_t *c) {
    return (bym_xcb_load() && bym_xcb.get_setup) ? bym_xcb.get_setup(c) : NULL;
}

static inline xcb_screen_iterator_t xcb_setup_roots_iterator(const xcb_setup_t *R) {
    xcb_screen_iterator_t out = { NULL, 0, 0 };
    if (bym_xcb_load() && bym_xcb.setup_roots_iterator) return bym_xcb.setup_roots_iterator(R);
    return out;
}

static inline void xcb_screen_next(xcb_screen_iterator_t *i) {
    if (bym_xcb_load() && bym_xcb.screen_next) bym_xcb.screen_next(i);
}

static inline xcb_intern_atom_cookie_t xcb_intern_atom(xcb_connection_t *c, uint8_t only_if_exists, uint16_t name_len, const char *name) {
    xcb_intern_atom_cookie_t out = { 0 };
    if (bym_xcb_load() && bym_xcb.intern_atom) return bym_xcb.intern_atom(c, only_if_exists, name_len, name);
    return out;
}

static inline xcb_intern_atom_reply_t *xcb_intern_atom_reply(xcb_connection_t *c, xcb_intern_atom_cookie_t cookie, xcb_generic_error_t **e) {
    return (bym_xcb_load() && bym_xcb.intern_atom_reply) ? bym_xcb.intern_atom_reply(c, cookie, e) : NULL;
}

static inline xcb_get_property_cookie_t xcb_get_property(xcb_connection_t *c, uint8_t _delete, xcb_window_t window, xcb_atom_t property, xcb_atom_t type, uint32_t long_offset, uint32_t long_length) {
    xcb_get_property_cookie_t out = { 0 };
    if (bym_xcb_load() && bym_xcb.get_property) return bym_xcb.get_property(c, _delete, window, property, type, long_offset, long_length);
    return out;
}

static inline xcb_get_property_reply_t *xcb_get_property_reply(xcb_connection_t *c, xcb_get_property_cookie_t cookie, xcb_generic_error_t **e) {
    return (bym_xcb_load() && bym_xcb.get_property_reply) ? bym_xcb.get_property_reply(c, cookie, e) : NULL;
}

static inline void *xcb_get_property_value(const xcb_get_property_reply_t *R) {
    return (bym_xcb_load() && bym_xcb.get_property_value) ? bym_xcb.get_property_value(R) : NULL;
}

static inline int xcb_get_property_value_length(const xcb_get_property_reply_t *R) {
    return (bym_xcb_load() && bym_xcb.get_property_value_length) ? bym_xcb.get_property_value_length(R) : 0;
}

static inline xcb_void_cookie_t xcb_change_window_attributes(xcb_connection_t *c, xcb_window_t window, uint32_t value_mask, const void *value_list) {
    xcb_void_cookie_t out = { 0 };
    if (bym_xcb_load() && bym_xcb.change_window_attributes) return bym_xcb.change_window_attributes(c, window, value_mask, value_list);
    return out;
}

static inline int xcb_flush(xcb_connection_t *c) {
    return (bym_xcb_load() && bym_xcb.flush) ? bym_xcb.flush(c) : 0;
}

static inline xcb_void_cookie_t xcb_send_event(xcb_connection_t *c, uint8_t propagate, xcb_window_t destination, uint32_t event_mask, const char *event) {
    xcb_void_cookie_t out = { 0 };
    if (bym_xcb_load() && bym_xcb.send_event) return bym_xcb.send_event(c, propagate, destination, event_mask, event);
    return out;
}

static inline xcb_query_tree_cookie_t xcb_query_tree(xcb_connection_t *c, xcb_window_t window) {
    xcb_query_tree_cookie_t out = { 0 };
    if (bym_xcb_load() && bym_xcb.query_tree) return bym_xcb.query_tree(c, window);
    return out;
}

static inline xcb_query_tree_reply_t *xcb_query_tree_reply(xcb_connection_t *c, xcb_query_tree_cookie_t cookie, xcb_generic_error_t **e) {
    return (bym_xcb_load() && bym_xcb.query_tree_reply) ? bym_xcb.query_tree_reply(c, cookie, e) : NULL;
}

static inline xcb_window_t *xcb_query_tree_children(const xcb_query_tree_reply_t *R) {
    return (bym_xcb_load() && bym_xcb.query_tree_children) ? bym_xcb.query_tree_children(R) : NULL;
}

static inline int xcb_query_tree_children_length(const xcb_query_tree_reply_t *R) {
    return (bym_xcb_load() && bym_xcb.query_tree_children_length) ? bym_xcb.query_tree_children_length(R) : 0;
}

static inline xcb_get_window_attributes_cookie_t xcb_get_window_attributes(xcb_connection_t *c, xcb_window_t window) {
    xcb_get_window_attributes_cookie_t out = { 0 };
    if (bym_xcb_load() && bym_xcb.get_window_attributes) return bym_xcb.get_window_attributes(c, window);
    return out;
}

static inline xcb_get_window_attributes_reply_t *xcb_get_window_attributes_reply(xcb_connection_t *c, xcb_get_window_attributes_cookie_t cookie, xcb_generic_error_t **e) {
    return (bym_xcb_load() && bym_xcb.get_window_attributes_reply) ? bym_xcb.get_window_attributes_reply(c, cookie, e) : NULL;
}

static inline xcb_generic_event_t *xcb_wait_for_event(xcb_connection_t *c) {
    return (bym_xcb_load() && bym_xcb.wait_for_event) ? bym_xcb.wait_for_event(c) : NULL;
}

static inline xcb_generic_event_t *xcb_poll_for_event(xcb_connection_t *c) {
    return (bym_xcb_load() && bym_xcb.poll_for_event) ? bym_xcb.poll_for_event(c) : NULL;
}
#endif

#endif
