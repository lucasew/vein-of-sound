#ifndef VEIN_PULSE_MIN_H
#define VEIN_PULSE_MIN_H

#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>

typedef struct pa_context pa_context;
typedef struct pa_stream pa_stream;
typedef struct pa_threaded_mainloop pa_threaded_mainloop;
typedef struct pa_mainloop_api pa_mainloop_api;
typedef struct pa_time_event pa_time_event;
typedef struct pa_operation pa_operation;
typedef struct pa_channel_map pa_channel_map;
typedef struct pa_cvolume pa_cvolume;
typedef struct pa_spawn_api pa_spawn_api;
typedef uint64_t pa_usec_t;
struct timeval;

struct pa_mainloop_api {
    void (*time_free)(pa_time_event *e);
};

typedef enum {
    PA_SAMPLE_U8 = 0,
    PA_SAMPLE_ALAW = 1,
    PA_SAMPLE_ULAW = 2,
    PA_SAMPLE_S16LE = 3,
    PA_SAMPLE_S16BE = 4,
    PA_SAMPLE_FLOAT32LE = 5,
    PA_SAMPLE_FLOAT32BE = 6,
    PA_SAMPLE_S32LE = 7,
    PA_SAMPLE_S32BE = 8,
    PA_SAMPLE_S24LE = 9,
    PA_SAMPLE_S24BE = 10,
    PA_SAMPLE_S24_32LE = 11,
    PA_SAMPLE_S24_32BE = 12
} pa_sample_format_t;

typedef struct {
    pa_sample_format_t format;
    uint32_t rate;
    uint8_t channels;
} pa_sample_spec;

typedef struct {
    uint32_t maxlength;
    uint32_t tlength;
    uint32_t prebuf;
    uint32_t minreq;
    uint32_t fragsize;
} pa_buffer_attr;

typedef enum {
    PA_CONTEXT_UNCONNECTED = 0,
    PA_CONTEXT_CONNECTING = 1,
    PA_CONTEXT_AUTHORIZING = 2,
    PA_CONTEXT_SETTING_NAME = 3,
    PA_CONTEXT_READY = 4,
    PA_CONTEXT_FAILED = 5,
    PA_CONTEXT_TERMINATED = 6
} pa_context_state_t;

typedef enum {
    PA_STREAM_UNCONNECTED = 0,
    PA_STREAM_CREATING = 1,
    PA_STREAM_READY = 2,
    PA_STREAM_FAILED = 3,
    PA_STREAM_TERMINATED = 4
} pa_stream_state_t;

typedef enum {
    PA_OPERATION_RUNNING = 0,
    PA_OPERATION_DONE = 1,
    PA_OPERATION_CANCELLED = 2
} pa_operation_state_t;

typedef enum {
    PA_OK = 0,
    PA_ERR_ACCESS = 1,
    PA_ERR_COMMAND = 2,
    PA_ERR_INVALID = 3,
    PA_ERR_EXIST = 4,
    PA_ERR_NOENTITY = 5,
    PA_ERR_CONNECTIONREFUSED = 6,
    PA_ERR_PROTOCOL = 7,
    PA_ERR_TIMEOUT = 8,
    PA_ERR_AUTHKEY = 9,
    PA_ERR_INTERNAL = 10,
    PA_ERR_CONNECTIONTERMINATED = 11,
    PA_ERR_KILLED = 12,
    PA_ERR_INVALIDSERVER = 13,
    PA_ERR_MODINITFAILED = 14,
    PA_ERR_BADSTATE = 15,
    PA_ERR_NODATA = 16
} pa_error_code_t;

typedef enum {
    PA_CONTEXT_NOFLAGS = 0,
    PA_CONTEXT_NOAUTOSPAWN = 1,
    PA_CONTEXT_NOFAIL = 2
} pa_context_flags_t;

typedef enum {
    PA_STREAM_NOFLAGS = 0,
    PA_STREAM_START_CORKED = 1,
    PA_STREAM_INTERPOLATE_TIMING = 2,
    PA_STREAM_NOT_MONOTONIC = 4,
    PA_STREAM_AUTO_TIMING_UPDATE = 8,
    PA_STREAM_ADJUST_LATENCY = 0x2000
} pa_stream_flags_t;

typedef enum {
    PA_SEEK_RELATIVE = 0,
    PA_SEEK_ABSOLUTE = 1,
    PA_SEEK_RELATIVE_ON_READ = 2,
    PA_SEEK_RELATIVE_END = 3
} pa_seek_mode_t;

typedef void (*pa_context_notify_cb_t)(pa_context *c, void *userdata);
typedef void (*pa_stream_success_cb_t)(pa_stream *s, int success, void *userdata);
typedef void (*pa_stream_request_cb_t)(pa_stream *p, size_t nbytes, void *userdata);
typedef void (*pa_stream_notify_cb_t)(pa_stream *p, void *userdata);
typedef void (*pa_time_event_cb_t)(pa_mainloop_api *a, pa_time_event *e, const struct timeval *tv, void *userdata);
typedef void (*pa_free_cb_t)(void *p);

#define PA_USEC_INVALID ((pa_usec_t)-1)
#define PA_CONTEXT_IS_GOOD(x) ((x) == PA_CONTEXT_CONNECTING || (x) == PA_CONTEXT_AUTHORIZING || (x) == PA_CONTEXT_SETTING_NAME || (x) == PA_CONTEXT_READY)
#define PA_STREAM_IS_GOOD(x) ((x) == PA_STREAM_CREATING || (x) == PA_STREAM_READY)

#ifdef BYM_PULSE_DIRECT
pa_usec_t pa_rtclock_now(void);
pa_threaded_mainloop *pa_threaded_mainloop_new(void);
void pa_threaded_mainloop_free(pa_threaded_mainloop *m);
int pa_threaded_mainloop_start(pa_threaded_mainloop *m);
void pa_threaded_mainloop_stop(pa_threaded_mainloop *m);
void pa_threaded_mainloop_lock(pa_threaded_mainloop *m);
void pa_threaded_mainloop_unlock(pa_threaded_mainloop *m);
void pa_threaded_mainloop_wait(pa_threaded_mainloop *m);
void pa_threaded_mainloop_signal(pa_threaded_mainloop *m, int wait_for_accept);
pa_mainloop_api *pa_threaded_mainloop_get_api(pa_threaded_mainloop *m);
pa_context *pa_context_new(pa_mainloop_api *mainloop, const char *name);
void pa_context_set_state_callback(pa_context *c, pa_context_notify_cb_t cb, void *userdata);
int pa_context_connect(pa_context *c, const char *server, pa_context_flags_t flags, const pa_spawn_api *api);
void pa_context_disconnect(pa_context *c);
void pa_context_unref(pa_context *c);
int pa_context_errno(const pa_context *c);
pa_context_state_t pa_context_get_state(const pa_context *c);
pa_time_event *pa_context_rttime_new(const pa_context *c, pa_usec_t usec, pa_time_event_cb_t cb, void *userdata);
void pa_context_rttime_restart(const pa_context *c, pa_time_event *e, pa_usec_t usec);
const char *pa_strerror(int error);
pa_stream *pa_stream_new(pa_context *c, const char *name, const pa_sample_spec *ss, const pa_channel_map *map);
void pa_stream_set_state_callback(pa_stream *p, pa_stream_notify_cb_t cb, void *userdata);
void pa_stream_set_write_callback(pa_stream *p, pa_stream_request_cb_t cb, void *userdata);
int pa_stream_connect_playback(pa_stream *p, const char *dev, const pa_buffer_attr *attr, pa_stream_flags_t flags, const pa_cvolume *volume, pa_stream *sync_stream);
int pa_stream_disconnect(pa_stream *s);
void pa_stream_unref(pa_stream *s);
pa_stream_state_t pa_stream_get_state(const pa_stream *p);
size_t pa_stream_writable_size(const pa_stream *p);
int pa_stream_write(pa_stream *p, const void *data, size_t nbytes, pa_free_cb_t free_cb, int64_t offset, pa_seek_mode_t seek);
int pa_stream_get_latency(pa_stream *s, pa_usec_t *r_usec, int *negative);
pa_operation *pa_stream_cork(pa_stream *s, int b, pa_stream_success_cb_t cb, void *userdata);
pa_operation *pa_stream_flush(pa_stream *s, pa_stream_success_cb_t cb, void *userdata);
pa_operation *pa_stream_drain(pa_stream *s, pa_stream_success_cb_t cb, void *userdata);
pa_operation_state_t pa_operation_get_state(const pa_operation *o);
void pa_operation_cancel(pa_operation *o);
void pa_operation_unref(pa_operation *o);
#else
typedef struct {
    pa_usec_t (*rtclock_now)(void);
    pa_threaded_mainloop *(*threaded_mainloop_new)(void);
    void (*threaded_mainloop_free)(pa_threaded_mainloop *);
    int (*threaded_mainloop_start)(pa_threaded_mainloop *);
    void (*threaded_mainloop_stop)(pa_threaded_mainloop *);
    void (*threaded_mainloop_lock)(pa_threaded_mainloop *);
    void (*threaded_mainloop_unlock)(pa_threaded_mainloop *);
    void (*threaded_mainloop_wait)(pa_threaded_mainloop *);
    void (*threaded_mainloop_signal)(pa_threaded_mainloop *, int);
    pa_mainloop_api *(*threaded_mainloop_get_api)(pa_threaded_mainloop *);
    pa_context *(*context_new)(pa_mainloop_api *, const char *);
    void (*context_set_state_callback)(pa_context *, pa_context_notify_cb_t, void *);
    int (*context_connect)(pa_context *, const char *, pa_context_flags_t, const pa_spawn_api *);
    void (*context_disconnect)(pa_context *);
    void (*context_unref)(pa_context *);
    int (*context_errno)(const pa_context *);
    pa_context_state_t (*context_get_state)(const pa_context *);
    pa_time_event *(*context_rttime_new)(const pa_context *, pa_usec_t, pa_time_event_cb_t, void *);
    void (*context_rttime_restart)(const pa_context *, pa_time_event *, pa_usec_t);
    const char *(*strerror_fn)(int);
    pa_stream *(*stream_new)(pa_context *, const char *, const pa_sample_spec *, const pa_channel_map *);
    void (*stream_set_state_callback)(pa_stream *, pa_stream_notify_cb_t, void *);
    void (*stream_set_write_callback)(pa_stream *, pa_stream_request_cb_t, void *);
    int (*stream_connect_playback)(pa_stream *, const char *, const pa_buffer_attr *, pa_stream_flags_t, const pa_cvolume *, pa_stream *);
    int (*stream_disconnect)(pa_stream *);
    void (*stream_unref)(pa_stream *);
    pa_stream_state_t (*stream_get_state)(const pa_stream *);
    size_t (*stream_writable_size)(const pa_stream *);
    int (*stream_write)(pa_stream *, const void *, size_t, pa_free_cb_t, int64_t, pa_seek_mode_t);
    int (*stream_get_latency)(pa_stream *, pa_usec_t *, int *);
    pa_operation *(*stream_cork)(pa_stream *, int, pa_stream_success_cb_t, void *);
    pa_operation *(*stream_flush)(pa_stream *, pa_stream_success_cb_t, void *);
    pa_operation *(*stream_drain)(pa_stream *, pa_stream_success_cb_t, void *);
    pa_operation_state_t (*operation_get_state)(const pa_operation *);
    void (*operation_cancel)(pa_operation *);
    void (*operation_unref)(pa_operation *);
} BymPulseApi;

static BymPulseApi bym_pulse;
static int bym_pulse_ready;

static int bym_pulse_load(void) {
    if (bym_pulse_ready) return bym_pulse.rtclock_now != NULL;
    bym_pulse_ready = 1;
    void *lib = dlopen("libpulse.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return 0;
#define BYM_PA_LOAD(field, name) do { *(void **)(&bym_pulse.field) = dlsym(lib, name); } while (0)
    BYM_PA_LOAD(rtclock_now, "pa_rtclock_now"); BYM_PA_LOAD(threaded_mainloop_new, "pa_threaded_mainloop_new");
    BYM_PA_LOAD(threaded_mainloop_free, "pa_threaded_mainloop_free"); BYM_PA_LOAD(threaded_mainloop_start, "pa_threaded_mainloop_start");
    BYM_PA_LOAD(threaded_mainloop_stop, "pa_threaded_mainloop_stop"); BYM_PA_LOAD(threaded_mainloop_lock, "pa_threaded_mainloop_lock");
    BYM_PA_LOAD(threaded_mainloop_unlock, "pa_threaded_mainloop_unlock"); BYM_PA_LOAD(threaded_mainloop_wait, "pa_threaded_mainloop_wait");
    BYM_PA_LOAD(threaded_mainloop_signal, "pa_threaded_mainloop_signal"); BYM_PA_LOAD(threaded_mainloop_get_api, "pa_threaded_mainloop_get_api");
    BYM_PA_LOAD(context_new, "pa_context_new"); BYM_PA_LOAD(context_set_state_callback, "pa_context_set_state_callback");
    BYM_PA_LOAD(context_connect, "pa_context_connect"); BYM_PA_LOAD(context_disconnect, "pa_context_disconnect");
    BYM_PA_LOAD(context_unref, "pa_context_unref"); BYM_PA_LOAD(context_errno, "pa_context_errno");
    BYM_PA_LOAD(context_get_state, "pa_context_get_state"); BYM_PA_LOAD(context_rttime_new, "pa_context_rttime_new");
    BYM_PA_LOAD(context_rttime_restart, "pa_context_rttime_restart"); BYM_PA_LOAD(strerror_fn, "pa_strerror");
    BYM_PA_LOAD(stream_new, "pa_stream_new"); BYM_PA_LOAD(stream_set_state_callback, "pa_stream_set_state_callback");
    BYM_PA_LOAD(stream_set_write_callback, "pa_stream_set_write_callback"); BYM_PA_LOAD(stream_connect_playback, "pa_stream_connect_playback");
    BYM_PA_LOAD(stream_disconnect, "pa_stream_disconnect"); BYM_PA_LOAD(stream_unref, "pa_stream_unref");
    BYM_PA_LOAD(stream_get_state, "pa_stream_get_state"); BYM_PA_LOAD(stream_writable_size, "pa_stream_writable_size");
    BYM_PA_LOAD(stream_write, "pa_stream_write"); BYM_PA_LOAD(stream_get_latency, "pa_stream_get_latency");
    BYM_PA_LOAD(stream_cork, "pa_stream_cork"); BYM_PA_LOAD(stream_flush, "pa_stream_flush");
    BYM_PA_LOAD(stream_drain, "pa_stream_drain"); BYM_PA_LOAD(operation_get_state, "pa_operation_get_state");
    BYM_PA_LOAD(operation_cancel, "pa_operation_cancel"); BYM_PA_LOAD(operation_unref, "pa_operation_unref");
#undef BYM_PA_LOAD
    return bym_pulse.rtclock_now != NULL;
}

static inline pa_usec_t pa_rtclock_now(void) { return bym_pulse_load() ? bym_pulse.rtclock_now() : 0; }
static inline pa_threaded_mainloop *pa_threaded_mainloop_new(void) { return bym_pulse_load() ? bym_pulse.threaded_mainloop_new() : NULL; }
static inline void pa_threaded_mainloop_free(pa_threaded_mainloop *m) { if (bym_pulse_load()) bym_pulse.threaded_mainloop_free(m); }
static inline int pa_threaded_mainloop_start(pa_threaded_mainloop *m) { return bym_pulse_load() ? bym_pulse.threaded_mainloop_start(m) : -1; }
static inline void pa_threaded_mainloop_stop(pa_threaded_mainloop *m) { if (bym_pulse_load()) bym_pulse.threaded_mainloop_stop(m); }
static inline void pa_threaded_mainloop_lock(pa_threaded_mainloop *m) { if (bym_pulse_load()) bym_pulse.threaded_mainloop_lock(m); }
static inline void pa_threaded_mainloop_unlock(pa_threaded_mainloop *m) { if (bym_pulse_load()) bym_pulse.threaded_mainloop_unlock(m); }
static inline void pa_threaded_mainloop_wait(pa_threaded_mainloop *m) { if (bym_pulse_load()) bym_pulse.threaded_mainloop_wait(m); }
static inline void pa_threaded_mainloop_signal(pa_threaded_mainloop *m, int w) { if (bym_pulse_load()) bym_pulse.threaded_mainloop_signal(m, w); }
static inline pa_mainloop_api *pa_threaded_mainloop_get_api(pa_threaded_mainloop *m) { return bym_pulse_load() ? bym_pulse.threaded_mainloop_get_api(m) : NULL; }
static inline pa_context *pa_context_new(pa_mainloop_api *a, const char *n) { return bym_pulse_load() ? bym_pulse.context_new(a, n) : NULL; }
static inline void pa_context_set_state_callback(pa_context *c, pa_context_notify_cb_t cb, void *u) { if (bym_pulse_load()) bym_pulse.context_set_state_callback(c, cb, u); }
static inline int pa_context_connect(pa_context *c, const char *s, pa_context_flags_t f, const pa_spawn_api *a) { return bym_pulse_load() ? bym_pulse.context_connect(c, s, f, a) : -1; }
static inline void pa_context_disconnect(pa_context *c) { if (bym_pulse_load()) bym_pulse.context_disconnect(c); }
static inline void pa_context_unref(pa_context *c) { if (bym_pulse_load()) bym_pulse.context_unref(c); }
static inline int pa_context_errno(const pa_context *c) { return bym_pulse_load() ? bym_pulse.context_errno(c) : PA_ERR_INTERNAL; }
static inline pa_context_state_t pa_context_get_state(const pa_context *c) { return bym_pulse_load() ? bym_pulse.context_get_state(c) : PA_CONTEXT_UNCONNECTED; }
static inline pa_time_event *pa_context_rttime_new(const pa_context *c, pa_usec_t u, pa_time_event_cb_t cb, void *x) { return bym_pulse_load() ? bym_pulse.context_rttime_new(c, u, cb, x) : NULL; }
static inline void pa_context_rttime_restart(const pa_context *c, pa_time_event *e, pa_usec_t u) { if (bym_pulse_load()) bym_pulse.context_rttime_restart(c, e, u); }
static inline const char *pa_strerror(int e) { return bym_pulse_load() ? bym_pulse.strerror_fn(e) : "error"; }
static inline pa_stream *pa_stream_new(pa_context *c, const char *n, const pa_sample_spec *s, const pa_channel_map *m) { return bym_pulse_load() ? bym_pulse.stream_new(c, n, s, m) : NULL; }
static inline void pa_stream_set_state_callback(pa_stream *s, pa_stream_notify_cb_t cb, void *u) { if (bym_pulse_load()) bym_pulse.stream_set_state_callback(s, cb, u); }
static inline void pa_stream_set_write_callback(pa_stream *s, pa_stream_request_cb_t cb, void *u) { if (bym_pulse_load()) bym_pulse.stream_set_write_callback(s, cb, u); }
static inline int pa_stream_connect_playback(pa_stream *s, const char *d, const pa_buffer_attr *a, pa_stream_flags_t f, const pa_cvolume *v, pa_stream *o) { return bym_pulse_load() ? bym_pulse.stream_connect_playback(s, d, a, f, v, o) : -1; }
static inline int pa_stream_disconnect(pa_stream *s) { return bym_pulse_load() ? bym_pulse.stream_disconnect(s) : -1; }
static inline void pa_stream_unref(pa_stream *s) { if (bym_pulse_load()) bym_pulse.stream_unref(s); }
static inline pa_stream_state_t pa_stream_get_state(const pa_stream *s) { return bym_pulse_load() ? bym_pulse.stream_get_state(s) : PA_STREAM_UNCONNECTED; }
static inline size_t pa_stream_writable_size(const pa_stream *s) { return bym_pulse_load() ? bym_pulse.stream_writable_size(s) : 0; }
static inline int pa_stream_write(pa_stream *s, const void *d, size_t n, pa_free_cb_t f, int64_t o, pa_seek_mode_t m) { return bym_pulse_load() ? bym_pulse.stream_write(s, d, n, f, o, m) : -1; }
static inline int pa_stream_get_latency(pa_stream *s, pa_usec_t *u, int *n) { return bym_pulse_load() ? bym_pulse.stream_get_latency(s, u, n) : -1; }
static inline pa_operation *pa_stream_cork(pa_stream *s, int b, pa_stream_success_cb_t cb, void *u) { return bym_pulse_load() ? bym_pulse.stream_cork(s, b, cb, u) : NULL; }
static inline pa_operation *pa_stream_flush(pa_stream *s, pa_stream_success_cb_t cb, void *u) { return bym_pulse_load() ? bym_pulse.stream_flush(s, cb, u) : NULL; }
static inline pa_operation *pa_stream_drain(pa_stream *s, pa_stream_success_cb_t cb, void *u) { return bym_pulse_load() ? bym_pulse.stream_drain(s, cb, u) : NULL; }
static inline pa_operation_state_t pa_operation_get_state(const pa_operation *o) { return bym_pulse_load() ? bym_pulse.operation_get_state(o) : PA_OPERATION_CANCELLED; }
static inline void pa_operation_cancel(pa_operation *o) { if (bym_pulse_load()) bym_pulse.operation_cancel(o); }
static inline void pa_operation_unref(pa_operation *o) { if (bym_pulse_load()) bym_pulse.operation_unref(o); }
#endif

#endif
