#include "now_playing.h"
#include <dbus/dbus.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define NOW_BUS "org.mpris.MediaPlayer2.vein-of-sound"
#define NOW_PATH "/org/mpris/MediaPlayer2"
#define ROOT_IFACE "org.mpris.MediaPlayer2"
#define PLAYER_IFACE "org.mpris.MediaPlayer2.Player"
#define PROPS_IFACE "org.freedesktop.DBus.Properties"
#define INTRO_IFACE "org.freedesktop.DBus.Introspectable"
#define ORDERS_KEPT 16

typedef struct {
    pthread_mutex_t lock;
    BymNowOrder orders[ORDERS_KEPT];
    uint32_t count;
    uint32_t allows;
    int32_t wake_fd;
    uint32_t state;
    uint64_t pos_ms;
    uint64_t dur_ms;
    uint64_t anchor_ns;
    char *title;
    char *artist;
    char *album;
    char *track_id;
    char *art_path;
    char *art_url;
} Desk;

static Desk desk = { .lock = PTHREAD_MUTEX_INITIALIZER, .wake_fd = -1 };
static pthread_mutex_t bus_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t threads_once = PTHREAD_ONCE_INIT;
static DBusConnection *conn;
static pthread_t worker;
static int stop_pipe[2] = { -1, -1 };
static int bus_fd = -1;
static int active;
static char art_dir[128];
static uint64_t art_serial;

static const char introspection_xml[] =
    "<node>"
    "<interface name=\"org.mpris.MediaPlayer2\">"
    "<method name=\"Raise\"/><method name=\"Quit\"/>"
    "<property name=\"CanQuit\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanRaise\" type=\"b\" access=\"read\"/>"
    "<property name=\"HasTrackList\" type=\"b\" access=\"read\"/>"
    "<property name=\"Identity\" type=\"s\" access=\"read\"/>"
    "<property name=\"DesktopEntry\" type=\"s\" access=\"read\"/>"
    "<property name=\"SupportedUriSchemes\" type=\"as\" access=\"read\"/>"
    "<property name=\"SupportedMimeTypes\" type=\"as\" access=\"read\"/>"
    "</interface>"
    "<interface name=\"org.mpris.MediaPlayer2.Player\">"
    "<method name=\"Next\"/><method name=\"Previous\"/><method name=\"Pause\"/>"
    "<method name=\"PlayPause\"/><method name=\"Stop\"/><method name=\"Play\"/>"
    "<method name=\"Seek\"><arg name=\"Offset\" type=\"x\" direction=\"in\"/></method>"
    "<method name=\"SetPosition\"><arg name=\"TrackId\" type=\"o\" direction=\"in\"/>"
    "<arg name=\"Position\" type=\"x\" direction=\"in\"/></method>"
    "<property name=\"PlaybackStatus\" type=\"s\" access=\"read\"/>"
    "<property name=\"LoopStatus\" type=\"s\" access=\"readwrite\"/>"
    "<property name=\"Rate\" type=\"d\" access=\"readwrite\"/>"
    "<property name=\"Shuffle\" type=\"b\" access=\"readwrite\"/>"
    "<property name=\"Metadata\" type=\"a{sv}\" access=\"read\"/>"
    "<property name=\"Volume\" type=\"d\" access=\"readwrite\"/>"
    "<property name=\"Position\" type=\"x\" access=\"read\"/>"
    "<property name=\"MinimumRate\" type=\"d\" access=\"read\"/>"
    "<property name=\"MaximumRate\" type=\"d\" access=\"read\"/>"
    "<property name=\"CanGoNext\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanGoPrevious\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanPlay\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanPause\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanSeek\" type=\"b\" access=\"read\"/>"
    "<property name=\"CanControl\" type=\"b\" access=\"read\"/>"
    "</interface>"
    "<interface name=\"org.freedesktop.DBus.Properties\">"
    "<method name=\"Get\"><arg type=\"s\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"v\" direction=\"out\"/></method>"
    "<method name=\"GetAll\"><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"a{sv}\" direction=\"out\"/></method>"
    "<method name=\"Set\"><arg type=\"s\" direction=\"in\"/><arg type=\"s\" direction=\"in\"/>"
    "<arg type=\"v\" direction=\"in\"/></method>"
    "<signal name=\"PropertiesChanged\"><arg type=\"s\"/><arg type=\"a{sv}\"/>"
    "<arg type=\"as\"/></signal>"
    "</interface>"
    "<interface name=\"org.freedesktop.DBus.Introspectable\">"
    "<method name=\"Introspect\"><arg type=\"s\" direction=\"out\"/></method>"
    "</interface>"
    "</node>";

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static int has_text(const char *s) { return s != NULL && s[0] != '\0'; }

static char *dup_bytes(const uint8_t *p, size_t n) {
    char *s = malloc(n + 1);
    if (!s) return NULL;
    if (n > 0 && p) memcpy(s, p, n);
    s[n] = 0;
    return s;
}

static void replace_text(char **dst, const uint8_t *p, size_t n) {
    char *copy = dup_bytes(p, n);
    if (!copy) return;
    free(*dst);
    *dst = copy;
}

static uint64_t fnv_text(uint64_t h, const char *s) {
    if (!s) return h;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ULL;
    }
    return h;
}

static char *make_track_id(uint32_t state, const char *title, const char *artist, const char *album) {
    if (state == BYM_NOW_STOPPED) return strdup("/org/mpris/MediaPlayer2/TrackList/NoTrack");
    uint64_t h = 1469598103934665603ULL;
    h = fnv_text(h, title);
    h = fnv_text(h, artist);
    h = fnv_text(h, album);
    char buf[80];
    snprintf(buf, sizeof buf, "/org/mpris/MediaPlayer2/Track/t%016llx", (unsigned long long)h);
    return strdup(buf);
}

static void append_variant_string(DBusMessageIter *it, const char *s) {
    if (!s) s = "";
    DBusMessageIter var;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "s", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_STRING, &s);
    dbus_message_iter_close_container(it, &var);
}

static void append_variant_bool(DBusMessageIter *it, int value) {
    dbus_bool_t v = value != 0;
    DBusMessageIter var;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "b", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_BOOLEAN, &v);
    dbus_message_iter_close_container(it, &var);
}

static void append_variant_int64(DBusMessageIter *it, dbus_int64_t value) {
    DBusMessageIter var;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "x", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_INT64, &value);
    dbus_message_iter_close_container(it, &var);
}

static void append_variant_double(DBusMessageIter *it, double value) {
    DBusMessageIter var;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "d", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_DOUBLE, &value);
    dbus_message_iter_close_container(it, &var);
}

static void append_variant_objpath(DBusMessageIter *it, const char *path) {
    if (!path) path = "/org/mpris/MediaPlayer2/TrackList/NoTrack";
    DBusMessageIter var;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "o", &var);
    dbus_message_iter_append_basic(&var, DBUS_TYPE_OBJECT_PATH, &path);
    dbus_message_iter_close_container(it, &var);
}

static void append_variant_string_array(DBusMessageIter *it, const char *item) {
    DBusMessageIter var, arr;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "as", &var);
    dbus_message_iter_open_container(&var, DBUS_TYPE_ARRAY, "s", &arr);
    if (has_text(item)) dbus_message_iter_append_basic(&arr, DBUS_TYPE_STRING, &item);
    dbus_message_iter_close_container(&var, &arr);
    dbus_message_iter_close_container(it, &var);
}

static void append_variant_empty_array(DBusMessageIter *it) {
    DBusMessageIter var, arr;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "as", &var);
    dbus_message_iter_open_container(&var, DBUS_TYPE_ARRAY, "s", &arr);
    dbus_message_iter_close_container(&var, &arr);
    dbus_message_iter_close_container(it, &var);
}

static void put_string(DBusMessageIter *dict, const char *key, const char *value) {
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    append_variant_string(&entry, value);
    dbus_message_iter_close_container(dict, &entry);
}

static void put_objpath(DBusMessageIter *dict, const char *key, const char *value) {
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    append_variant_objpath(&entry, value);
    dbus_message_iter_close_container(dict, &entry);
}

static void put_int64(DBusMessageIter *dict, const char *key, dbus_int64_t value) {
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    append_variant_int64(&entry, value);
    dbus_message_iter_close_container(dict, &entry);
}

static void put_string_array(DBusMessageIter *dict, const char *key, const char *value) {
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    append_variant_string_array(&entry, value);
    dbus_message_iter_close_container(dict, &entry);
}

static void append_metadata_fields(DBusMessageIter *dict) {
    put_objpath(dict, "mpris:trackid", desk.track_id);
    if (desk.dur_ms > 0) put_int64(dict, "mpris:length", (dbus_int64_t)(desk.dur_ms * 1000ULL));
    if (has_text(desk.title)) put_string(dict, "xesam:title", desk.title);
    if (has_text(desk.artist)) put_string_array(dict, "xesam:artist", desk.artist);
    if (has_text(desk.album)) put_string(dict, "xesam:album", desk.album);
    if (has_text(desk.art_url)) put_string(dict, "mpris:artUrl", desk.art_url);
}

static void append_metadata(DBusMessageIter *it) {
    DBusMessageIter var, dict;
    dbus_message_iter_open_container(it, DBUS_TYPE_VARIANT, "a{sv}", &var);
    dbus_message_iter_open_container(&var, DBUS_TYPE_ARRAY, "{sv}", &dict);
    append_metadata_fields(&dict);
    dbus_message_iter_close_container(&var, &dict);
    dbus_message_iter_close_container(it, &var);
}

static uint64_t current_pos_us(void) {
    uint64_t pos = desk.pos_ms;
    if (desk.state == BYM_NOW_PLAYING) {
        uint64_t now = now_ns();
        if (now > desk.anchor_ns) pos += (now - desk.anchor_ns) / 1000000ULL;
        if (desk.dur_ms > 0 && pos > desk.dur_ms) pos = desk.dur_ms;
    }
    return pos * 1000ULL;
}

static const char *status_text(uint32_t state) {
    if (state == BYM_NOW_PLAYING) return "Playing";
    if (state == BYM_NOW_STOPPED) return "Stopped";
    return "Paused";
}

static int append_root_text(DBusMessageIter *it, const char *prop) {
    if (strcmp(prop, "Identity") == 0) { append_variant_string(it, "Vein of Sound"); return 1; }
    if (strcmp(prop, "DesktopEntry") == 0) { append_variant_string(it, "vein-of-sound"); return 1; }
    if (strcmp(prop, "SupportedUriSchemes") == 0) { append_variant_empty_array(it); return 1; }
    if (strcmp(prop, "SupportedMimeTypes") == 0) { append_variant_empty_array(it); return 1; }
    return 0;
}

static int append_root_flags(DBusMessageIter *it, const char *prop) {
    if (strcmp(prop, "CanQuit") == 0) { append_variant_bool(it, 1); return 1; }
    if (strcmp(prop, "CanRaise") == 0) { append_variant_bool(it, 0); return 1; }
    if (strcmp(prop, "HasTrackList") == 0) { append_variant_bool(it, 0); return 1; }
    return 0;
}

static int append_root_value(DBusMessageIter *it, const char *prop) {
    if (append_root_text(it, prop)) return 1;
    return append_root_flags(it, prop);
}

static int append_player_playback(DBusMessageIter *it, const char *prop) {
    if (strcmp(prop, "PlaybackStatus") == 0) { append_variant_string(it, status_text(desk.state)); return 1; }
    if (strcmp(prop, "LoopStatus") == 0) { append_variant_string(it, "None"); return 1; }
    if (strcmp(prop, "Rate") == 0) { append_variant_double(it, 1.0); return 1; }
    if (strcmp(prop, "Shuffle") == 0) { append_variant_bool(it, 0); return 1; }
    if (strcmp(prop, "Volume") == 0) { append_variant_double(it, 1.0); return 1; }
    return 0;
}

static int append_player_meta(DBusMessageIter *it, const char *prop) {
    if (strcmp(prop, "Metadata") == 0) { append_metadata(it); return 1; }
    if (strcmp(prop, "Position") == 0) { append_variant_int64(it, (dbus_int64_t)current_pos_us()); return 1; }
    if (strcmp(prop, "MinimumRate") == 0) { append_variant_double(it, 1.0); return 1; }
    if (strcmp(prop, "MaximumRate") == 0) { append_variant_double(it, 1.0); return 1; }
    return 0;
}

static int append_player_can(DBusMessageIter *it, const char *prop) {
    if (strcmp(prop, "CanGoNext") == 0) { append_variant_bool(it, (desk.allows & BYM_CAN_NEXT) != 0); return 1; }
    if (strcmp(prop, "CanGoPrevious") == 0) { append_variant_bool(it, (desk.allows & BYM_CAN_PREV) != 0); return 1; }
    if (strcmp(prop, "CanPlay") == 0) { append_variant_bool(it, (desk.allows & BYM_CAN_PLAY) != 0); return 1; }
    if (strcmp(prop, "CanPause") == 0) { append_variant_bool(it, (desk.allows & BYM_CAN_PLAY) != 0); return 1; }
    return 0;
}

static int append_player_control(DBusMessageIter *it, const char *prop) {
    if (strcmp(prop, "CanSeek") == 0) { append_variant_bool(it, (desk.allows & BYM_CAN_SEEK) != 0); return 1; }
    if (strcmp(prop, "CanControl") == 0) { append_variant_bool(it, 1); return 1; }
    return 0;
}

static int append_player_value(DBusMessageIter *it, const char *prop) {
    if (append_player_playback(it, prop)) return 1;
    if (append_player_meta(it, prop)) return 1;
    if (append_player_can(it, prop)) return 1;
    return append_player_control(it, prop);
}

static const char *const ROOT_NAMES[] = {
    "CanQuit", "CanRaise", "HasTrackList", "Identity", "DesktopEntry",
    "SupportedUriSchemes", "SupportedMimeTypes", NULL
};

static const char *const PLAYER_NAMES[] = {
    "PlaybackStatus", "LoopStatus", "Rate", "Shuffle", "Metadata", "Volume",
    "Position", "MinimumRate", "MaximumRate", "CanGoNext", "CanGoPrevious",
    "CanPlay", "CanPause", "CanSeek", "CanControl", NULL
};

typedef int (*PropFn)(DBusMessageIter *, const char *);

static void append_entry(DBusMessageIter *dict, const char *name, PropFn fn) {
    DBusMessageIter entry;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, NULL, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &name);
    (void)fn(&entry, name);
    dbus_message_iter_close_container(dict, &entry);
}

static void append_named(DBusMessageIter *dict, const char *const *names, PropFn fn) {
    for (size_t i = 0; names[i] != NULL; i++) append_entry(dict, names[i], fn);
}

static void append_all_props(DBusMessageIter *it, const char *iface) {
    DBusMessageIter dict;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "{sv}", &dict);
    if (strcmp(iface, ROOT_IFACE) == 0) append_named(&dict, ROOT_NAMES, append_root_value);
    if (strcmp(iface, PLAYER_IFACE) == 0) append_named(&dict, PLAYER_NAMES, append_player_value);
    dbus_message_iter_close_container(it, &dict);
}

static void send_reply(DBusMessage *msg) {
    if (!msg) return;
    if (conn) dbus_connection_send(conn, msg, NULL);
    dbus_message_unref(msg);
}

static DBusHandlerResult reply_error(DBusMessage *msg, const char *name, const char *text) {
    send_reply(dbus_message_new_error(msg, name, text));
    return DBUS_HANDLER_RESULT_HANDLED;
}

static void emit_changed(void) {
    if (!conn || !dbus_connection_get_is_connected(conn)) return;
    DBusMessage *sig = dbus_message_new_signal(NOW_PATH, PROPS_IFACE, "PropertiesChanged");
    if (!sig) return;
    DBusMessageIter it, dict, inv;
    const char *iface = PLAYER_IFACE;
    dbus_message_iter_init_append(sig, &it);
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &iface);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &dict);
    append_named(&dict, PLAYER_NAMES, append_player_value);
    dbus_message_iter_close_container(&it, &dict);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &inv);
    dbus_message_iter_close_container(&it, &inv);
    dbus_connection_send(conn, sig, NULL);
    dbus_connection_flush(conn);
    dbus_message_unref(sig);
}

static int push_order(uint32_t kind, uint32_t needs, uint64_t pos_ms) {
    pthread_mutex_lock(&desk.lock);
    int ok = desk.wake_fd >= 0;
    if (ok && needs != 0) ok = (desk.allows & needs) != 0;
    if (ok) ok = desk.count < ORDERS_KEPT;
    if (ok) {
        desk.orders[desk.count++] = (BymNowOrder){ .pos_ms = pos_ms, .kind = kind };
        uint8_t one = 1;
        ssize_t rung = write(desk.wake_fd, &one, 1);
        (void)rung;
    }
    pthread_mutex_unlock(&desk.lock);
    return ok;
}

static DBusHandlerResult reply_order(DBusMessage *msg, uint32_t kind, uint32_t needs) {
    if (!push_order(kind, needs, 0)) return reply_error(msg, DBUS_ERROR_FAILED, "command refused");
    send_reply(dbus_message_new_method_return(msg));
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult handle_get(DBusMessage *msg) {
    const char *iface;
    const char *prop;
    if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &prop, DBUS_TYPE_INVALID)) {
        return reply_error(msg, DBUS_ERROR_INVALID_ARGS, "bad arguments");
    }
    DBusMessage *reply = dbus_message_new_method_return(msg);
    if (!reply) return DBUS_HANDLER_RESULT_NEED_MEMORY;
    DBusMessageIter it;
    dbus_message_iter_init_append(reply, &it);
    int ok = 0;
    if (strcmp(iface, ROOT_IFACE) == 0) ok = append_root_value(&it, prop);
    else if (strcmp(iface, PLAYER_IFACE) == 0) ok = append_player_value(&it, prop);
    if (!ok) {
        dbus_message_unref(reply);
        return reply_error(msg, DBUS_ERROR_UNKNOWN_PROPERTY, "unknown property");
    }
    send_reply(reply);
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult handle_get_all(DBusMessage *msg) {
    const char *iface;
    if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_STRING, &iface, DBUS_TYPE_INVALID)) {
        return reply_error(msg, DBUS_ERROR_INVALID_ARGS, "bad arguments");
    }
    DBusMessage *reply = dbus_message_new_method_return(msg);
    if (!reply) return DBUS_HANDLER_RESULT_NEED_MEMORY;
    DBusMessageIter it;
    dbus_message_iter_init_append(reply, &it);
    append_all_props(&it, iface);
    send_reply(reply);
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult handle_set(DBusMessage *msg) {
    return reply_error(msg, DBUS_ERROR_PROPERTY_READ_ONLY, "property is read-only");
}

static DBusHandlerResult handle_introspect(DBusMessage *msg) {
    DBusMessage *reply = dbus_message_new_method_return(msg);
    if (!reply) return DBUS_HANDLER_RESULT_NEED_MEMORY;
    const char *xml = introspection_xml;
    dbus_message_append_args(reply, DBUS_TYPE_STRING, &xml, DBUS_TYPE_INVALID);
    send_reply(reply);
    return DBUS_HANDLER_RESULT_HANDLED;
}

static uint64_t clamp_seek(uint64_t current_us, int64_t offset, uint64_t dur_ms) {
    __int128 target = (__int128)current_us + (__int128)offset;
    if (target < 0) return 0;
    uint64_t pos = (uint64_t)target;
    uint64_t bound = dur_ms * 1000ULL;
    if (dur_ms > 0 && pos > bound) return bound;
    return pos;
}

static DBusHandlerResult handle_seek(DBusMessage *msg) {
    dbus_int64_t offset;
    if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_INT64, &offset, DBUS_TYPE_INVALID)) {
        return reply_error(msg, DBUS_ERROR_INVALID_ARGS, "bad offset");
    }
    uint64_t target = clamp_seek(current_pos_us(), offset, desk.dur_ms);
    if (!push_order(BYM_ORDER_SEEK, BYM_CAN_SEEK, target / 1000ULL)) {
        return reply_error(msg, DBUS_ERROR_FAILED, "command refused");
    }
    send_reply(dbus_message_new_method_return(msg));
    return DBUS_HANDLER_RESULT_HANDLED;
}

static DBusHandlerResult handle_set_position(DBusMessage *msg) {
    const char *track;
    dbus_int64_t pos_us;
    if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_OBJECT_PATH, &track, DBUS_TYPE_INT64, &pos_us, DBUS_TYPE_INVALID)) {
        return reply_error(msg, DBUS_ERROR_INVALID_ARGS, "bad arguments");
    }
    if (!has_text(desk.track_id) || strcmp(track, desk.track_id) != 0) {
        send_reply(dbus_message_new_method_return(msg));
        return DBUS_HANDLER_RESULT_HANDLED;
    }
    uint64_t target = clamp_seek(0, pos_us, desk.dur_ms);
    if (!push_order(BYM_ORDER_SEEK, BYM_CAN_SEEK, target / 1000ULL)) {
        return reply_error(msg, DBUS_ERROR_FAILED, "command refused");
    }
    send_reply(dbus_message_new_method_return(msg));
    return DBUS_HANDLER_RESULT_HANDLED;
}

typedef struct {
    const char *name;
    uint32_t kind;
    uint32_t needs;
} PlayerCall;

static const PlayerCall PLAYER_CALLS[] = {
    { "Play", BYM_ORDER_PLAY, BYM_CAN_PLAY },
    { "Pause", BYM_ORDER_PAUSE, BYM_CAN_PLAY },
    { "PlayPause", BYM_ORDER_TOGGLE, BYM_CAN_PLAY },
    { "Next", BYM_ORDER_NEXT, BYM_CAN_NEXT },
    { "Previous", BYM_ORDER_PREV, BYM_CAN_PREV },
    { NULL, 0, 0 },
};

static DBusHandlerResult dispatch_props(DBusMessage *msg, const char *member) {
    if (strcmp(member, "Get") == 0) return handle_get(msg);
    if (strcmp(member, "GetAll") == 0) return handle_get_all(msg);
    if (strcmp(member, "Set") == 0) return handle_set(msg);
    return reply_error(msg, DBUS_ERROR_UNKNOWN_METHOD, "unknown property method");
}

static DBusHandlerResult dispatch_introspect(DBusMessage *msg, const char *member) {
    if (strcmp(member, "Introspect") == 0) return handle_introspect(msg);
    return reply_error(msg, DBUS_ERROR_UNKNOWN_METHOD, "unknown introspection method");
}

static DBusHandlerResult dispatch_root(DBusMessage *msg, const char *member) {
    if (strcmp(member, "Quit") == 0) return reply_order(msg, BYM_ORDER_QUIT, 0);
    if (strcmp(member, "Raise") == 0) return reply_error(msg, DBUS_ERROR_NOT_SUPPORTED, "cannot raise");
    return reply_error(msg, DBUS_ERROR_UNKNOWN_METHOD, "unknown root method");
}

static DBusHandlerResult dispatch_player(DBusMessage *msg, const char *member) {
    for (size_t i = 0; PLAYER_CALLS[i].name; i++) {
        if (strcmp(member, PLAYER_CALLS[i].name) == 0) return reply_order(msg, PLAYER_CALLS[i].kind, PLAYER_CALLS[i].needs);
    }
    if (strcmp(member, "Seek") == 0) return handle_seek(msg);
    if (strcmp(member, "SetPosition") == 0) return handle_set_position(msg);
    if (strcmp(member, "Stop") == 0) return reply_order(msg, BYM_ORDER_PAUSE, BYM_CAN_PLAY);
    return reply_error(msg, DBUS_ERROR_UNKNOWN_METHOD, "unknown player method");
}

typedef DBusHandlerResult (*MethodFn)(DBusMessage *, const char *);

typedef struct {
    const char *name;
    MethodFn fn;
} IfaceCall;

static const IfaceCall IFACES[] = {
    { PROPS_IFACE, dispatch_props },
    { INTRO_IFACE, dispatch_introspect },
    { PLAYER_IFACE, dispatch_player },
    { ROOT_IFACE, dispatch_root },
    { NULL, NULL },
};

static int iface_matches(const char *iface, const char *wanted, const char *member) {
    return iface && member && strcmp(iface, wanted) == 0;
}

static DBusHandlerResult dispatch_message(DBusConnection *c, DBusMessage *msg, void *data) {
    (void)c;
    (void)data;
    if (dbus_message_get_type(msg) != DBUS_MESSAGE_TYPE_METHOD_CALL) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    const char *iface = dbus_message_get_interface(msg);
    const char *member = dbus_message_get_member(msg);
    for (size_t i = 0; IFACES[i].name; i++) {
        if (iface_matches(iface, IFACES[i].name, member)) return IFACES[i].fn(msg, member);
    }
    return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
}

static const DBusObjectPathVTable NOW_VTABLE = {
    .unregister_function = NULL,
    .message_function = dispatch_message,
};

static uint32_t crc_step(uint32_t crc, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++) {
            uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1) ^ (0xedb88320u & mask);
        }
    }
    return crc;
}

static uint32_t adler32_of(const uint8_t *p, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; i++) {
        a = (a + p[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

static int write_be32(FILE *f, uint32_t v) {
    uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    return fwrite(b, 1, 4, f) == 4;
}

static int write_chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len) {
    if (!write_be32(f, len)) return 0;
    if (fwrite(type, 1, 4, f) != 4) return 0;
    uint32_t crc = crc_step(0xffffffffu, (const uint8_t *)type, 4);
    if (len > 0) {
        if (fwrite(data, 1, len, f) != len) return 0;
        crc = crc_step(crc, data, len);
    }
    return write_be32(f, crc ^ 0xffffffffu);
}

static int write_png_header(FILE *f, uint32_t side) {
    uint8_t b[13] = { 0 };
    b[0] = (uint8_t)(side >> 24);
    b[1] = (uint8_t)(side >> 16);
    b[2] = (uint8_t)(side >> 8);
    b[3] = (uint8_t)side;
    b[4] = b[0];
    b[5] = b[1];
    b[6] = b[2];
    b[7] = b[3];
    b[8] = 8;
    b[9] = 6;
    return write_chunk(f, "IHDR", b, 13);
}

static uint8_t *png_scanlines(const uint8_t *rgba, uint32_t side) {
    size_t row = 1 + (size_t)side * 4;
    size_t total = row * (size_t)side;
    uint8_t *raw = malloc(total);
    if (!raw) return NULL;
    for (uint32_t y = 0; y < side; y++) {
        raw[(size_t)y * row] = 0;
        memcpy(raw + (size_t)y * row + 1, rgba + (size_t)y * side * 4, row - 1);
    }
    return raw;
}

static uint8_t *zlib_pack(const uint8_t *raw, size_t raw_len, uint32_t *out_len) {
    size_t blocks = (raw_len + 65534) / 65535;
    uint8_t *out = malloc(2 + raw_len + blocks * 5 + 4);
    if (!out) return NULL;
    out[0] = 0x78;
    out[1] = 0x01;
    size_t at = 2, off = 0;
    while (off < raw_len) {
        size_t left = raw_len - off;
        uint32_t len = left > 65535 ? 65535 : (uint32_t)left;
        out[at++] = off + len == raw_len;
        out[at++] = (uint8_t)len;
        out[at++] = (uint8_t)(len >> 8);
        out[at++] = (uint8_t)(~len);
        out[at++] = (uint8_t)(~len >> 8);
        memcpy(out + at, raw + off, len);
        at += len;
        off += len;
    }
    uint32_t ad = adler32_of(raw, raw_len);
    out[at++] = (uint8_t)(ad >> 24);
    out[at++] = (uint8_t)(ad >> 16);
    out[at++] = (uint8_t)(ad >> 8);
    out[at++] = (uint8_t)ad;
    *out_len = (uint32_t)at;
    return out;
}

static int write_png_body(FILE *f, uint32_t side, const uint8_t *z, uint32_t zlen) {
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    if (fwrite(sig, 1, 8, f) != 8) return 0;
    if (!write_png_header(f, side)) return 0;
    if (!write_chunk(f, "IDAT", z, zlen)) return 0;
    return write_chunk(f, "IEND", NULL, 0);
}

static int write_png_file(const char *path, const uint8_t *rgba, uint32_t side) {
    uint8_t *raw = png_scanlines(rgba, side);
    if (!raw) return 0;
    size_t raw_len = (size_t)side * (1 + (size_t)side * 4);
    uint32_t zlen = 0;
    uint8_t *z = zlib_pack(raw, raw_len, &zlen);
    free(raw);
    if (!z) return 0;
    FILE *f = fopen(path, "wb");
    if (!f) {
        free(z);
        return 0;
    }
    int ok = write_png_body(f, side, z, zlen);
    if (fclose(f) != 0) ok = 0;
    free(z);
    return ok;
}

static void clear_art(void) {
    if (desk.art_path) {
        unlink(desk.art_path);
        free(desk.art_path);
        desk.art_path = NULL;
    }
    free(desk.art_url);
    desk.art_url = NULL;
}

static void set_art(const char *path, const char *url) {
    clear_art();
    desk.art_path = strdup(path);
    desk.art_url = strdup(url);
}

static int next_art_path(char *path, size_t path_len, char *url, size_t url_len) {
    if (!art_dir[0]) return 0;
    art_serial += 1;
    snprintf(path, path_len, "%s/art-%llu.png", art_dir, (unsigned long long)art_serial);
    snprintf(url, url_len, "file://%s", path);
    return 1;
}

static int art_shape_ok(const uint8_t *rgba, size_t len, uint32_t side) {
    return rgba && side > 0 && side <= 2048 && len == (size_t)side * side * 4;
}

static void make_art_dir(void) {
    snprintf(art_dir, sizeof art_dir, "/tmp/vein-of-sound-mpris-XXXXXX");
    if (!mkdtemp(art_dir)) art_dir[0] = 0;
}

static void free_text(char **p) {
    free(*p);
    *p = NULL;
}

static void free_display(void) {
    clear_art();
    free_text(&desk.title);
    free_text(&desk.artist);
    free_text(&desk.album);
    free_text(&desk.track_id);
}

static void reset_desk(int32_t wake_fd) {
    free_display();
    desk.title = strdup("");
    desk.artist = strdup("");
    desk.album = strdup("");
    desk.track_id = make_track_id(BYM_NOW_STOPPED, "", "", "");
    desk.state = BYM_NOW_STOPPED;
    desk.pos_ms = 0;
    desk.dur_ms = 0;
    desk.anchor_ns = 0;
    pthread_mutex_lock(&desk.lock);
    desk.count = 0;
    desk.allows = 0;
    desk.wake_fd = wake_fd;
    pthread_mutex_unlock(&desk.lock);
}

static int make_pipe(void) {
    if (pipe(stop_pipe) != 0) return 0;
    fcntl(stop_pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(stop_pipe[1], F_SETFL, O_NONBLOCK);
    return 1;
}

static void close_pipe(void) {
    if (stop_pipe[0] >= 0) close(stop_pipe[0]);
    if (stop_pipe[1] >= 0) close(stop_pipe[1]);
    stop_pipe[0] = -1;
    stop_pipe[1] = -1;
}

static void init_dbus_threads(void) { dbus_threads_init_default(); }

static int owner_reply(uint32_t reply) {
    return reply == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER || reply == DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER;
}

static int claim_name(DBusConnection *c) {
    DBusMessage *m = dbus_message_new_method_call(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "RequestName");
    if (!m) return 0;
    const char *name = NOW_BUS;
    dbus_uint32_t flags = DBUS_NAME_FLAG_DO_NOT_QUEUE;
    if (!dbus_message_append_args(m, DBUS_TYPE_STRING, &name, DBUS_TYPE_UINT32, &flags, DBUS_TYPE_INVALID)) {
        dbus_message_unref(m);
        return 0;
    }
    DBusError err = DBUS_ERROR_INIT;
    DBusMessage *r = dbus_connection_send_with_reply_and_block(c, m, 2000, &err);
    dbus_message_unref(m);
    if (!r) {
        dbus_error_free(&err);
        return 0;
    }
    dbus_uint32_t reply = 0;
    int ok = dbus_message_get_args(r, NULL, DBUS_TYPE_UINT32, &reply, DBUS_TYPE_INVALID);
    dbus_message_unref(r);
    return ok && owner_reply(reply);
}

static void release_name(DBusConnection *c) {
    DBusMessage *m = dbus_message_new_method_call(DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS, "ReleaseName");
    if (!m) return;
    const char *name = NOW_BUS;
    if (!dbus_message_append_args(m, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID)) {
        dbus_message_unref(m);
        return;
    }
    DBusMessage *r = dbus_connection_send_with_reply_and_block(c, m, 1000, NULL);
    dbus_message_unref(m);
    if (r) dbus_message_unref(r);
}

static DBusConnection *prepare_bus(void) {
    DBusError err = DBUS_ERROR_INIT;
    DBusConnection *c = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
    if (!c) {
        dbus_error_free(&err);
        return NULL;
    }
    dbus_connection_set_exit_on_disconnect(c, FALSE);
    dbus_connection_set_route_peer_messages(c, TRUE);
    if (!dbus_connection_get_unix_fd(c, &bus_fd)) {
        dbus_connection_close(c);
        dbus_connection_unref(c);
        return NULL;
    }
    if (!dbus_connection_register_object_path(c, NOW_PATH, &NOW_VTABLE, NULL)) {
        dbus_connection_close(c);
        dbus_connection_unref(c);
        return NULL;
    }
    if (!claim_name(c)) {
        dbus_connection_unregister_object_path(c, NOW_PATH);
        dbus_connection_close(c);
        dbus_connection_unref(c);
        return NULL;
    }
    return c;
}

static void close_bus(void) {
    if (!conn) return;
    if (dbus_connection_get_is_connected(conn)) {
        dbus_connection_unregister_object_path(conn, NOW_PATH);
        release_name(conn);
    }
    dbus_connection_close(conn);
    dbus_connection_unref(conn);
    conn = NULL;
    bus_fd = -1;
}

static int wait_bus_event(int dbus_fd, int stop_fd) {
    struct pollfd fds[2] = {
        { .fd = dbus_fd, .events = POLLIN },
        { .fd = stop_fd, .events = POLLIN },
    };
    for (;;) {
        int rc = poll(fds, 2, -1);
        if (rc < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (fds[1].revents & POLLIN) return 0;
        if (fds[0].revents) return 1;
    }
}

static int drain_bus(void) {
    if (!dbus_connection_read_write(conn, 0)) return 0;
    while (dbus_connection_dispatch(conn) == DBUS_DISPATCH_DATA_REMAINS) {}
    dbus_connection_flush(conn);
    return dbus_connection_get_is_connected(conn);
}

static void *bus_worker(void *arg) {
    (void)arg;
    for (;;) {
        int event = wait_bus_event(bus_fd, stop_pipe[0]);
        if (event < 0) break;
        if (event == 0) break;
        pthread_mutex_lock(&bus_lock);
        int ok = drain_bus();
        pthread_mutex_unlock(&bus_lock);
        if (!ok) break;
    }
    return NULL;
}

static void abandon_open(void) {
    close_bus();
    free_display();
    close_pipe();
    if (art_dir[0]) rmdir(art_dir);
    art_dir[0] = 0;
}

int32_t bym_now_open(int32_t wake_fd) {
    if (active) bym_now_close();
    if (!make_pipe()) return 0;
    pthread_once(&threads_once, init_dbus_threads);
    conn = prepare_bus();
    if (!conn) {
        close_pipe();
        return 0;
    }
    make_art_dir();
    reset_desk(wake_fd);
    if (pthread_create(&worker, NULL, bus_worker, NULL) != 0) {
        abandon_open();
        return 0;
    }
    active = 1;
    return 1;
}

void bym_now_close(void) {
    if (!active) return;
    active = 0;
    if (stop_pipe[1] >= 0) {
        uint8_t one = 1;
        ssize_t rung = write(stop_pipe[1], &one, 1);
        (void)rung;
    }
    pthread_join(worker, NULL);
    pthread_mutex_lock(&bus_lock);
    close_bus();
    free_display();
    pthread_mutex_unlock(&bus_lock);
    close_pipe();
    pthread_mutex_lock(&desk.lock);
    desk.wake_fd = -1;
    desk.count = 0;
    desk.allows = 0;
    pthread_mutex_unlock(&desk.lock);
    if (art_dir[0]) rmdir(art_dir);
    art_dir[0] = 0;
}

void bym_now_show(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                  const uint8_t *album, size_t album_len, const BymNowFacts *facts) {
    if (!active || !facts) return;
    pthread_mutex_lock(&bus_lock);
    replace_text(&desk.title, title, title_len);
    replace_text(&desk.artist, artist, artist_len);
    replace_text(&desk.album, album, album_len);
    free(desk.track_id);
    desk.track_id = make_track_id(facts->state, desk.title, desk.artist, desk.album);
    desk.state = facts->state;
    desk.pos_ms = facts->pos_ms;
    desk.dur_ms = facts->dur_ms;
    desk.anchor_ns = now_ns();
    if (facts->state == BYM_NOW_STOPPED) clear_art();
    pthread_mutex_lock(&desk.lock);
    desk.allows = facts->allows;
    pthread_mutex_unlock(&desk.lock);
    emit_changed();
    pthread_mutex_unlock(&bus_lock);
}

void bym_now_art(const uint8_t *rgba, size_t len, uint32_t side) {
    if (!active) return;
    pthread_mutex_lock(&bus_lock);
    char path[256];
    char url[300];
    if (art_shape_ok(rgba, len, side) && next_art_path(path, sizeof path, url, sizeof url)) {
        if (write_png_file(path, rgba, side)) set_art(path, url);
        else clear_art();
    } else {
        clear_art();
    }
    emit_changed();
    pthread_mutex_unlock(&bus_lock);
}

int32_t bym_now_take(BymNowOrder *out) {
    if (!out) return 0;
    pthread_mutex_lock(&desk.lock);
    int any = desk.count > 0;
    if (any) {
        *out = desk.orders[0];
        desk.count -= 1;
        memmove(desk.orders, desk.orders + 1, desk.count * sizeof(BymNowOrder));
    }
    pthread_mutex_unlock(&desk.lock);
    return any;
}
