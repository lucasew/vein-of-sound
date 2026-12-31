#ifndef VEIN_CHUNK_IO_H
#define VEIN_CHUNK_IO_H

#include <libavformat/avformat.h>
#include <stdint.h>

typedef struct BymChunkIo BymChunkIo;

int32_t bym_needs_chunk_io(const char *url);
BymChunkIo *bym_chunk_io_open(const char *url, const char *ua, AVIOInterruptCB stop, AVFormatContext **out_fmt);
void bym_chunk_io_poke(BymChunkIo *io);
int32_t bym_chunk_io_failed(BymChunkIo *io);
void bym_chunk_io_close(BymChunkIo *io);

#endif
