#define _POSIX_C_SOURCE 200809L

#include "chunk_io.h"
#include "deadline.h"

#include <errno.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BYM_CHUNK_BYTES 1048576
#define BYM_KEEP_BYTES 4194304
#define BYM_KEEP_UNKNOWN 4194304
#define BYM_HEAD_BYTES 65536
#define BYM_EARLY_READ 262144
#define BYM_AHEAD_EARLY 524288
#define BYM_AHEAD_STEADY 2097152
#define BYM_PIECE_BYTES 16384
#define BYM_IO_BUF 32768
#define BYM_IO_URL_CAP 4096
#define BYM_IO_UA_CAP 512
#define BYM_FETCH_TRIES 5
#define BYM_RETRY_MS 250
#define BYM_BACKOFF_STEPS 4
#define BYM_WAIT_MS 100
#define BYM_SILENCE_US 10000000
#define BYM_STARTUP_BYTES 65536
#define BYM_REFILL_BYTES 65536
#define BYM_REFILL_MAX 262144

struct BymChunkIo {
    char url[BYM_IO_URL_CAP];
    char ua[BYM_IO_UA_CAP];
    AVIOContext *avio;
    AVIOInterruptCB stop;
    pthread_mutex_t mu;
    pthread_cond_t cv;
    uint8_t *ring;
    uint8_t head[BYM_HEAD_BYTES];
    int64_t head_len;
    int64_t cap;
    int64_t low_pos;
    int64_t read_pos;
    int64_t write_pos;
    int64_t total;
    int64_t jump_pos;
    int64_t refill;
    int64_t wanted;
    int32_t status;
    int32_t running;
    int32_t orphan;
    atomic_int quit;
    atomic_int epoch;
};

typedef struct {
    BymChunkIo *io;
    AVIOContext *seg;
    int64_t pos;
    int64_t seg_end;
    int32_t epoch;
    int32_t failures;
} Fetch;

int32_t bym_needs_chunk_io(const char *url) {
    return (url && strstr(url, "googlevideo.com") != NULL) ? 1 : 0;
}

static int64_t min64(int64_t a, int64_t b) {
    return a < b ? a : b;
}

static int is_stale(void *opaque) {
    Fetch *f = (Fetch *)opaque;
    return atomic_load(&f->io->quit) || atomic_load(&f->io->epoch) != f->epoch;
}

static AVDictionary *chunk_opts(BymChunkIo *r, int64_t pos, int64_t end) {
    AVDictionary *opts = NULL;
    av_dict_set_int(&opts, "offset", pos, 0);
#if LIBAVFORMAT_VERSION_MAJOR >= 62
    (void)end;
    av_dict_set(&opts, "multiple_requests", "1", 0);
    av_dict_set(&opts, "seekable", "1", 0);
    av_dict_set_int(&opts, "request_size", BYM_CHUNK_BYTES, 0);
#else
    av_dict_set_int(&opts, "end_offset", end, 0);
    av_dict_set(&opts, "seekable", "0", 0);
#endif
    av_dict_set(&opts, "icy", "0", 0);
    av_dict_set_int(&opts, "rw_timeout", BYM_SILENCE_US, 0);
    if (r->ua[0]) av_dict_set(&opts, "user_agent", r->ua, 0);
#ifdef __linux__
    av_dict_set(&opts, "ca_file", "/etc/ssl/certs/ca-certificates.crt", 0);
#endif
    return opts;
}

static int64_t seg_limit(BymChunkIo *r, int64_t pos) {
#if LIBAVFORMAT_VERSION_MAJOR >= 62
    (void)pos;
    return r->total > 0 ? r->total : INT64_MAX;
#else
    int64_t end = pos + BYM_CHUNK_BYTES;
    return r->total > 0 ? min64(end, r->total) : end;
#endif
}

static int open_seg(Fetch *f) {
    BymChunkIo *r = f->io;
    avio_closep(&f->seg);
    int64_t end = seg_limit(r, f->pos);
    AVDictionary *opts = chunk_opts(r, f->pos, end);
    AVIOInterruptCB stale = { is_stale, f };
    int rc = avio_open2(&f->seg, r->url, AVIO_FLAG_READ, &stale, &opts);
    av_dict_free(&opts);
    f->seg_end = end;
    return rc;
}

static void reposition_seg(Fetch *f) {
#if LIBAVFORMAT_VERSION_MAJOR >= 62
    if (f->seg && avio_seek(f->seg, f->pos, SEEK_SET) == f->pos) return;
#endif
    avio_closep(&f->seg);
}

static int ready_seg(Fetch *f) {
    if (f->io->total > 0 && f->pos >= f->io->total) return AVERROR_EOF;
    if (f->seg && f->pos < f->seg_end) return 0;
    return open_seg(f);
}

static int read_seg(Fetch *f, uint8_t *piece) {
    int rc = ready_seg(f);
    if (rc < 0) return rc;
    int n = avio_read_partial(f->seg, piece, (int)min64(BYM_PIECE_BYTES, f->seg_end - f->pos));
    return n == 0 ? AVERROR_EOF : n;
}

static void ring_put(BymChunkIo *r, const uint8_t *src, int32_t n) {
    int32_t at = (int32_t)(r->write_pos % r->cap);
    int32_t first = (int32_t)min64(n, r->cap - at);
    memcpy(r->ring + at, src, (size_t)first);
    memcpy(r->ring, src + first, (size_t)(n - first));
    r->write_pos += n;
    if (r->write_pos - r->cap > r->low_pos) r->low_pos = r->write_pos - r->cap;
}

static void ring_take(BymChunkIo *r, uint8_t *dst, int32_t n) {
    int32_t at = (int32_t)(r->read_pos % r->cap);
    int32_t first = (int32_t)min64(n, r->cap - at);
    memcpy(dst, r->ring + at, (size_t)first);
    memcpy(dst + first, r->ring, (size_t)(n - first));
    r->read_pos += n;
}

static void cache_head(BymChunkIo *r, int64_t start, const uint8_t *src, int32_t n) {
    if (start >= BYM_HEAD_BYTES || start > r->head_len) return;
    int64_t take = min64(n, BYM_HEAD_BYTES - start);
    memcpy(r->head + start, src, (size_t)take);
    if (start + take > r->head_len) r->head_len = start + take;
}

static void keep_piece(Fetch *f, const uint8_t *piece, int32_t n) {
    BymChunkIo *r = f->io;
    pthread_mutex_lock(&r->mu);
    if (!is_stale(f)) {
        cache_head(r, r->write_pos, piece, n);
        ring_put(r, piece, n);
        f->pos += n;
        f->failures = 0;
        pthread_cond_broadcast(&r->cv);
    }
    pthread_mutex_unlock(&r->mu);
}

static int64_t buffered(BymChunkIo *r) {
    return r->write_pos - r->read_pos;
}

static int32_t early_eof(Fetch *f, int rc) {
    return rc == AVERROR_EOF && f->io->total > 0 && f->pos < f->io->total;
}

static int32_t is_final(Fetch *f, int rc) {
    if (rc == AVERROR_HTTP_FORBIDDEN || rc == AVERROR_HTTP_NOT_FOUND) return 1;
    if (rc == AVERROR_EOF && !early_eof(f, rc)) return 1;
    return f->failures >= BYM_FETCH_TRIES && buffered(f->io) < f->io->wanted;
}

static void back_off(Fetch *f) {
    int64_t step = min64(f->failures, BYM_BACKOFF_STEPS);
    struct timespec at = bym_deadline((int64_t)BYM_RETRY_MS << step);
    while (!is_stale(f) && pthread_cond_timedwait(&f->io->cv, &f->io->mu, &at) == 0) {}
    f->failures += 1;
}

static void handle_failure(Fetch *f, int rc) {
    BymChunkIo *r = f->io;
    avio_closep(&f->seg);
    pthread_mutex_lock(&r->mu);
    if (is_stale(f)) {
        pthread_mutex_unlock(&r->mu);
        return;
    }
    if (is_final(f, rc)) {
        r->status = early_eof(f, rc) ? AVERROR(EIO) : rc;
        pthread_cond_broadcast(&r->cv);
    } else {
        back_off(f);
    }
    pthread_mutex_unlock(&r->mu);
}

static int64_t ahead_limit(BymChunkIo *r) {
    int64_t cap = r->cap == r->total ? r->cap : r->cap * 3 / 4;
    int64_t lim = r->read_pos < BYM_EARLY_READ ? BYM_AHEAD_EARLY : BYM_AHEAD_STEADY;
    return min64(cap, lim);
}

static int32_t is_idle(BymChunkIo *r) {
    return r->status != 0 || buffered(r) >= ahead_limit(r);
}

static int32_t wait_for_room(Fetch *f) {
    BymChunkIo *r = f->io;
    pthread_mutex_lock(&r->mu);
    while (!is_stale(f) && is_idle(r)) pthread_cond_wait(&r->cv, &r->mu);
    int32_t moved = atomic_load(&r->epoch) != f->epoch;
    if (moved) {
        f->epoch = atomic_load(&r->epoch);
        f->pos = r->write_pos;
        f->failures = 0;
    }
    pthread_mutex_unlock(&r->mu);
    if (moved) reposition_seg(f);
    return !atomic_load(&r->quit);
}

static void free_chunk_io(BymChunkIo *r) {
    pthread_cond_destroy(&r->cv);
    pthread_mutex_destroy(&r->mu);
    free(r->ring);
    free(r);
}

static void finish_fetch(BymChunkIo *r) {
    pthread_mutex_lock(&r->mu);
    r->running = 0;
    int32_t orphan = r->orphan;
    pthread_cond_broadcast(&r->cv);
    pthread_mutex_unlock(&r->mu);
    if (orphan) free_chunk_io(r);
}

static void *fetch_main(void *arg) {
    Fetch f = { .io = (BymChunkIo *)arg };
    uint8_t piece[BYM_PIECE_BYTES];
    while (wait_for_room(&f)) {
        int n = read_seg(&f, piece);
        if (n > 0) keep_piece(&f, piece, n);
        else handle_failure(&f, n);
    }
    avio_closep(&f.seg);
    finish_fetch(f.io);
    return NULL;
}

static int32_t is_stopped(BymChunkIo *r) {
    return r->stop.callback && r->stop.callback(r->stop.opaque);
}

static int32_t is_filled(BymChunkIo *r, int64_t want) {
    if (r->status != 0 || buffered(r) >= want) return 1;
    return buffered(r) > 0 && r->total > 0 && r->write_pos >= r->total;
}

static int64_t bytes_wanted(BymChunkIo *r) {
    if (buffered(r) > 0 || r->read_pos - r->jump_pos < BYM_STARTUP_BYTES) return 1;
    int64_t want = r->refill;
    r->refill = min64(want * 2, BYM_REFILL_MAX);
    return want;
}

static void wait_for_data(BymChunkIo *r) {
    r->wanted = bytes_wanted(r);
    while (!is_filled(r, r->wanted) && !is_stopped(r)) {
        struct timespec at = bym_deadline(BYM_WAIT_MS);
        pthread_cond_timedwait(&r->cv, &r->mu, &at);
    }
    r->wanted = 1;
}

static int read_cb(void *opaque, uint8_t *buf, int size) {
    BymChunkIo *r = (BymChunkIo *)opaque;
    pthread_mutex_lock(&r->mu);
    wait_for_data(r);
    int32_t n = (int32_t)min64(size, r->write_pos - r->read_pos);
    int32_t status = r->status;
    if (n > 0) {
        ring_take(r, buf, n);
        pthread_cond_broadcast(&r->cv);
    }
    pthread_mutex_unlock(&r->mu);
    if (n > 0) return n;
    return status != 0 ? status : AVERROR_EXIT;
}

static int64_t resolve_seek_target(BymChunkIo *r, int64_t off, int whence) {
    if (whence == SEEK_SET) return off;
    if (whence == SEEK_CUR) return r->read_pos + off;
    if (whence == SEEK_END && r->total > 0) return r->total + off;
    return -1;
}

static void seed_from_head(BymChunkIo *r, int64_t next) {
    if (next >= r->head_len) return;
    ring_put(r, r->head + next, (int32_t)(r->head_len - next));
}

static void move_to(BymChunkIo *r, int64_t next) {
    pthread_mutex_lock(&r->mu);
    if (next < r->low_pos || next > r->write_pos) {
        r->low_pos = next;
        r->write_pos = next;
        r->jump_pos = next;
        r->status = 0;
        seed_from_head(r, next);
        atomic_fetch_add(&r->epoch, 1);
    }
    r->read_pos = next;
    pthread_cond_broadcast(&r->cv);
    pthread_mutex_unlock(&r->mu);
}

static int64_t seek_cb(void *opaque, int64_t off, int whence) {
    BymChunkIo *r = (BymChunkIo *)opaque;
    if (whence == AVSEEK_SIZE) return r->total > 0 ? r->total : -1;
    int64_t next = resolve_seek_target(r, off, whence);
    if (next < 0) return -1;
    move_to(r, next);
    return next;
}

static int64_t parse_clen(const char *url) {
    const char *p = strstr(url, "clen=");
    if (!p) return 0;
    return strtoll(p + 5, NULL, 10);
}

static BymChunkIo *alloc_chunk_io(const char *url, const char *ua, AVIOInterruptCB stop) {
    BymChunkIo *r = (BymChunkIo *)calloc(1, sizeof(BymChunkIo));
    if (!r) return NULL;
    pthread_mutex_init(&r->mu, NULL);
    pthread_cond_init(&r->cv, NULL);
    snprintf(r->url, BYM_IO_URL_CAP, "%s", url);
    if (ua) snprintf(r->ua, BYM_IO_UA_CAP, "%s", ua);
    r->total = parse_clen(url);
    r->stop = stop;
    r->refill = BYM_REFILL_BYTES;
    r->wanted = 1;
    r->cap = r->total > 0 ? min64(r->total, BYM_KEEP_BYTES) : BYM_KEEP_UNKNOWN;
    r->ring = (uint8_t *)malloc((size_t)r->cap);
    return r;
}

static int32_t start_fetch(BymChunkIo *r) {
    pthread_t thread;
    if (!r->ring) return -1;
    r->running = 1;
    if (pthread_create(&thread, NULL, fetch_main, r) == 0) return pthread_detach(thread);
    r->running = 0;
    return -1;
}

static AVIOContext *alloc_avio(BymChunkIo *r) {
    uint8_t *buf = (uint8_t *)av_malloc(BYM_IO_BUF);
    if (!buf) return NULL;
    AVIOContext *avio = avio_alloc_context(buf, BYM_IO_BUF, 0, r, read_cb, NULL, seek_cb);
    if (!avio) av_free(buf);
    return avio;
}

BymChunkIo *bym_chunk_io_open(const char *url, const char *ua, AVIOInterruptCB stop, AVFormatContext **out_fmt) {
    BymChunkIo *r = alloc_chunk_io(url, ua, stop);
    if (!r) return NULL;
    r->avio = alloc_avio(r);
    AVFormatContext *fmt = avformat_alloc_context();
    if (!r->avio || !fmt || start_fetch(r) < 0) {
        avformat_free_context(fmt);
        bym_chunk_io_close(r);
        return NULL;
    }
    fmt->pb = r->avio;
    fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
    *out_fmt = fmt;
    return r;
}

void bym_chunk_io_poke(BymChunkIo *r) {
    if (!r) return;
    pthread_mutex_lock(&r->mu);
    pthread_cond_broadcast(&r->cv);
    pthread_mutex_unlock(&r->mu);
}

int32_t bym_chunk_io_failed(BymChunkIo *r) {
    pthread_mutex_lock(&r->mu);
    int32_t failed = r->status != 0 && r->status != AVERROR_EOF;
    pthread_mutex_unlock(&r->mu);
    return failed;
}

static int32_t stop_fetch(BymChunkIo *r) {
    pthread_mutex_lock(&r->mu);
    atomic_store(&r->quit, 1);
    pthread_cond_broadcast(&r->cv);
    r->orphan = r->running;
    int32_t stopped = !r->running;
    pthread_mutex_unlock(&r->mu);
    return stopped;
}

void bym_chunk_io_close(BymChunkIo *r) {
    if (!r) return;
    if (r->avio) {
        av_freep(&r->avio->buffer);
        avio_context_free(&r->avio);
    }
    if (stop_fetch(r)) free_chunk_io(r);
}
