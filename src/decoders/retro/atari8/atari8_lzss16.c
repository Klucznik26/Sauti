/* Independent decoder for dmsc/lzss-sap -8/-2/-6 and older -x framing.
 * Format reference: https://github.com/dmsc/lzss-sap (compressor and
 * asm/playlzs16.asm); the VUPlayer header follows the stereo compressor in
 * https://github.com/VinsCool/VUPlayer-LZSS.
 * No external implementation is linked or included. */
#include "atari8_lzss16.h"
#include <string.h>

Atari8Lzss16Result atari8_lzss16_open(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit)
{ return atari8_lzss16_open_profile(s,data,size,frame_limit,16); }

Atari8Lzss16Result atari8_lzss16_open_profile(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit, unsigned bits)
{ return atari8_lzss16_open_version(s,data,size,frame_limit,bits,false); }

Atari8Lzss16Result atari8_lzss16_open_version(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit, unsigned bits, bool legacy)
{
    if (!s || !data || size < (legacy ? 1u : 10u) || !frame_limit || (bits!=8 && bits!=12 && bits!=16))
        return ATARI8_LZSS16_BAD_FORMAT;
    Atari8Lzss16 next = {0};
    next.data = data;
    next.size = size;
    next.offset = 1;
    next.frame_limit = frame_limit;
    next.profile = (uint8_t)bits;
    next.legacy = legacy;
    next.registers = 9;
    next.speed = 1;
    /* AUDF1 has no skip bit in this header and is always encoded. */
    next.skip = data[0];
    for (int i = 8; i >= 0; --i) {
        if (legacy && !(next.skip & (1u << (8-i)))) continue;
        if (next.offset==size) return ATARI8_LZSS16_BAD_FORMAT;
        next.values[i] = data[next.offset++];
        if (!legacy) next.history[i][255] = next.values[i];
    }
    next.history_size = legacy ? 0 : 1;
    *s = next;
    return ATARI8_LZSS16_OK;
}

Atari8Lzss16Result atari8_lzss16_open_vuplayer(Atari8Lzss16 *s,
    const uint8_t *data, size_t size, uint64_t frame_limit, unsigned bits, unsigned channels)
{
    if (channels > 2u || !s || !data || size < 12u || !frame_limit || (bits!=8 && bits!=12 && bits!=16))
        return ATARI8_LZSS16_BAD_FORMAT;
    uint32_t header = data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16;
    bool second = header >> 23 || (header >> 9 & 0x1ffu);
    unsigned registers = channels == 2u || (!channels && second) ? 18u : 9u;
    /* The spare bit and the skip bits of a missing POKEY are written as zero. */
    if (header >> 18 & 1u || (registers == 9u && second) || size < 3u + registers)
        return ATARI8_LZSS16_BAD_FORMAT;
    Atari8Lzss16 next = {0};
    next.data = data;
    next.size = size;
    next.offset = 3;
    next.frame_limit = frame_limit;
    next.profile = (uint8_t)bits;
    next.registers = (uint8_t)registers;
    next.speed = (uint8_t)((header >> 19 & 7u) + 1u);
    next.ntsc = (header >> 22 & 1u) != 0;
    next.skip = header & 0x3ffffu;
    for (unsigned i = registers; i-- > 0;)
        next.history[i][255] = next.values[i] = data[next.offset++];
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

Atari8Lzss16Result atari8_lzss16_set_frames(Atari8Lzss16 *s, uint64_t frames)
{
    if (!s || !s->data || s->frames || s->terminal!=ATARI8_LZSS16_OK ||
        !frames || frames>s->frame_limit) return ATARI8_LZSS16_BAD_FORMAT;
    s->expected_frames=frames;
    return ATARI8_LZSS16_OK;
}

static bool decode_frame(Atari8Lzss16 *s)
{
    /* Skip bit 0 is the last AUDCTL. All token flags share
     * one interleaved byte stream and are consumed least-significant first. */
    for (int reg = s->registers - 1; reg >= 0; --reg) {
        if (s->skip & (1u << (s->registers - 1 - reg))) continue;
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
            if (s->profile==16) {
                s->source[reg] = value;
                if (!byte(s, &value)) return false;
                s->remaining[reg] = value ? value : 256;
            } else {
                unsigned code, length, mask=s->profile==8 ? 15u : 127u;
                if (s->profile==8) { code=value>>4; length=(value&15u)+2u; }
                else {
                    code=value>>1; length=value&1u;
                    if (s->half_pending) { length|=(unsigned)s->half_byte<<1; s->half_pending=false; }
                    else {
                        if (!byte(s,&value)) return false;
                        length|=(unsigned)(value&15u)<<1;
                        s->half_byte=value>>4; s->half_pending=true;
                    }
                    length+=2u;
                }
                /* The encoded position wraps in a 16- or 128-byte window;
                 * map it back to this decoder's 256-byte history ring. */
                unsigned distance=(s->cursor-(code+1u))&mask;
                if (!distance) distance=mask+1u;
                s->source[reg]=(uint8_t)(s->cursor-distance-1u);
                s->remaining[reg]=(uint16_t)length;
            }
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
    if (!s->expected_frames && s->offset == s->size)
        for (unsigned reg = 0; reg < s->registers; ++reg)
            if (s->remaining[reg]) return false;
    return true;
}

Atari8Lzss16Result atari8_lzss16_next(Atari8Lzss16 *s, uint8_t *registers)
{
    if (!s || !registers || !s->data)
        return ATARI8_LZSS16_BAD_FORMAT;
    if (s->terminal != ATARI8_LZSS16_OK) return s->terminal;
    if ((s->expected_frames && s->frames==s->expected_frames) ||
        (!s->expected_frames && s->frames && s->offset==s->size)) {
        s->terminal = ATARI8_LZSS16_EOF;
        return s->terminal;
    }
    if (s->frames == s->frame_limit) {
        s->terminal = ATARI8_LZSS16_LIMIT;
        return s->terminal;
    }
    Atari8Lzss16 next = *s;
    if ((next.frames || next.legacy) && !decode_frame(&next)) {
        s->terminal = ATARI8_LZSS16_BAD_FORMAT;
        return s->terminal;
    }
    ++next.frames;
    if (next.expected_frames && next.frames==next.expected_frames) {
        if (next.offset!=next.size) { s->terminal=ATARI8_LZSS16_BAD_FORMAT; return s->terminal; }
        for (unsigned reg=0;reg<next.registers;++reg)
            if (next.remaining[reg]) { s->terminal=ATARI8_LZSS16_BAD_FORMAT; return s->terminal; }
    }
    *s = next;
    memcpy(registers, s->values, s->registers);
    return ATARI8_LZSS16_OK;
}
