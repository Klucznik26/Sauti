#include "atari8_rmt.h"
#include <string.h>

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static bool in_segment(uint16_t base, size_t n, uint16_t address, size_t need)
{
    size_t off;
    if (address < base)
        return false;
    off = (size_t)(address - base);
    return off <= n && need <= n - off;
}

Atari8RmtResult atari8_rmt_parse(const uint8_t *data, size_t size,
                                 Atari8RmtInfo *info)
{
    Atari8RmtInfo x;
    uint16_t start, end, instruments, tracks_lo, tracks_hi, sequence;
    size_t first_size, first_end;
    if (!data || !info || size < 6u)
        return ATARI8_RMT_BAD_FORMAT;
    if (le16(data) != 0xffffu)
        return ATARI8_RMT_BAD_FORMAT;
    start = le16(data + 2u);
    end = le16(data + 4u);
    if (end < start)
        return ATARI8_RMT_BAD_FORMAT;
    first_size = (size_t)(end - start) + 1u;
    if (first_size > size - 6u || first_size < 16u)
        return ATARI8_RMT_BAD_FORMAT;
    first_end = 6u + first_size;
    const uint8_t *m = data + 6u;
    if (memcmp(m, "RMT4", 4u) && memcmp(m, "RMT8", 4u))
        return ATARI8_RMT_BAD_FORMAT;
    if (m[7] == 0u || m[7] == 2u)
        return ATARI8_RMT_UNSUPPORTED;
    if (m[7] != 1u)
        return ATARI8_RMT_UNSUPPORTED;
    instruments = le16(m + 8u);
    tracks_lo = le16(m + 10u);
    tracks_hi = le16(m + 12u);
    sequence = le16(m + 14u);
    if (!in_segment(start, first_size, instruments, 0u) ||
        !in_segment(start, first_size, tracks_lo, 0u) ||
        !in_segment(start, first_size, tracks_hi, 0u) ||
        !in_segment(start, first_size, sequence, 0u) ||
        (size_t)(instruments - start) < 16u ||
        tracks_lo < instruments || tracks_hi < tracks_lo || sequence < tracks_hi)
        return ATARI8_RMT_BAD_FORMAT;
    size_t instrument_bytes = (size_t)(tracks_lo - instruments);
    size_t track_count = (size_t)(tracks_hi - tracks_lo);
    if ((instrument_bytes & 1u) || instrument_bytes > 128u ||
        track_count > 254u || (size_t)(sequence - tracks_hi) < track_count ||
        !in_segment(start, first_size, sequence,
                    (size_t)(end - sequence) + 1u))
        return ATARI8_RMT_BAD_FORMAT;
    memset(&x, 0, sizeof(x));
    x.segment = m;
    x.segment_size = first_size;
    x.load_address = start;
    x.end_address = end;
    x.instruments_address = instruments;
    x.tracks_lo_address = tracks_lo;
    x.tracks_hi_address = tracks_hi;
    x.sequence_address = sequence;
    x.channels = m[3] == '4' ? 4u : 8u;
    x.track_length = m[4] ? m[4] : 256u;
    x.song_speed = m[5];
    x.engine_speed = m[6];
    x.version = m[7];
    x.instrument_count = instrument_bytes / 2u;
    x.track_count = track_count;
    x.sequence_size = (size_t)(end - sequence) + 1u;
    /* A full RMT file may carry one names segment immediately afterwards.
     * It is metadata only, but its load header must still be well formed. */
    if (size != first_end) {
        size_t pos = first_end;
        if (size - pos >= 2u && le16(data + pos) == 0xffffu)
            pos += 2u;
        if (size - pos < 4u)
            return ATARI8_RMT_BAD_FORMAT;
        uint16_t names_start = le16(data + pos);
        uint16_t names_end = le16(data + pos + 2u);
        if (names_end < names_start)
            return ATARI8_RMT_BAD_FORMAT;
        size_t names_size = (size_t)(names_end - names_start) + 1u;
        if (names_size != size - pos - 4u || !names_size)
            return ATARI8_RMT_BAD_FORMAT;
        const uint8_t *names = data + pos + 4u;
        const uint8_t *zero = memchr(names, 0, names_size);
        if (!zero)
            return ATARI8_RMT_BAD_FORMAT;
        x.name = names;
        x.name_size = (size_t)(zero - names);
    }
    *info = x;
    return ATARI8_RMT_OK;
}
