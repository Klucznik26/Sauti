/* Independent decoder for the current dmsc/lzss-sap -6 wire profile.
 * Format reference: https://github.com/dmsc/lzss-sap (compressor and
 * asm/playlzs16.asm). No external implementation is linked or included. */
#include "atari8_lzss16.h"
#include <string.h>

Atari8Lzss16Result atari8_lzss16_open(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit)
{
    if (!s || !data || size < 10 || !frame_limit)
        return ATARI8_LZSS16_BAD_FORMAT;
    Atari8Lzss16 next = {0};
    next.data = data;
    next.size = size;
    next.offset = 10;
    next.frame_limit = frame_limit;
    next.skip = data[0];
    for (unsigned i = 0; i < 9; ++i) {
        next.values[i] = data[9 - i];
        next.history[i][255] = next.values[i];
    }
    next.history_size = 1;
    *s = next;
    return ATARI8_LZSS16_OK;
}

static bool byte(Atari8Lzss16 *s, uint8_t *value)
{
    if (s->offset == s->size) return false;
    *value = s->data[s->offset++];
    return true;
}

static bool decode_frame(Atari8Lzss16 *s)
{
    /* Skip bit 0 is AUDCTL; AUDF1 is always encoded. All token flags share
     * one interleaved byte stream and are consumed least-significant first. */
    for (int reg = 8; reg >= 0; --reg) {
        if (reg && (s->skip & (1u << (8 - reg)))) continue;
        if (!s->remaining[reg]) {
            if (!s->flag_mask) {
                if (!byte(s, &s->flags)) return false;
                s->flag_mask = 1;
            }
            bool literal = (s->flags & s->flag_mask) != 0;
            s->flag_mask = (uint8_t)(s->flag_mask << 1);
            uint8_t value;
            if (!byte(s, &value)) return false;
            if (literal) {
                s->values[reg] = value;
                s->history[reg][s->cursor] = value;
                continue;
            }
            s->source[reg] = value;
            if (!byte(s, &value)) return false;
            s->remaining[reg] = value ? value : 256;
        }
        ++s->source[reg];
        unsigned distance = (uint8_t)(s->cursor - s->source[reg]);
        if (!distance) distance = 256;
        if (distance > s->history_size) return false;
        s->values[reg] = s->history[reg][s->source[reg]];
        s->history[reg][s->cursor] = s->values[reg];
        --s->remaining[reg];
    }
    ++s->cursor;
    if (s->history_size < 256) ++s->history_size;
    /* A supported encoder terminates at the final register frame. If all
     * bytes are gone with copies pending, duration is ambiguous (-e or a
     * truncated file); do not silently invent the missing tail. */
    if (s->offset == s->size)
        for (unsigned reg = 0; reg < 9; ++reg)
            if (s->remaining[reg]) return false;
    return true;
}

Atari8Lzss16Result atari8_lzss16_next(Atari8Lzss16 *s, uint8_t registers[9])
{
    if (!s || !registers || !s->data)
        return ATARI8_LZSS16_BAD_FORMAT;
    if (s->terminal != ATARI8_LZSS16_OK) return s->terminal;
    if (s->frames && s->offset == s->size) {
        s->terminal = ATARI8_LZSS16_EOF;
        return s->terminal;
    }
    if (s->frames == s->frame_limit) {
        s->terminal = ATARI8_LZSS16_LIMIT;
        return s->terminal;
    }
    Atari8Lzss16 next = *s;
    if (next.frames && !decode_frame(&next)) {
        s->terminal = ATARI8_LZSS16_BAD_FORMAT;
        return s->terminal;
    }
    ++next.frames;
    *s = next;
    memcpy(registers, s->values, 9);
    return ATARI8_LZSS16_OK;
}
