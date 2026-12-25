#ifndef SAUTI_FLAC_FRAME_H
#define SAUTI_FLAC_FRAME_H
#include "subframe.h"

typedef struct {
    unsigned rate, channels, depth, max_block;
    uint64_t total;
} SautiFlacFormat;

typedef struct {
    unsigned count, variable;
    uint64_t number;
    size_t bytes;
} SautiFlacFrame;

unsigned sauti_flac_crc(const uint8_t *p, size_t n, unsigned bits, unsigned poly);
int sauti_flac_stereo(int64_t *a, int64_t *z, unsigned count, unsigned layout, unsigned depth);

/* Caller supplies channels * max_block signed samples, one plane per channel.
 * A negative result invalidates the workspace. */
int sauti_flac_frame(const uint8_t *src, size_t len, const SautiFlacFormat *fmt,
                     int64_t *planes, SautiFlacFrame *frame);
#endif
