#ifndef SAUTI_FLAC_SUBFRAME_H
#define SAUTI_FLAC_SUBFRAME_H
#include <stdint.h>
#include <stddef.h>

typedef struct {
    const uint8_t *data;
    size_t bytes, bit;
    int error;
} SautiFlacBits;

enum { FLAC_SHORT = -1, FLAC_INVALID = -2 };
int sauti_flac_restore(int64_t *pcm, unsigned count, const int32_t *coeff,
                       unsigned order, unsigned shift, unsigned width);
int sauti_flac_subframe(SautiFlacBits *bits, int64_t *pcm, unsigned count, unsigned width);
#endif
