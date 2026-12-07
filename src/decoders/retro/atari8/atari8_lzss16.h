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

/* Explicit current and -x lzss-sap -8/-2/-6 profiles: 9 registers.
 * No format autodetection.
 * Input is borrowed and immutable. No allocation, CPU execution or audio
 * timing here; the caller supplies the PAL/NTSC/frame-rate policy.
 * Custom profiles are outside this API. A finite, nonzero frame limit is
 * mandatory; -e tails require an externally supplied exact frame count. */
typedef struct {
    const uint8_t *data;
    size_t size, offset;
    uint64_t frames, frame_limit, expected_frames;
    uint8_t history[9][256], values[9], source[9];
    uint16_t remaining[9], history_size;
    uint8_t skip, flags, flag_mask, cursor, profile, half_byte;
    bool half_pending, legacy;
    Atari8Lzss16Result terminal;
} Atari8Lzss16;

/* Successful open is required before next. Failed open leaves state unchanged;
 * failed next leaves output unchanged.
 * next returns one frame in AUDF1,AUDC1,...,AUDCTL order. EOF is sticky.
 * With no length/checksum in the format, not every truncation is detectable. */
Atari8Lzss16Result atari8_lzss16_open(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit);
/* Current -8, -2 and -6 profiles; bits must be 8, 12 or 16. */
Atari8Lzss16Result atari8_lzss16_open_profile(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit, unsigned bits);
/* legacy selects the older -x framing, explicitly; neither version has a signature. */
Atari8Lzss16Result atari8_lzss16_open_version(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit, unsigned bits, bool legacy);
/* Set a nonzero exact duration before decoding; it must not exceed the limit. */
Atari8Lzss16Result atari8_lzss16_set_frames(Atari8Lzss16 *s, uint64_t frames);
Atari8Lzss16Result atari8_lzss16_next(Atari8Lzss16 *s, uint8_t registers[9]);
#endif
