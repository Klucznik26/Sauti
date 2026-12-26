#ifndef ATARI8_RMT_TRANSPORT_H
#define ATARI8_RMT_TRANSPORT_H
#include <stdint.h>
/* Private bridge for the SDL player. The caller owns an RMT codec state. */
int atari8_rmt_codec_seek_interruptible(void *state, uint64_t frame,
    int (*cancel)(void *), void *user);
#endif
