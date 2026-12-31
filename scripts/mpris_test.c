#include "now_playing.h"
#include <assert.h>
#include <dbus/dbus.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define NOW_BUS "org.mpris.MediaPlayer2.vein-of-sound"
#define NOW_PATH "/org/mpris/MediaPlayer2"
#define ROOT_IFACE "org.mpris.MediaPlayer2"
#define PLAYER_IFACE "org.mpris.MediaPlayer2.Player"
#define PROPS_IFACE "org.freedesktop.DBus.Properties"

static DBusConnection *client;
static int wake[2];

static DBusMessage *call(DBusMessage *msg) {
    DBusError err = DBUS_ERROR_INIT;
    DBusMessage *reply = dbus_connection_send_with_reply_and_block(client, msg, 2000, &err);
    if (!reply) fprintf(stderr, "mpris_test: %s: %s\n", err.name, err.message);
    dbus_error_free(&err);
    dbus_message_unref(msg);
    return reply;
}

static DBusMessage *get_property(const char *iface, const char *prop) {
    DBusMessage *msg = dbus_message_new_method_call(NOW_BUS, NOW_PATH, PROPS_IFACE, "Get");
    assert(msg);
    assert(dbus_message_append_args(msg, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &prop, DBUS_TYPE_INVALID));
    DBusMessage *reply = call(msg);
    assert(reply);
    return reply;
}

static void property_string(const char *iface, const char *prop, char *out, size_t len) {
    DBusMessage *reply = get_property(iface, prop);
    DBusMessageIter it, var;
    assert(dbus_message_iter_init(reply, &it));
    assert(dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT);
    dbus_message_iter_recurse(&it, &var);
    assert(dbus_message_iter_get_arg_type(&var) == DBUS_TYPE_STRING);
    const char *text;
    dbus_message_iter_get_basic(&var, &text);
    snprintf(out, len, "%s", text);
    dbus_message_unref(reply);
}

static int property_bool(const char *iface, const char *prop) {
    DBusMessage *reply = get_property(iface, prop);
    DBusMessageIter it, var;
    assert(dbus_message_iter_init(reply, &it));
    assert(dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT);
    dbus_message_iter_recurse(&it, &var);
    assert(dbus_message_iter_get_arg_type(&var) == DBUS_TYPE_BOOLEAN);
    dbus_bool_t value;
    dbus_message_iter_get_basic(&var, &value);
    dbus_message_unref(reply);
    return value;
}

static dbus_int64_t property_int64(const char *iface, const char *prop) {
    DBusMessage *reply = get_property(iface, prop);
    DBusMessageIter it, var;
    assert(dbus_message_iter_init(reply, &it));
    assert(dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT);
    dbus_message_iter_recurse(&it, &var);
    assert(dbus_message_iter_get_arg_type(&var) == DBUS_TYPE_INT64);
    dbus_int64_t value;
    dbus_message_iter_get_basic(&var, &value);
    dbus_message_unref(reply);
    return value;
}

static int metadata_string(const char *key, char *out, size_t len) {
    DBusMessage *reply = get_property(PLAYER_IFACE, "Metadata");
    DBusMessageIter it, var, dict;
    assert(dbus_message_iter_init(reply, &it));
    assert(dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT);
    dbus_message_iter_recurse(&it, &var);
    assert(dbus_message_iter_get_arg_type(&var) == DBUS_TYPE_ARRAY);
    dbus_message_iter_recurse(&var, &dict);
    for (; dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&dict)) {
        DBusMessageIter entry, field;
        dbus_message_iter_recurse(&dict, &entry);
        const char *name;
        dbus_message_iter_get_basic(&entry, &name);
        if (strcmp(name, key) != 0) continue;
        assert(dbus_message_iter_next(&entry));
        dbus_message_iter_recurse(&entry, &field);
        if (dbus_message_iter_get_arg_type(&field) == DBUS_TYPE_ARRAY) dbus_message_iter_recurse(&field, &field);
        const char *text;
        dbus_message_iter_get_basic(&field, &text);
        snprintf(out, len, "%s", text);
        dbus_message_unref(reply);
        return 1;
    }
    dbus_message_unref(reply);
    return 0;
}

static void send_simple(const char *iface, const char *member) {
    DBusMessage *msg = dbus_message_new_method_call(NOW_BUS, NOW_PATH, iface, member);
    assert(msg);
    DBusMessage *reply = call(msg);
    assert(reply);
    dbus_message_unref(reply);
}

static void send_seek(dbus_int64_t offset) {
    DBusMessage *msg = dbus_message_new_method_call(NOW_BUS, NOW_PATH, PLAYER_IFACE, "Seek");
    assert(msg);
    assert(dbus_message_append_args(msg, DBUS_TYPE_INT64, &offset, DBUS_TYPE_INVALID));
    DBusMessage *reply = call(msg);
    assert(reply);
    dbus_message_unref(reply);
}

static void send_position(const char *track, dbus_int64_t pos) {
    DBusMessage *msg = dbus_message_new_method_call(NOW_BUS, NOW_PATH, PLAYER_IFACE, "SetPosition");
    assert(msg);
    assert(dbus_message_append_args(msg, DBUS_TYPE_OBJECT_PATH, &track, DBUS_TYPE_INT64, &pos, DBUS_TYPE_INVALID));
    DBusMessage *reply = call(msg);
    assert(reply);
    dbus_message_unref(reply);
}

static void take_order(uint32_t kind, uint64_t pos, uint64_t tolerance) {
    BymNowOrder found = { 0 };
    int any = 0;
    for (int i = 0; i < 300; i++) {
        if (bym_now_take(&found)) {
            any = 1;
            break;
        }
        usleep(1000);
    }
    assert(any);
    assert(found.kind == kind);
    assert(found.pos_ms >= pos);
    assert(found.pos_ms <= pos + tolerance);
}

static int png_head(const char *url) {
    assert(strncmp(url, "file:///", 8) == 0);
    FILE *f = fopen(url + 7, "rb");
    if (!f) return 0;
    uint8_t sig[8] = { 0 };
    size_t got = fread(sig, 1, sizeof sig, f);
    fclose(f);
    return got == sizeof sig && sig[0] == 137 && sig[1] == 80;
}

static void test_metadata(void) {
    char text[512];
    property_string(ROOT_IFACE, "Identity", text, sizeof text);
    assert(strcmp(text, "Vein of Sound") == 0);
    property_string(ROOT_IFACE, "DesktopEntry", text, sizeof text);
    assert(strcmp(text, "vein-of-sound") == 0);
    property_string(PLAYER_IFACE, "PlaybackStatus", text, sizeof text);
    assert(strcmp(text, "Playing") == 0);
    assert(property_bool(ROOT_IFACE, "CanQuit"));
    assert(property_bool(PLAYER_IFACE, "CanPlay"));
    assert(property_bool(PLAYER_IFACE, "CanGoNext"));
    assert(property_bool(PLAYER_IFACE, "CanSeek"));
    dbus_int64_t pos = property_int64(PLAYER_IFACE, "Position");
    assert(pos >= 12500000);
    assert(pos < 20000000);
    assert(metadata_string("xesam:title", text, sizeof text));
    assert(strcmp(text, "Café") == 0);
    assert(metadata_string("xesam:artist", text, sizeof text));
    assert(strcmp(text, "Band") == 0);
    assert(metadata_string("mpris:artUrl", text, sizeof text));
    assert(png_head(text));
}

static void test_controls(void) {
    char track[256];
    assert(metadata_string("mpris:trackid", track, sizeof track));
    send_simple(PLAYER_IFACE, "Next");
    take_order(BYM_ORDER_NEXT, 0, 0);
    send_seek(5000000);
    take_order(BYM_ORDER_SEEK, 17000, 2000);
    send_position(track, 1500000);
    take_order(BYM_ORDER_SEEK, 1500, 0);
    send_position("/org/mpris/MediaPlayer2/TrackList/NoTrack", 1000000);
    BymNowOrder ignored = { 0 };
    assert(!bym_now_take(&ignored));
    send_simple(PLAYER_IFACE, "PlayPause");
    take_order(BYM_ORDER_TOGGLE, 0, 0);
    send_simple(ROOT_IFACE, "Quit");
    take_order(BYM_ORDER_QUIT, 0, 0);
}

static void test_art_and_stop(void) {
    char text[256];
    assert(metadata_string("mpris:artUrl", text, sizeof text));
    bym_now_art(NULL, 0, 0);
    assert(!metadata_string("mpris:artUrl", text, sizeof text));
    BymNowFacts stopped = { 0, 200000, BYM_NOW_STOPPED, BYM_CAN_PLAY };
    bym_now_show(NULL, 0, NULL, 0, NULL, 0, &stopped);
    property_string(PLAYER_IFACE, "PlaybackStatus", text, sizeof text);
    assert(strcmp(text, "Stopped") == 0);
    assert(!metadata_string("xesam:title", text, sizeof text));
}

int main(void) {
    assert(pipe(wake) == 0);
    fcntl(wake[1], F_SETFL, O_NONBLOCK);
    assert(bym_now_open(wake[1]) == 1);
    DBusError err = DBUS_ERROR_INIT;
    client = dbus_bus_get_private(DBUS_BUS_SESSION, &err);
    assert(client);
    dbus_connection_set_exit_on_disconnect(client, FALSE);
    BymNowFacts facts = { 12500, 200000, BYM_NOW_PLAYING, BYM_CAN_PLAY | BYM_CAN_NEXT | BYM_CAN_PREV | BYM_CAN_SEEK };
    bym_now_show((const uint8_t *)"Café", 5, (const uint8_t *)"Band", 4, (const uint8_t *)"LP", 2, &facts);
    uint8_t red[16] = { 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255 };
    bym_now_art(red, sizeof red, 2);
    test_metadata();
    test_controls();
    test_art_and_stop();
    dbus_connection_close(client);
    dbus_connection_unref(client);
    bym_now_close();
    close(wake[0]);
    close(wake[1]);
    puts("checked linux mpris: metadata, artwork, controls, seek, quit and state updates");
    return 0;
}
