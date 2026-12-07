#ifndef ATARI8_LZSS16_H
#define ATARI8_LZSS16_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    ATARI8_LZSS16_OK = 0,
    ATARI8_LZSS16_BAD_FORMAT,
    ATARI8_LZSS16_LIMIT,
    ATARI8_LZSS16_EOF
} Atari8Lzss16Result;

/* Explicit current lzss-sap -6 profile: 9 registers, initial literals,
 * 8-bit positions and lengths, minimum match 1. No format autodetection.
 * Input is borrowed and immutable. No allocation, CPU execution or audio
 * timing here; the caller supplies the PAL/NTSC/frame-rate policy.
 * Old -x, custom profiles and ambiguous tails without a terminating literal
 * (-e) are outside this API. A finite, nonzero frame limit is mandatory. */
typedef struct {
    const uint8_t *data;
    size_t size, offset;
    uint64_t frames, frame_limit;
    uint8_t history[9][256], values[9], source[9];
    uint16_t remaining[9], history_size;
    uint8_t skip, flags, flag_mask, cursor;
    Atari8Lzss16Result terminal;
} Atari8Lzss16;

/* Successful open is required before next. Failed open leaves state unchanged;
 * failed next leaves output unchanged.
 * next returns one frame in AUDF1,AUDC1,...,AUDCTL order. EOF is sticky.
 * With no length/checksum in the format, not every truncation is detectable. */
Atari8Lzss16Result atari8_lzss16_open(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit);
Atari8Lzss16Result atari8_lzss16_next(Atari8Lzss16 *s, uint8_t registers[9]);
#endif
