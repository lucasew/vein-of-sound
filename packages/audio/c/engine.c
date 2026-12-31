#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif

#include "chunk_io.h"
#include "deadline.h"
#include "engine.h"
#include "sink.h"

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#include <mach/mach.h>
#include <pthread/qos.h>
#elif defined(__linux__)
#include <dlfcn.h>
#include <stddef.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

#define BYM_STOPPED 0
#define BYM_LOADING 1
#define BYM_PLAYING 2
#define BYM_PAUSED 3
#define BYM_ENDED 4
#define BYM_FAILED 5
#define BYM_RATE 48000
#define BYM_URL_CAP 4096
#define BYM_UA_CAP 512
#define BYM_ERR_CAP 256
#define BYM_AT_END 1
#define BYM_CUT_OFF 2
#define BYM_BROKEN 3
#define BYM_GO_ON 4
#define BYM_PCM_SAMPLES 8192
#define BYM_BAD_PACKETS 50
#define BYM_SILENCE_US "10000000"
#define BYM_OUTPUT_TRIES 5
#define BYM_OUTPUT_RETRY_MS 250
#define BYM_OUTPUT_PROVEN_MS 1000

#define BYM_FAILURE_NONE 0
#define BYM_FAILURE_NETWORK 1
#define BYM_FAILURE_DECODE 2
#define BYM_FAILURE_OUTPUT 3

typedef struct {
    BymEngine *engine;
    uint64_t track;
    atomic_int ahead;
    atomic_int dropped;
    AVFormatContext *fmt;
    BymChunkIo *chunk;
    AVCodecContext *dec;
    SwrContext *swr;
    AVPacket *pkt;
    AVFrame *frame;
    float *pcm;
    int32_t stream_idx;
    int64_t skip_to_ms;
    int64_t end_ms;
    int64_t heard_ms;
    int64_t lost_ms;
    int32_t output_tries;
    int32_t bad_packets;
    int32_t has_decoded;
} DecodeCtx;

struct BymEngine {
    pthread_t thread;
    pthread_t preparer;
    pthread_mutex_t mu;
    pthread_cond_t cv;
    pthread_rwlock_t sink_rw;
    BymSink *sink;
    DecodeCtx *cur;
    DecodeCtx *tail;
    DecodeCtx *next;
    int32_t next_ready;
    int32_t has_next_job;
    uint64_t next_track;
    char next_url[BYM_URL_CAP];
    char next_agent[BYM_UA_CAP];
    uint64_t track;
    int32_t null_output;
    int32_t has_job;
    int32_t busy;
    uint64_t generation;
    char url[BYM_URL_CAP];
    char user_agent[BYM_UA_CAP];
    char err_msg[BYM_ERR_CAP];
    atomic_int state;
    atomic_int failure;
    atomic_int paused;
    atomic_int stop_req;
    atomic_int quit_req;
    atomic_int unwatched;
    atomic_int opened;
    atomic_int volume_pct;
    atomic_int muted;
    atomic_llong pos_ms;
    atomic_llong dur_ms;
    atomic_llong seek_ms;
    atomic_ullong frames_decoded;
    atomic_ullong state_seq;
};

static void copy_cstr(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, cap, "%s", src);
}

static int32_t is_aborted(BymEngine *e) {
    return atomic_load(&e->stop_req) || atomic_load(&e->quit_req);
}

static int32_t has_seek(BymEngine *e) {
    return atomic_load(&e->seek_ms) >= 0;
}

static int is_interrupted(void *opaque) {
    DecodeCtx *c = (DecodeCtx *)opaque;
    BymEngine *e = c->engine;
    if (atomic_load(&c->ahead)) return atomic_load(&c->dropped);
    return is_aborted(e) || (atomic_load(&e->opened) && has_seek(e));
}

static int is_sink_interrupted(void *opaque) {
    BymEngine *e = (BymEngine *)opaque;
    return is_aborted(e) || has_seek(e);
}

static void bump_state(BymEngine *e, int32_t state) {
    atomic_store(&e->state, state);
    atomic_fetch_add(&e->state_seq, 1);
    pthread_cond_broadcast(&e->cv);
}

static void record_error(BymEngine *e, int32_t failure, const char *msg) {
    pthread_mutex_lock(&e->mu);
    if (!e->has_job && !is_aborted(e)) {
        copy_cstr(e->err_msg, BYM_ERR_CAP, msg);
        atomic_store(&e->failure, failure);
        bump_state(e, BYM_FAILED);
    }
    pthread_mutex_unlock(&e->mu);
}

static void set_state(BymEngine *e, int32_t state) {
    pthread_mutex_lock(&e->mu);
    if (!e->has_job) bump_state(e, state);
    pthread_mutex_unlock(&e->mu);
}

static void hold_sink(BymEngine *e, int32_t on) {
    pthread_rwlock_rdlock(&e->sink_rw);
    if (e->sink) bym_sink_hold(e->sink, on);
    pthread_rwlock_unlock(&e->sink_rw);
}

static void wake_sink(BymEngine *e) {
    pthread_rwlock_rdlock(&e->sink_rw);
    if (e->sink) bym_sink_wake(e->sink);
    pthread_rwlock_unlock(&e->sink_rw);
}

static void poke_source(DecodeCtx *c) {
    if (c && c->chunk) bym_chunk_io_poke(c->chunk);
}

static void drop_next(BymEngine *e) {
    e->has_next_job = 0;
    e->next_ready = 0;
    e->next_track = 0;
    if (!e->next) return;
    atomic_store(&e->next->dropped, 1);
    poke_source(e->next);
    pthread_cond_broadcast(&e->cv);
}

static void close_sink(BymEngine *e) {
    pthread_rwlock_wrlock(&e->sink_rw);
    BymSink *s = e->sink;
    e->sink = NULL;
    pthread_rwlock_unlock(&e->sink_rw);
    if (s) bym_sink_close(s);
}

static int32_t wait_before_try(BymEngine *e, int32_t tries) {
    if (tries == 0) return !is_aborted(e);
    struct timespec at = bym_deadline((int64_t)BYM_OUTPUT_RETRY_MS << (tries - 1));
    pthread_mutex_lock(&e->mu);
    while (!is_aborted(e) && pthread_cond_timedwait(&e->cv, &e->mu, &at) == 0) {}
    pthread_mutex_unlock(&e->mu);
    return !is_aborted(e);
}

static void try_outputs(BymEngine *e, DecodeCtx *c, char *err) {
    BymStop stop = { is_sink_interrupted, e };
    while (!e->sink && c->output_tries < BYM_OUTPUT_TRIES && wait_before_try(e, c->output_tries)) {
        c->output_tries += 1;
        BymSink *s = bym_sink_open(BYM_RATE, stop, err, BYM_ERR_CAP);
        pthread_rwlock_wrlock(&e->sink_rw);
        e->sink = s;
        pthread_rwlock_unlock(&e->sink_rw);
    }
}

static int32_t open_output(BymEngine *e, DecodeCtx *c) {
    if (e->null_output || e->sink) return 0;
    char err[BYM_ERR_CAP] = {0};
    try_outputs(e, c, err);
    if (e->sink) return 0;
    record_error(e, BYM_FAILURE_OUTPUT, err[0] ? err : "audio output failed");
    return -1;
}

static void replay_from(BymEngine *e, int64_t ms) {
    pthread_mutex_lock(&e->mu);
    if (!e->has_job && atomic_load(&e->seek_ms) < 0) atomic_store(&e->seek_ms, ms);
    pthread_mutex_unlock(&e->mu);
}

static int32_t recover_output(BymEngine *e) {
    DecodeCtx *c = e->tail ? e->tail : e->cur;
    close_sink(e);
    if (llabs(c->heard_ms - c->lost_ms) >= BYM_OUTPUT_PROVEN_MS) c->output_tries = 0;
    c->lost_ms = c->heard_ms;
    if (open_output(e, c) < 0) return -1;
    replay_from(e, c->heard_ms);
    return 0;
}

static void free_source(DecodeCtx *c) {
    if (!c) return;
    free(c->pcm);
    av_frame_free(&c->frame);
    av_packet_free(&c->pkt);
    swr_free(&c->swr);
    avcodec_free_context(&c->dec);
    avformat_close_input(&c->fmt);
    bym_chunk_io_close(c->chunk);
    free(c);
}

static AVDictionary *build_probe_opts(void) {
    AVDictionary *opts = NULL;
    av_dict_set(&opts, "probesize", "65536", 0);
    av_dict_set(&opts, "analyzeduration", "500000", 0);
    return opts;
}

static AVDictionary *build_open_opts(const char *url, const char *ua) {
    AVDictionary *opts = build_probe_opts();
    if (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0) {
        av_dict_set(&opts, "icy", "0", 0);
        av_dict_set(&opts, "reconnect", "1", 0);
        av_dict_set(&opts, "reconnect_streamed", "1", 0);
        av_dict_set(&opts, "reconnect_delay_max", "2", 0);
        av_dict_set(&opts, "rw_timeout", BYM_SILENCE_US, 0);
        if (ua && ua[0]) av_dict_set(&opts, "user_agent", ua, 0);
#ifdef __linux__
        av_dict_set(&opts, "ca_file", "/etc/ssl/certs/ca-certificates.crt", 0);
#endif
    }
    return opts;
}

static int32_t open_chunked(DecodeCtx *c, const char *url, const char *ua) {
    BymChunkIo *chunk = bym_chunk_io_open(url, ua, (AVIOInterruptCB){ is_interrupted, c }, &c->fmt);
    if (!chunk) return AVERROR(ENOMEM);
    pthread_mutex_lock(&c->engine->mu);
    c->chunk = chunk;
    pthread_mutex_unlock(&c->engine->mu);
    AVDictionary *opts = build_probe_opts();
    int32_t rc = avformat_open_input(&c->fmt, NULL, NULL, &opts);
    av_dict_free(&opts);
    return rc;
}

static int32_t open_direct(DecodeCtx *c, const char *url, const char *ua) {
    c->fmt = avformat_alloc_context();
    if (!c->fmt) return AVERROR(ENOMEM);
    c->fmt->interrupt_callback = (AVIOInterruptCB){ is_interrupted, c };
    AVDictionary *opts = build_open_opts(url, ua);
    int rc = avformat_open_input(&c->fmt, url, NULL, &opts);
    av_dict_free(&opts);
    return rc;
}

static int32_t open_input_fmt(DecodeCtx *c, const char *url, const char *ua) {
    int32_t rc = bym_needs_chunk_io(url) ? open_chunked(c, url, ua) : open_direct(c, url, ua);
    return rc < 0 ? rc : avformat_find_stream_info(c->fmt, NULL);
}

static int32_t open_failure(DecodeCtx *c, int32_t rc) {
    if (c->chunk && bym_chunk_io_failed(c->chunk)) return BYM_FAILURE_NETWORK;
    return rc == AVERROR_INVALIDDATA || rc == AVERROR(EINVAL) ? BYM_FAILURE_DECODE : BYM_FAILURE_NETWORK;
}

static int32_t open_decoder(DecodeCtx *c) {
    const AVCodec *codec = NULL;
    c->stream_idx = av_find_best_stream(c->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
    if (c->stream_idx < 0 || !codec) return -1;
    c->dec = avcodec_alloc_context3(codec);
    if (!c->dec) return -1;
    AVStream *st = c->fmt->streams[c->stream_idx];
    if (avcodec_parameters_to_context(c->dec, st->codecpar) < 0) return -1;
    c->dec->thread_count = 1;
    return avcodec_open2(c->dec, codec, NULL);
}

static int32_t open_resampler(DecodeCtx *c) {
    AVChannelLayout out_layout = AV_CHANNEL_LAYOUT_STEREO;
    AVChannelLayout in_layout = c->dec->ch_layout;
    if (in_layout.nb_channels <= 0) av_channel_layout_default(&in_layout, 2);
    int rc = swr_alloc_set_opts2(
        &c->swr, &out_layout, AV_SAMPLE_FMT_FLT, BYM_RATE,
        &in_layout, c->dec->sample_fmt, c->dec->sample_rate, 0, NULL
    );
    if (rc < 0 || !c->swr) return -1;
    return swr_init(c->swr);
}

static int32_t alloc_decode_buffers(DecodeCtx *c) {
    c->pkt = av_packet_alloc();
    c->frame = av_frame_alloc();
    c->pcm = (float *)malloc(BYM_PCM_SAMPLES * 2 * sizeof(float));
    return (c->pkt && c->frame && c->pcm) ? 0 : -1;
}

static DecodeCtx *new_source(BymEngine *e, uint64_t track, int32_t ahead) {
    DecodeCtx *c = (DecodeCtx *)calloc(1, sizeof(*c));
    if (!c) return NULL;
    c->engine = e;
    c->track = track;
    atomic_init(&c->ahead, ahead);
    atomic_init(&c->dropped, 0);
    return c;
}

static int32_t open_source(DecodeCtx *c, const char *url, const char *ua) {
    if (alloc_decode_buffers(c) < 0) return BYM_FAILURE_DECODE;
    int32_t rc = open_input_fmt(c, url, ua);
    if (rc < 0) return open_failure(c, rc);
    return open_decoder(c) < 0 || open_resampler(c) < 0 ? BYM_FAILURE_DECODE : BYM_FAILURE_NONE;
}

static void apply_gain(float *pcm, int32_t total_samples, int32_t vol, int32_t muted) {
    if (muted || vol <= 0) {
        memset(pcm, 0, (size_t)total_samples * sizeof(float));
        return;
    }
    if (vol >= 100) return;
    float scale = (float)vol / 100.0f;
    for (int32_t i = 0; i < total_samples; i++) pcm[i] *= scale;
}

static int32_t write_pcm(BymEngine *e, DecodeCtx *c, int32_t frames) {
    int32_t vol = atomic_load(&e->volume_pct);
    int32_t muted = atomic_load(&e->muted);
    apply_gain(c->pcm, frames * 2, vol, muted);
    atomic_fetch_add(&e->frames_decoded, (uint64_t)frames);
    if (e->null_output) return 0;
    if (bym_sink_write(e->sink, c->pcm, frames, NULL, 0) == 0) return 0;
    if (has_seek(e)) return 0;
    return is_aborted(e) ? -1 : recover_output(e);
}

static int64_t frame_start_us(DecodeCtx *c, AVFrame *f) {
    if (f->best_effort_timestamp == AV_NOPTS_VALUE) return c->end_ms * 1000;
    AVRational tb = c->fmt->streams[c->stream_idx]->time_base;
    return av_rescale_q(f->best_effort_timestamp, tb, (AVRational){1, 1000000});
}

static int64_t frame_end_ms(DecodeCtx *c, AVFrame *f) {
    int64_t length = f->sample_rate > 0 ? (int64_t)f->nb_samples * 1000000 / f->sample_rate : 0;
    return av_rescale(frame_start_us(c, f) + length, 1, 1000);
}

static int32_t is_before_target(DecodeCtx *c) {
    if (c->skip_to_ms > 0 && c->end_ms <= c->skip_to_ms) return 1;
    c->skip_to_ms = 0;
    return 0;
}

static int64_t duration_ms(DecodeCtx *c) {
    int64_t us = c->fmt->duration;
    return us != AV_NOPTS_VALUE && us > 0 ? us / 1000 : 0;
}

static void show_next(BymEngine *e) {
    e->track = e->cur->track;
    atomic_store(&e->dur_ms, duration_ms(e->cur));
    bump_state(e, atomic_load(&e->state));
}

static int32_t publish_place(BymEngine *e, DecodeCtx *heard) {
    pthread_mutex_lock(&e->mu);
    int32_t shown = !e->has_job && !has_seek(e);
    int32_t crossed = shown && e->tail && heard == e->cur;
    if (shown) atomic_store(&e->pos_ms, heard->heard_ms);
    if (crossed) show_next(e);
    pthread_mutex_unlock(&e->mu);
    return crossed;
}

static void publish_heard(BymEngine *e, DecodeCtx *c, int64_t ms) {
    DecodeCtx *heard = c;
    if (e->tail && ms < 0) {
        heard = e->tail;
        ms += heard->end_ms;
    }
    if (ms > heard->heard_ms) heard->heard_ms = ms;
    if (!publish_place(e, heard)) return;
    free_source(e->tail);
    e->tail = NULL;
}

static int32_t play_frame(BymEngine *e, DecodeCtx *c) {
    if (has_seek(e)) return 0;
    c->end_ms = frame_end_ms(c, c->frame);
    if (is_before_target(c)) return 0;
    uint8_t *out_planes[1] = { (uint8_t *)c->pcm };
    int32_t out_n = swr_convert(
        c->swr, out_planes, BYM_PCM_SAMPLES,
        (const uint8_t **)c->frame->extended_data, c->frame->nb_samples
    );
    if (out_n > 0 && write_pcm(e, c, out_n) < 0) return -1;
    publish_heard(e, c, c->end_ms - bym_sink_latency_ms(e->sink));
    return 0;
}

static int32_t drain_frames(BymEngine *e, DecodeCtx *c) {
    int rc;
    while ((rc = avcodec_receive_frame(c->dec, c->frame)) == 0) {
        c->has_decoded = 1;
        c->bad_packets = 0;
        int32_t res = play_frame(e, c);
        av_frame_unref(c->frame);
        if (res < 0) return -1;
    }
    if (rc != AVERROR(EAGAIN) && rc != AVERROR_EOF) c->bad_packets += 1;
    return 0;
}

static int32_t wait_while_paused(BymEngine *e, DecodeCtx *c) {
    if (!atomic_load(&e->paused)) return 0;
    set_state(e, BYM_PAUSED);
    bym_sink_hold(e->sink, 1);
    publish_heard(e, c, c->end_ms - bym_sink_latency_ms(e->sink));
    pthread_mutex_lock(&e->mu);
    while (atomic_load(&e->paused) && !is_aborted(e)) {
        pthread_cond_wait(&e->cv, &e->mu);
    }
    pthread_mutex_unlock(&e->mu);
    if (is_aborted(e)) return 1;
    if (has_seek(e)) bym_sink_flush(e->sink);
    else bym_sink_hold(e->sink, 0);
    set_state(e, BYM_PLAYING);
    return 0;
}

static int64_t take_seek(BymEngine *e) {
    pthread_mutex_lock(&e->mu);
    int64_t target = is_aborted(e) ? -1 : atomic_exchange(&e->seek_ms, -1);
    pthread_mutex_unlock(&e->mu);
    return target;
}

static void clear_pb_error(AVFormatContext *fmt) {
    if (!fmt || !fmt->pb) return;
    fmt->pb->error = 0;
    fmt->pb->eof_reached = 0;
}

static void return_to_tail(BymEngine *e) {
    if (!e->tail) return;
    DecodeCtx *early = e->cur;
    pthread_mutex_lock(&e->mu);
    e->cur = e->tail;
    if (e->next_track == early->track) e->has_next_job = 1;
    pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
    e->tail = NULL;
    free_source(early);
}

static void handle_seek(BymEngine *e) {
    int64_t target = take_seek(e);
    if (target < 0) return;
    return_to_tail(e);
    DecodeCtx *c = e->cur;
    bym_sink_flush(e->sink);
    clear_pb_error(c->fmt);
    AVStream *st = c->fmt->streams[c->stream_idx];
    int64_t ts = av_rescale_q(target, (AVRational){1, 1000}, st->time_base);
    if (av_seek_frame(c->fmt, c->stream_idx, ts, AVSEEK_FLAG_BACKWARD) >= 0) {
        avcodec_flush_buffers(c->dec);
        swr_init(c->swr);
        c->skip_to_ms = target;
        c->end_ms = target;
        c->heard_ms = target;
    }
}

static int32_t has_read_error(DecodeCtx *c) {
    return c->fmt->pb && c->fmt->pb->error < 0 && c->fmt->pb->error != AVERROR_EOF;
}

static int32_t end_reason(DecodeCtx *c, int rc) {
    if (has_read_error(c)) return BYM_CUT_OFF;
    if (rc == AVERROR_INVALIDDATA) return BYM_BROKEN;
    if (rc != AVERROR_EOF) return BYM_CUT_OFF;
    return c->bad_packets > 0 && !c->has_decoded ? BYM_BROKEN : BYM_AT_END;
}

static int32_t decode_packet(BymEngine *e, DecodeCtx *c) {
    if (avcodec_send_packet(c->dec, c->pkt) < 0) c->bad_packets += 1;
    else if (drain_frames(e, c) < 0) return -1;
    return c->bad_packets >= BYM_BAD_PACKETS ? BYM_BROKEN : 0;
}

static int32_t step_packet(BymEngine *e, DecodeCtx *c) {
    int rc = av_read_frame(c->fmt, c->pkt);
    if (rc < 0) return end_reason(c, rc);
    int32_t res = c->pkt->stream_index == c->stream_idx ? decode_packet(e, c) : 0;
    av_packet_unref(c->pkt);
    return res;
}

static int32_t drain_resampler(BymEngine *e, DecodeCtx *c) {
    uint8_t *out_planes[1] = { (uint8_t *)c->pcm };
    int32_t frames = 0;
    while (!has_seek(e) && (frames = swr_convert(c->swr, out_planes, BYM_PCM_SAMPLES, NULL, 0)) > 0) {
        if (write_pcm(e, c, frames) < 0) return -1;
    }
    return 0;
}

static int32_t write_last_frames(BymEngine *e, DecodeCtx *c) {
    avcodec_send_packet(c->dec, NULL);
    return drain_frames(e, c) < 0 ? -1 : drain_resampler(e, c);
}

static int32_t take_next(BymEngine *e) {
    pthread_mutex_lock(&e->mu);
    int32_t ready = e->next_ready && !e->tail && !is_sink_interrupted(e);
    if (ready) {
        atomic_store(&e->next->ahead, 0);
        e->tail = e->cur;
        e->cur = e->next;
        e->next = NULL;
        e->next_ready = 0;
    }
    pthread_mutex_unlock(&e->mu);
    return ready;
}

static int32_t play_out(BymEngine *e, int32_t done) {
    bym_sink_drain(e->sink);
    if (!is_aborted(e)) publish_heard(e, e->cur, e->cur->end_ms);
    return has_seek(e) ? BYM_GO_ON : done;
}

static void finish_track(BymEngine *e, int32_t done) {
    if (is_aborted(e)) bym_sink_flush(e->sink);
    else if (done == BYM_AT_END) set_state(e, BYM_ENDED);
    else if (done == BYM_CUT_OFF) record_error(e, BYM_FAILURE_NETWORK, "stream interrupted");
    else if (done == BYM_BROKEN) record_error(e, BYM_FAILURE_DECODE, "audio could not be decoded");
}

static int32_t decode_loop(BymEngine *e) {
    int32_t done = 0;
    while (!done && !is_aborted(e)) {
        if (wait_while_paused(e, e->cur)) break;
        handle_seek(e);
        done = step_packet(e, e->cur);
        if (done > 0 && has_seek(e)) done = 0;
    }
    return done;
}

static int32_t goes_on(BymEngine *e, int32_t done) {
    return has_seek(e) || (done == BYM_AT_END && take_next(e));
}

static int32_t play_once(BymEngine *e) {
    int32_t done = decode_loop(e);
    if (done <= 0 || is_aborted(e)) return done;
    if (write_last_frames(e, e->cur) < 0) return -1;
    return goes_on(e, done) ? BYM_GO_ON : play_out(e, done);
}

static int32_t play_track(BymEngine *e) {
    int32_t done = play_once(e);
    while (done == BYM_GO_ON && !is_aborted(e)) done = play_once(e);
    return done;
}

static void mark_idle(BymEngine *e) {
    pthread_mutex_lock(&e->mu);
    e->busy = 0;
    if (!e->has_job && is_aborted(e)) bump_state(e, BYM_STOPPED);
    else pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
}

static void set_current(BymEngine *e, DecodeCtx *c) {
    pthread_mutex_lock(&e->mu);
    e->cur = c;
    pthread_mutex_unlock(&e->mu);
}

static void close_track(BymEngine *e) {
    DecodeCtx *last = e->cur;
    atomic_store(&e->opened, 0);
    set_current(e, NULL);
    free_source(last);
    free_source(e->tail);
    e->tail = NULL;
}

static void run_track(BymEngine *e, const char *url, const char *ua) {
    atomic_store(&e->opened, 0);
    DecodeCtx *c = new_source(e, 0, 0);
    set_current(e, c);
    int32_t failure = c ? open_source(c, url, ua) : BYM_FAILURE_DECODE;
    if (failure != BYM_FAILURE_NONE) {
        record_error(e, failure, "ffmpeg open failed");
    } else if (open_output(e, c) == 0) {
        atomic_store(&e->opened, 1);
        atomic_store(&e->dur_ms, duration_ms(c));
        set_state(e, BYM_PLAYING);
        finish_track(e, play_track(e));
    }
    close_track(e);
    mark_idle(e);
}

static int32_t take_job(BymEngine *e, char *url, char *ua) {
    pthread_mutex_lock(&e->mu);
    while (!e->has_job && !atomic_load(&e->quit_req)) {
        pthread_cond_wait(&e->cv, &e->mu);
    }
    if (atomic_load(&e->quit_req)) {
        pthread_mutex_unlock(&e->mu);
        return 0;
    }
    copy_cstr(url, BYM_URL_CAP, e->url);
    copy_cstr(ua, BYM_UA_CAP, e->user_agent);
    e->has_job = 0;
    e->busy = 1;
    atomic_store(&e->stop_req, 0);
    pthread_mutex_unlock(&e->mu);
    return 1;
}

#ifdef __linux__
#define BYM_AUDIO_NICE (-11)

typedef struct {
    void *(*get_priv)(int, void *);
    void (*set_exit)(void *, uint32_t);
    void *(*send_block)(void *, void *, int, void *);
    void (*conn_close)(void *);
    void (*conn_unref)(void *);
    void *(*new_call)(const char *, const char *, const char *, const char *);
    uint32_t (*append)(void *, int, ...);
    void (*msg_unref)(void *);
} BymDbusApi;

typedef struct {
    const char *name;
    size_t off;
} BymDbusSym;

static pthread_once_t g_dbus_once = PTHREAD_ONCE_INIT;
static BymDbusApi g_dbus;
static int g_dbus_ok;

static void load_dbus_api(void) {
    static const BymDbusSym syms[] = {
        { "dbus_bus_get_private", offsetof(BymDbusApi, get_priv) },
        { "dbus_connection_set_exit_on_disconnect", offsetof(BymDbusApi, set_exit) },
        { "dbus_connection_send_with_reply_and_block", offsetof(BymDbusApi, send_block) },
        { "dbus_connection_close", offsetof(BymDbusApi, conn_close) },
        { "dbus_connection_unref", offsetof(BymDbusApi, conn_unref) },
        { "dbus_message_new_method_call", offsetof(BymDbusApi, new_call) },
        { "dbus_message_append_args", offsetof(BymDbusApi, append) },
        { "dbus_message_unref", offsetof(BymDbusApi, msg_unref) },
    };
    void *lib = dlopen("libdbus-1.so.3", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return;
    BymDbusApi tmp;
    memset(&tmp, 0, sizeof(tmp));
    for (size_t i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
        void *sym = dlsym(lib, syms[i].name);
        if (!sym) {
            dlclose(lib);
            return;
        }
        memcpy((uint8_t *)&tmp + syms[i].off, &sym, sizeof(sym));
    }
    g_dbus = tmp;
    g_dbus_ok = 1;
}

static uint64_t linux_tid(void) {
    char buf[64];
    ssize_t n = readlink("/proc/thread-self", buf, sizeof(buf) - 1);
    if (n <= 0) return 0;
    buf[n] = '\0';
    const char *slash = strrchr(buf, '/');
    return slash ? (uint64_t)strtoull(slash + 1, NULL, 10) : 0;
}

static void rtkit_send(void *conn, uint64_t tid, int32_t nice_val) {
    void *msg = g_dbus.new_call("org.freedesktop.RealtimeKit1", "/org/freedesktop/RealtimeKit1",
                                "org.freedesktop.RealtimeKit1", "MakeThreadHighPriority");
    if (!msg) return;
    if (g_dbus.append(msg, (int)'t', &tid, (int)'i', &nice_val, 0)) {
        void *reply = g_dbus.send_block(conn, msg, 250, NULL);
        if (reply) g_dbus.msg_unref(reply);
    }
    g_dbus.msg_unref(msg);
}

static void rtkit_raise(void) {
    pthread_once(&g_dbus_once, load_dbus_api);
    uint64_t tid = g_dbus_ok ? linux_tid() : 0;
    if (!tid) return;
    void *conn = g_dbus.get_priv(1, NULL);
    if (!conn) return;
    g_dbus.set_exit(conn, 0);
    rtkit_send(conn, tid, BYM_AUDIO_NICE);
    g_dbus.conn_close(conn);
    g_dbus.conn_unref(conn);
}
#endif

static void raise_priority(void) {
#ifdef __APPLE__
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#elif defined(__linux__)
    if (setpriority(PRIO_PROCESS, 0, BYM_AUDIO_NICE) == 0) return;
    rtkit_raise();
#endif
}

static void *worker_main(void *arg) {
    BymEngine *e = (BymEngine *)arg;
    raise_priority();
    char url[BYM_URL_CAP];
    char ua[BYM_UA_CAP];
    while (take_job(e, url, ua)) {
        run_track(e, url, ua);
    }
    close_sink(e);
    return NULL;
}

static int32_t has_dropped_next(BymEngine *e) {
    return e->next && atomic_load(&e->next->dropped);
}

static int32_t await_next_job(BymEngine *e) {
    pthread_mutex_lock(&e->mu);
    while (!atomic_load(&e->quit_req) && !e->has_next_job && !has_dropped_next(e)) {
        pthread_cond_wait(&e->cv, &e->mu);
    }
    pthread_mutex_unlock(&e->mu);
    return !atomic_load(&e->quit_req);
}

static DecodeCtx *take_dropped(BymEngine *e) {
    pthread_mutex_lock(&e->mu);
    DecodeCtx *c = has_dropped_next(e) ? e->next : NULL;
    if (c) e->next = NULL;
    pthread_mutex_unlock(&e->mu);
    return c;
}

static DecodeCtx *claim_next(BymEngine *e, char *url, char *ua) {
    pthread_mutex_lock(&e->mu);
    if (e->has_next_job && !e->next) {
        e->next = new_source(e, e->next_track, 1);
        copy_cstr(url, BYM_URL_CAP, e->next_url);
        copy_cstr(ua, BYM_UA_CAP, e->next_agent);
        e->has_next_job = 0;
    }
    DecodeCtx *c = e->next;
    pthread_mutex_unlock(&e->mu);
    return c;
}

static void settle_next(BymEngine *e, DecodeCtx *c, int32_t failure) {
    pthread_mutex_lock(&e->mu);
    if (failure != BYM_FAILURE_NONE) atomic_store(&c->dropped, 1);
    e->next_ready = !atomic_load(&c->dropped);
    pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
}

static void *prepare_main(void *arg) {
    BymEngine *e = (BymEngine *)arg;
    char url[BYM_URL_CAP];
    char ua[BYM_UA_CAP];
    while (await_next_job(e)) {
        free_source(take_dropped(e));
        DecodeCtx *c = claim_next(e, url, ua);
        if (c) settle_next(e, c, open_source(c, url, ua));
    }
    return NULL;
}

static int32_t start_threads(BymEngine *e) {
    if (pthread_create(&e->thread, NULL, worker_main, e) != 0) return -1;
    if (pthread_create(&e->preparer, NULL, prepare_main, e) == 0) return 0;
    pthread_mutex_lock(&e->mu);
    atomic_store(&e->quit_req, 1);
    pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
    pthread_join(e->thread, NULL);
    return -1;
}

BymEngine *bym_create(int32_t null_output) {
    av_log_set_level(AV_LOG_QUIET);
    avformat_network_init();
    BymEngine *e = (BymEngine *)calloc(1, sizeof(BymEngine));
    if (!e) return NULL;
    pthread_mutex_init(&e->mu, NULL);
    pthread_cond_init(&e->cv, NULL);
    pthread_rwlock_init(&e->sink_rw, NULL);
    e->null_output = null_output;
    atomic_init(&e->state, BYM_STOPPED);
    atomic_init(&e->failure, BYM_FAILURE_NONE);
    atomic_init(&e->paused, 0);
    atomic_init(&e->stop_req, 0);
    atomic_init(&e->quit_req, 0);
    atomic_init(&e->unwatched, 0);
    atomic_init(&e->opened, 0);
    atomic_init(&e->volume_pct, 80);
    atomic_init(&e->muted, 0);
    atomic_init(&e->pos_ms, 0);
    atomic_init(&e->dur_ms, 0);
    atomic_init(&e->seek_ms, -1);
    atomic_init(&e->frames_decoded, 0);
    atomic_init(&e->state_seq, 0);
    if (!null_output) bym_sink_warm();
    if (start_threads(e) < 0) {
        pthread_rwlock_destroy(&e->sink_rw);
        free(e);
        return NULL;
    }
    return e;
}

void bym_destroy(BymEngine *e) {
    if (!e) return;
    atomic_store(&e->quit_req, 1);
    atomic_store(&e->stop_req, 1);
    pthread_mutex_lock(&e->mu);
    poke_source(e->cur);
    drop_next(e);
    pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
    wake_sink(e);
    pthread_join(e->thread, NULL);
    pthread_join(e->preparer, NULL);
    free_source(e->next);
    pthread_rwlock_destroy(&e->sink_rw);
    pthread_cond_destroy(&e->cv);
    pthread_mutex_destroy(&e->mu);
    free(e);
}

int32_t bym_load(BymEngine *e, const char *url, const char *user_agent) {
    if (!e || !url || !url[0]) return -1;
    pthread_mutex_lock(&e->mu);
    atomic_store(&e->stop_req, 1);
    atomic_store(&e->paused, 0);
    atomic_store(&e->seek_ms, -1);
    atomic_store(&e->pos_ms, 0);
    atomic_store(&e->dur_ms, 0);
    copy_cstr(e->url, BYM_URL_CAP, url);
    copy_cstr(e->user_agent, BYM_UA_CAP, user_agent);
    e->has_job = 1;
    e->track = 0;
    drop_next(e);
    e->generation += 1;
    atomic_store(&e->failure, BYM_FAILURE_NONE);
    bump_state(e, BYM_LOADING);
    poke_source(e->cur);
    pthread_mutex_unlock(&e->mu);
    wake_sink(e);
    return 0;
}

static void sync_pause_state(BymEngine *e, int32_t flag) {
    int32_t cur = atomic_load(&e->state);
    if (flag && cur == BYM_PLAYING) bump_state(e, BYM_PAUSED);
    else if (!flag && cur == BYM_PAUSED) bump_state(e, BYM_PLAYING);
    else pthread_cond_broadcast(&e->cv);
}

void bym_set_paused(BymEngine *e, int32_t paused) {
    if (!e) return;
    int32_t flag = paused != 0;
    atomic_store(&e->paused, flag);
    if (flag || !has_seek(e)) hold_sink(e, flag);
    pthread_mutex_lock(&e->mu);
    sync_pause_state(e, flag);
    pthread_mutex_unlock(&e->mu);
}

void bym_stop(BymEngine *e) {
    if (!e) return;
    pthread_mutex_lock(&e->mu);
    atomic_store(&e->stop_req, 1);
    atomic_store(&e->paused, 0);
    e->has_job = 0;
    drop_next(e);
    atomic_store(&e->failure, BYM_FAILURE_NONE);
    if (!e->busy) bump_state(e, BYM_STOPPED);
    else pthread_cond_broadcast(&e->cv);
    poke_source(e->cur);
    pthread_mutex_unlock(&e->mu);
    wake_sink(e);
}

void bym_prepare(BymEngine *e, uint64_t track, const char *url, const char *user_agent) {
    if (!e || !url) return;
    pthread_mutex_lock(&e->mu);
    drop_next(e);
    e->next_track = track;
    copy_cstr(e->next_url, BYM_URL_CAP, url);
    copy_cstr(e->next_agent, BYM_UA_CAP, user_agent);
    e->has_next_job = url[0] != '\0';
    pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
}

static void request_seek(BymEngine *e, int64_t target_ms) {
    atomic_store(&e->seek_ms, target_ms);
    atomic_store(&e->pos_ms, target_ms);
    poke_source(e->cur);
    if (!atomic_load(&e->paused)) pthread_cond_broadcast(&e->cv);
}

void bym_seek_ms(BymEngine *e, uint64_t track, int64_t target_ms) {
    if (!e || target_ms < 0) return;
    pthread_mutex_lock(&e->mu);
    if (track == e->track) request_seek(e, target_ms);
    pthread_mutex_unlock(&e->mu);
    wake_sink(e);
}

void bym_set_volume(BymEngine *e, int32_t volume_pct, int32_t muted) {
    if (!e) return;
    int32_t clamped = volume_pct < 0 ? 0 : (volume_pct > 100 ? 100 : volume_pct);
    atomic_store(&e->volume_pct, clamped);
    atomic_store(&e->muted, muted ? 1 : 0);
}

void bym_snapshot(BymEngine *e, int64_t *out) {
    pthread_mutex_lock(&e->mu);
    out[BYM_SNAP_STATE] = atomic_load(&e->state);
    out[BYM_SNAP_FAILURE] = atomic_load(&e->failure);
    out[BYM_SNAP_POS] = atomic_load(&e->pos_ms);
    out[BYM_SNAP_DUR] = atomic_load(&e->dur_ms);
    out[BYM_SNAP_FRAMES] = (int64_t)atomic_load(&e->frames_decoded);
    out[BYM_SNAP_TRACK] = (int64_t)e->track;
    pthread_mutex_unlock(&e->mu);
}

uint64_t bym_state_seq(BymEngine *e) {
    return e ? atomic_load(&e->state_seq) : 0;
}

static int32_t watch_stopped(BymEngine *e) {
    return atomic_load(&e->quit_req) || atomic_load(&e->unwatched);
}

void bym_unwatch(BymEngine *e) {
    if (!e) return;
    pthread_mutex_lock(&e->mu);
    atomic_store(&e->unwatched, 1);
    pthread_cond_broadcast(&e->cv);
    pthread_mutex_unlock(&e->mu);
}

uint64_t bym_wait_change(BymEngine *e, uint64_t seen_seq) {
    if (!e) return 0;
    pthread_mutex_lock(&e->mu);
    while (atomic_load(&e->state_seq) == seen_seq && !watch_stopped(e)) {
        pthread_cond_wait(&e->cv, &e->mu);
    }
    uint64_t next = watch_stopped(e) ? 0 : atomic_load(&e->state_seq);
    pthread_mutex_unlock(&e->mu);
    return next;
}

int32_t bym_wait_done(BymEngine *e) {
    if (!e) return BYM_STOPPED;
    pthread_mutex_lock(&e->mu);
    while ((e->has_job || e->busy) && !atomic_load(&e->quit_req)) {
        pthread_cond_wait(&e->cv, &e->mu);
    }
    pthread_mutex_unlock(&e->mu);
    return atomic_load(&e->state);
}

int32_t bym_last_error(BymEngine *e, uint8_t *buf, int32_t cap) {
    if (!e || !buf || cap <= 0) return 0;
    pthread_mutex_lock(&e->mu);
    size_t n = strlen(e->err_msg);
    if (n >= (size_t)cap) n = (size_t)cap - 1;
    memcpy(buf, e->err_msg, n);
    buf[n] = '\0';
    pthread_mutex_unlock(&e->mu);
    return (int32_t)n;
}

uint64_t bym_rss_kb(void) {
#ifdef __APPLE__
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS) {
        return (uint64_t)(info.resident_size / 1024u);
    }
    return 0;
#else
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    unsigned long size = 0;
    unsigned long resident = 0;
    int ok = fscanf(f, "%lu %lu", &size, &resident);
    fclose(f);
    return ok == 2 ? (uint64_t)resident * 4u : 0;
#endif
}
