#ifndef ATARI8_RMT_STREAM_H
#define ATARI8_RMT_STREAM_H

#include "atari8_rmt_player.h"

/* Internal experimental interface. Owns an immutable copy of the input.
 * It is not a registered decoder; supported effects and tuning remain
 * limited by the player. Two values per frame; mono zeroes the second. */
typedef struct Atari8RmtStream Atari8RmtStream;

Atari8RmtResult atari8_rmt_stream_open(Atari8RmtStream **out,
    const uint8_t *data, size_t size, size_t start_line, uint32_t rate, bool ntsc);
void atari8_rmt_stream_close(Atari8RmtStream *stream);
/* Reports the valid prefix when playback encounters an error. A zero-length
 * read succeeds without touching output; no inferred EOF or repeat policy. */
Atari8RmtResult atari8_rmt_stream_read(Atari8RmtStream *stream,
    int16_t (*output)[2], size_t capacity, size_t *produced);
uint64_t atari8_rmt_stream_tell(const Atari8RmtStream *stream);
const Atari8RmtInfo *atari8_rmt_stream_info(const Atari8RmtStream *stream);
/* Replays privately from the nearest current/cached/initial state. Keeps up
 * to 16 optional checkpoints, 10 seconds apart. Failed seek leaves playback
 * position and state unchanged; cache allocation failures only affect speed. */
Atari8RmtResult atari8_rmt_stream_seek(Atari8RmtStream *stream, uint64_t position);
/* Number of discarded PCM frames in the last successful seek. */
uint64_t atari8_rmt_stream_last_seek_replayed(const Atari8RmtStream *stream);

#endif
