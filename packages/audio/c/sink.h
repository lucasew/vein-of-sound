#ifndef VEIN_SINK_H
#define VEIN_SINK_H

#include <stdint.h>

typedef struct BymSink BymSink;

typedef struct {
    int (*callback)(void *opaque);
    void *opaque;
} BymStop;

BymSink *bym_sink_open(int32_t sample_rate, BymStop stop, char *err_buf, int32_t err_cap);
void bym_sink_warm(void);
int32_t bym_sink_write(BymSink *sink, const float *pcm, int32_t frames, char *err_buf, int32_t err_cap);
int64_t bym_sink_latency_ms(BymSink *sink);
void bym_sink_hold(BymSink *sink, int32_t on);
void bym_sink_wake(BymSink *sink);
void bym_sink_drain(BymSink *sink);
void bym_sink_flush(BymSink *sink);
void bym_sink_close(BymSink *sink);

#endif
