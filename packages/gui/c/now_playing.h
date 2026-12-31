#ifndef VEIN_NOW_PLAYING_H
#define VEIN_NOW_PLAYING_H

#include <stddef.h>
#include <stdint.h>

enum { BYM_NOW_STOPPED, BYM_NOW_WAITING, BYM_NOW_PLAYING, BYM_NOW_PAUSED };
enum { BYM_CAN_PLAY = 1, BYM_CAN_NEXT = 2, BYM_CAN_PREV = 4, BYM_CAN_SEEK = 8 };
enum { BYM_ORDER_NONE, BYM_ORDER_PLAY, BYM_ORDER_PAUSE, BYM_ORDER_TOGGLE, BYM_ORDER_NEXT, BYM_ORDER_PREV, BYM_ORDER_SEEK, BYM_ORDER_QUIT };

typedef struct {
    uint64_t pos_ms;
    uint64_t dur_ms;
    uint32_t state;
    uint32_t allows;
} BymNowFacts;

typedef struct {
    uint64_t pos_ms;
    uint32_t kind;
    uint32_t spare;
} BymNowOrder;

int32_t bym_now_open(int32_t wake_fd);
void bym_now_close(void);
void bym_now_show(const uint8_t *title, size_t title_len, const uint8_t *artist, size_t artist_len,
                  const uint8_t *album, size_t album_len, const BymNowFacts *facts);
void bym_now_art(const uint8_t *rgba, size_t len, uint32_t side);
int32_t bym_now_take(BymNowOrder *out);

#endif
