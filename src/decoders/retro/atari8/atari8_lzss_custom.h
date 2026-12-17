#ifndef ATARI8_LZSS_CUSTOM_H
#define ATARI8_LZSS_CUSTOM_H
#include "atari8_lzss16.h"
/* Explicit, reversible dmsc/lzss-sap token configuration. Wire width rounds
 * offset+length up to 8/12/16. The producer's 12-bit branch requires offset
 * <=8; configurations invoking its negative shift are not wire profiles. */
typedef struct {
    uint16_t window;
    uint8_t offset_bits,length_bits,min_match,wire_bits;
} Atari8LzssCustomProfile;
typedef struct {uint16_t position;uint32_t length;} Atari8LzssCustomMatch;
typedef char Atari8LzssCustomMatchLayout[(sizeof(Atari8LzssCustomMatch)==8 &&
    offsetof(Atari8LzssCustomMatch,length)==4)?1:-1];
bool atari8_lzss_custom_profile(Atari8LzssCustomProfile *out,
    unsigned offset_bits,unsigned length_bits,unsigned min_match);
/* Match word uses wire byte order: first byte in low 8 bits, a consumed
 * shared nibble at bits 8..11 for 12-bit words. Reject unused set bits and
 * unrepresentable configurations. Invalid results leave output unchanged.
 * SysV NASM x86-64; portable implementation on other/PORTABLE targets. */
bool sauti_lzss_custom_match(Atari8LzssCustomMatch *out,uint32_t word,
    unsigned offset_bits,unsigned length_bits,unsigned min_match);
/* Mutable history is supplied separately: exactly 9*window bytes are needed.
 * This keeps preset decoding/state sizes unchanged. No allocation, I/O or
 * clocks here. Data/history/state/output must be disjoint; data is immutable.
 * Caller owns history through decoding and snapshots must copy its bytes.
 * A failed open/next preserves history; next errors only latch terminal.
 * -e tails require exact frames, with the same ambiguity policy as presets. */
typedef struct {
    const uint8_t *data;uint8_t *history;
    size_t size,offset;
    uint64_t frames,frame_limit,expected_frames;
    uint32_t remaining[9];
    uint16_t source[9],cursor,history_size;
    uint8_t values[9],skip,flags,flag_mask,half_byte;
    bool half_pending,legacy;
    Atari8LzssCustomProfile profile;
    Atari8Lzss16Result terminal;
} Atari8LzssCustom;
Atari8Lzss16Result atari8_lzss_custom_open(Atari8LzssCustom *s,
    const uint8_t *data,size_t size,uint64_t limit,const Atari8LzssCustomProfile *profile,
    bool legacy,uint8_t *history,size_t history_bytes);
Atari8Lzss16Result atari8_lzss_custom_set_frames(Atari8LzssCustom *s,uint64_t frames);
Atari8Lzss16Result atari8_lzss_custom_next(Atari8LzssCustom *s,uint8_t values[9]);
#endif
