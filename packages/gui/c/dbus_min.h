#ifndef VEIN_DBUS_MIN_H
#define VEIN_DBUS_MIN_H

#include <dlfcn.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

typedef uint32_t dbus_bool_t;
typedef uint32_t dbus_uint32_t;
typedef int32_t dbus_int32_t;
typedef uint16_t dbus_uint16_t;
typedef int16_t dbus_int16_t;
typedef int64_t dbus_int64_t;
typedef uint64_t dbus_uint64_t;

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;

typedef struct DBusMessageIter {
    void *dummy1;
    void *dummy2;
    dbus_uint32_t dummy3;
    int dummy4;
    int dummy5;
    int dummy6;
    int dummy7;
    int dummy8;
    int dummy9;
    int dummy10;
    int dummy11;
    int pad1;
    void *pad2;
    void *pad3;
} DBusMessageIter;

typedef struct DBusError {
    const char *name;
    const char *message;
    unsigned int dummy1 : 1;
    unsigned int dummy2 : 1;
    unsigned int dummy3 : 1;
    unsigned int dummy4 : 1;
    unsigned int dummy5 : 1;
    void *padding1;
} DBusError;

#define DBUS_ERROR_INIT { NULL, NULL, 1, 0, 0, 0, 0, NULL }

typedef enum {
    DBUS_BUS_SESSION,
    DBUS_BUS_SYSTEM,
    DBUS_BUS_STARTER
} DBusBusType;

typedef enum {
    DBUS_DISPATCH_DATA_REMAINS,
    DBUS_DISPATCH_COMPLETE,
    DBUS_DISPATCH_NEED_MEMORY
} DBusDispatchStatus;

typedef enum {
    DBUS_HANDLER_RESULT_HANDLED,
    DBUS_HANDLER_RESULT_NOT_YET_HANDLED,
    DBUS_HANDLER_RESULT_NEED_MEMORY
} DBusHandlerResult;

typedef void (*DBusObjectPathUnregisterFunction)(DBusConnection *connection, void *user_data);
typedef DBusHandlerResult (*DBusObjectPathMessageFunction)(DBusConnection *connection, DBusMessage *message, void *user_data);

typedef struct DBusObjectPathVTable {
    DBusObjectPathUnregisterFunction unregister_function;
    DBusObjectPathMessageFunction message_function;
    void (*pad1)(void *);
    void (*pad2)(void *);
    void (*pad3)(void *);
    void (*pad4)(void *);
} DBusObjectPathVTable;

#define DBUS_TYPE_INVALID ((int)'\0')
#define DBUS_TYPE_BOOLEAN ((int)'b')
#define DBUS_TYPE_INT64 ((int)'x')
#define DBUS_TYPE_UINT32 ((int)'u')
#define DBUS_TYPE_DOUBLE ((int)'d')
#define DBUS_TYPE_STRING ((int)'s')
#define DBUS_TYPE_OBJECT_PATH ((int)'o')
#define DBUS_TYPE_ARRAY ((int)'a')
#define DBUS_TYPE_VARIANT ((int)'v')
#define DBUS_TYPE_DICT_ENTRY ((int)'e')

#define DBUS_MESSAGE_TYPE_METHOD_CALL 1

#define DBUS_SERVICE_DBUS "org.freedesktop.DBus"
#define DBUS_PATH_DBUS "/org/freedesktop/DBus"
#define DBUS_INTERFACE_DBUS "org.freedesktop.DBus"

#define DBUS_NAME_FLAG_DO_NOT_QUEUE 0x4
#define DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER 1
#define DBUS_REQUEST_NAME_REPLY_ALREADY_OWNER 4

#define DBUS_ERROR_FAILED "org.freedesktop.DBus.Error.Failed"
#define DBUS_ERROR_INVALID_ARGS "org.freedesktop.DBus.Error.InvalidArgs"
#define DBUS_ERROR_UNKNOWN_PROPERTY "org.freedesktop.DBus.Error.UnknownProperty"
#define DBUS_ERROR_UNKNOWN_METHOD "org.freedesktop.DBus.Error.UnknownMethod"
#define DBUS_ERROR_PROPERTY_READ_ONLY "org.freedesktop.DBus.Error.PropertyReadOnly"
#define DBUS_ERROR_NOT_SUPPORTED "org.freedesktop.DBus.Error.NotSupported"

typedef struct {
    void (*error_free)(DBusError *);
    dbus_bool_t (*threads_init_default)(void);
    DBusConnection *(*bus_get_private)(DBusBusType, DBusError *);
    void (*connection_set_exit_on_disconnect)(DBusConnection *, dbus_bool_t);
    void (*connection_set_route_peer_messages)(DBusConnection *, dbus_bool_t);
    dbus_bool_t (*connection_get_unix_fd)(DBusConnection *, int *);
    dbus_bool_t (*connection_register_object_path)(DBusConnection *, const char *, const DBusObjectPathVTable *, void *);
    dbus_bool_t (*connection_unregister_object_path)(DBusConnection *, const char *);
    void (*connection_close)(DBusConnection *);
    void (*connection_unref)(DBusConnection *);
    dbus_bool_t (*connection_get_is_connected)(DBusConnection *);
    dbus_bool_t (*connection_send)(DBusConnection *, DBusMessage *, dbus_uint32_t *);
    void (*connection_flush)(DBusConnection *);
    dbus_bool_t (*connection_read_write)(DBusConnection *, int);
    DBusDispatchStatus (*connection_dispatch)(DBusConnection *);
    DBusMessage *(*connection_send_with_reply_and_block)(DBusConnection *, DBusMessage *, int, DBusError *);
    DBusMessage *(*message_new_method_call)(const char *, const char *, const char *, const char *);
    DBusMessage *(*message_new_method_return)(DBusMessage *);
    DBusMessage *(*message_new_error)(DBusMessage *, const char *, const char *);
    DBusMessage *(*message_new_signal)(const char *, const char *, const char *);
    void (*message_unref)(DBusMessage *);
    int (*message_get_type)(DBusMessage *);
    const char *(*message_get_interface)(DBusMessage *);
    const char *(*message_get_member)(DBusMessage *);
    dbus_bool_t (*message_get_args_valist)(DBusMessage *, DBusError *, int, va_list);
    dbus_bool_t (*message_append_args_valist)(DBusMessage *, int, va_list);
    dbus_bool_t (*message_iter_init)(DBusMessage *, DBusMessageIter *);
    void (*message_iter_init_append)(DBusMessage *, DBusMessageIter *);
    dbus_bool_t (*message_iter_open_container)(DBusMessageIter *, int, const char *, DBusMessageIter *);
    dbus_bool_t (*message_iter_close_container)(DBusMessageIter *, DBusMessageIter *);
    dbus_bool_t (*message_iter_append_basic)(DBusMessageIter *, int, const void *);
    int (*message_iter_get_arg_type)(DBusMessageIter *);
    void (*message_iter_recurse)(DBusMessageIter *, DBusMessageIter *);
    void (*message_iter_get_basic)(DBusMessageIter *, void *);
    dbus_bool_t (*message_iter_next)(DBusMessageIter *);
} BymDbusApi;

static BymDbusApi bym_dbus;
static int bym_dbus_ready;

static int bym_dbus_load(void) {
    if (bym_dbus_ready) return bym_dbus.error_free != NULL;
    bym_dbus_ready = 1;
    void *lib = dlopen("libdbus-1.so.3", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return 0;
#define BYM_DBUS_LOAD(field, name) do { *(void **)(&bym_dbus.field) = dlsym(lib, name); } while (0)
    BYM_DBUS_LOAD(error_free, "dbus_error_free"); BYM_DBUS_LOAD(threads_init_default, "dbus_threads_init_default");
    BYM_DBUS_LOAD(bus_get_private, "dbus_bus_get_private"); BYM_DBUS_LOAD(connection_set_exit_on_disconnect, "dbus_connection_set_exit_on_disconnect");
    BYM_DBUS_LOAD(connection_set_route_peer_messages, "dbus_connection_set_route_peer_messages"); BYM_DBUS_LOAD(connection_get_unix_fd, "dbus_connection_get_unix_fd");
    BYM_DBUS_LOAD(connection_register_object_path, "dbus_connection_register_object_path"); BYM_DBUS_LOAD(connection_unregister_object_path, "dbus_connection_unregister_object_path");
    BYM_DBUS_LOAD(connection_close, "dbus_connection_close"); BYM_DBUS_LOAD(connection_unref, "dbus_connection_unref");
    BYM_DBUS_LOAD(connection_get_is_connected, "dbus_connection_get_is_connected"); BYM_DBUS_LOAD(connection_send, "dbus_connection_send");
    BYM_DBUS_LOAD(connection_flush, "dbus_connection_flush"); BYM_DBUS_LOAD(connection_read_write, "dbus_connection_read_write");
    BYM_DBUS_LOAD(connection_dispatch, "dbus_connection_dispatch"); BYM_DBUS_LOAD(connection_send_with_reply_and_block, "dbus_connection_send_with_reply_and_block");
    BYM_DBUS_LOAD(message_new_method_call, "dbus_message_new_method_call"); BYM_DBUS_LOAD(message_new_method_return, "dbus_message_new_method_return");
    BYM_DBUS_LOAD(message_new_error, "dbus_message_new_error"); BYM_DBUS_LOAD(message_new_signal, "dbus_message_new_signal");
    BYM_DBUS_LOAD(message_unref, "dbus_message_unref"); BYM_DBUS_LOAD(message_get_type, "dbus_message_get_type");
    BYM_DBUS_LOAD(message_get_interface, "dbus_message_get_interface"); BYM_DBUS_LOAD(message_get_member, "dbus_message_get_member");
    BYM_DBUS_LOAD(message_get_args_valist, "dbus_message_get_args_valist"); BYM_DBUS_LOAD(message_append_args_valist, "dbus_message_append_args_valist");
    BYM_DBUS_LOAD(message_iter_init, "dbus_message_iter_init"); BYM_DBUS_LOAD(message_iter_init_append, "dbus_message_iter_init_append");
    BYM_DBUS_LOAD(message_iter_open_container, "dbus_message_iter_open_container"); BYM_DBUS_LOAD(message_iter_close_container, "dbus_message_iter_close_container");
    BYM_DBUS_LOAD(message_iter_append_basic, "dbus_message_iter_append_basic"); BYM_DBUS_LOAD(message_iter_get_arg_type, "dbus_message_iter_get_arg_type");
    BYM_DBUS_LOAD(message_iter_recurse, "dbus_message_iter_recurse"); BYM_DBUS_LOAD(message_iter_get_basic, "dbus_message_iter_get_basic");
    BYM_DBUS_LOAD(message_iter_next, "dbus_message_iter_next");
#undef BYM_DBUS_LOAD
    return bym_dbus.error_free != NULL;
}

static inline void dbus_error_free(DBusError *e) { if (bym_dbus_load()) bym_dbus.error_free(e); }
static inline dbus_bool_t dbus_threads_init_default(void) { return bym_dbus_load() ? bym_dbus.threads_init_default() : 0; }
static inline DBusConnection *dbus_bus_get_private(DBusBusType t, DBusError *e) { return bym_dbus_load() ? bym_dbus.bus_get_private(t, e) : NULL; }
static inline void dbus_connection_set_exit_on_disconnect(DBusConnection *c, dbus_bool_t v) { if (bym_dbus_load()) bym_dbus.connection_set_exit_on_disconnect(c, v); }
static inline void dbus_connection_set_route_peer_messages(DBusConnection *c, dbus_bool_t v) { if (bym_dbus_load()) bym_dbus.connection_set_route_peer_messages(c, v); }
static inline dbus_bool_t dbus_connection_get_unix_fd(DBusConnection *c, int *fd) { return bym_dbus_load() ? bym_dbus.connection_get_unix_fd(c, fd) : 0; }
static inline dbus_bool_t dbus_connection_register_object_path(DBusConnection *c, const char *p, const DBusObjectPathVTable *v, void *u) { return bym_dbus_load() ? bym_dbus.connection_register_object_path(c, p, v, u) : 0; }
static inline dbus_bool_t dbus_connection_unregister_object_path(DBusConnection *c, const char *p) { return bym_dbus_load() ? bym_dbus.connection_unregister_object_path(c, p) : 0; }
static inline void dbus_connection_close(DBusConnection *c) { if (bym_dbus_load()) bym_dbus.connection_close(c); }
static inline void dbus_connection_unref(DBusConnection *c) { if (bym_dbus_load()) bym_dbus.connection_unref(c); }
static inline dbus_bool_t dbus_connection_get_is_connected(DBusConnection *c) { return bym_dbus_load() ? bym_dbus.connection_get_is_connected(c) : 0; }
static inline dbus_bool_t dbus_connection_send(DBusConnection *c, DBusMessage *m, dbus_uint32_t *s) { return bym_dbus_load() ? bym_dbus.connection_send(c, m, s) : 0; }
static inline void dbus_connection_flush(DBusConnection *c) { if (bym_dbus_load()) bym_dbus.connection_flush(c); }
static inline dbus_bool_t dbus_connection_read_write(DBusConnection *c, int t) { return bym_dbus_load() ? bym_dbus.connection_read_write(c, t) : 0; }
static inline DBusDispatchStatus dbus_connection_dispatch(DBusConnection *c) { return bym_dbus_load() ? bym_dbus.connection_dispatch(c) : DBUS_DISPATCH_COMPLETE; }
static inline DBusMessage *dbus_connection_send_with_reply_and_block(DBusConnection *c, DBusMessage *m, int t, DBusError *e) { return bym_dbus_load() ? bym_dbus.connection_send_with_reply_and_block(c, m, t, e) : NULL; }
static inline DBusMessage *dbus_message_new_method_call(const char *b, const char *p, const char *i, const char *m) { return bym_dbus_load() ? bym_dbus.message_new_method_call(b, p, i, m) : NULL; }
static inline DBusMessage *dbus_message_new_method_return(DBusMessage *m) { return bym_dbus_load() ? bym_dbus.message_new_method_return(m) : NULL; }
static inline DBusMessage *dbus_message_new_error(DBusMessage *r, const char *n, const char *m) { return bym_dbus_load() ? bym_dbus.message_new_error(r, n, m) : NULL; }
static inline DBusMessage *dbus_message_new_signal(const char *p, const char *i, const char *n) { return bym_dbus_load() ? bym_dbus.message_new_signal(p, i, n) : NULL; }
static inline void dbus_message_unref(DBusMessage *m) { if (bym_dbus_load()) bym_dbus.message_unref(m); }
static inline int dbus_message_get_type(DBusMessage *m) { return bym_dbus_load() ? bym_dbus.message_get_type(m) : 0; }
static inline const char *dbus_message_get_interface(DBusMessage *m) { return bym_dbus_load() ? bym_dbus.message_get_interface(m) : NULL; }
static inline const char *dbus_message_get_member(DBusMessage *m) { return bym_dbus_load() ? bym_dbus.message_get_member(m) : NULL; }
static inline dbus_bool_t dbus_message_append_args(DBusMessage *m, int first, ...) {
    if (!bym_dbus_load()) return 0;
    va_list ap;
    va_start(ap, first);
    dbus_bool_t ok = bym_dbus.message_append_args_valist(m, first, ap);
    va_end(ap);
    return ok;
}
static inline dbus_bool_t dbus_message_get_args(DBusMessage *m, DBusError *e, int first, ...) {
    if (!bym_dbus_load()) return 0;
    va_list ap;
    va_start(ap, first);
    dbus_bool_t ok = bym_dbus.message_get_args_valist(m, e, first, ap);
    va_end(ap);
    return ok;
}
static inline dbus_bool_t dbus_message_iter_init(DBusMessage *m, DBusMessageIter *i) { return bym_dbus_load() ? bym_dbus.message_iter_init(m, i) : 0; }
static inline void dbus_message_iter_init_append(DBusMessage *m, DBusMessageIter *i) { if (bym_dbus_load()) bym_dbus.message_iter_init_append(m, i); }
static inline dbus_bool_t dbus_message_iter_open_container(DBusMessageIter *i, int t, const char *c, DBusMessageIter *s) { return bym_dbus_load() ? bym_dbus.message_iter_open_container(i, t, c, s) : 0; }
static inline dbus_bool_t dbus_message_iter_close_container(DBusMessageIter *i, DBusMessageIter *s) { return bym_dbus_load() ? bym_dbus.message_iter_close_container(i, s) : 0; }
static inline dbus_bool_t dbus_message_iter_append_basic(DBusMessageIter *i, int t, const void *v) { return bym_dbus_load() ? bym_dbus.message_iter_append_basic(i, t, v) : 0; }
static inline int dbus_message_iter_get_arg_type(DBusMessageIter *i) { return bym_dbus_load() ? bym_dbus.message_iter_get_arg_type(i) : DBUS_TYPE_INVALID; }
static inline void dbus_message_iter_recurse(DBusMessageIter *i, DBusMessageIter *s) { if (bym_dbus_load()) bym_dbus.message_iter_recurse(i, s); }
static inline void dbus_message_iter_get_basic(DBusMessageIter *i, void *v) { if (bym_dbus_load()) bym_dbus.message_iter_get_basic(i, v); }
static inline dbus_bool_t dbus_message_iter_next(DBusMessageIter *i) { return bym_dbus_load() ? bym_dbus.message_iter_next(i) : 0; }

#endif
