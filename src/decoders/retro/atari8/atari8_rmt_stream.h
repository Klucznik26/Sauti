#ifndef ATARI8_RMT_STREAM_H
#define ATARI8_RMT_STREAM_H

#include "atari8_rmt_player.h"
#include "atari8_rmt_cycle.h"

/* Internal experimental interface. Owns an immutable copy of replay data
 * and metadata. Validated, ignored v2 extension payloads are not retained.
 * It is not a registered decoder; supported effects and tuning remain
 * limited by the player. Two values per frame; mono zeroes the second. */
typedef struct Atari8RmtStream Atari8RmtStream;
typedef struct {
    void *user;
    void *(*alloc)(void *user, size_t size);
    void (*free)(void *user, void *ptr);
} Atari8RmtAllocator;

Atari8RmtResult atari8_rmt_stream_open(Atari8RmtStream **out,
    const uint8_t *data, size_t size, size_t start_line, uint32_t rate, bool ntsc);
/* Allocator and its user context must remain valid until close. Every stream
 * allocation, including optional seek checkpoints, uses these callbacks. */
Atari8RmtResult atari8_rmt_stream_open_alloc(Atari8RmtStream **out,
    const uint8_t *data, size_t size, size_t start_line, uint32_t rate, bool ntsc,
    const Atari8RmtAllocator *allocator);
void atari8_rmt_stream_close(Atari8RmtStream *stream);
/* Reports the valid prefix when playback encounters an error. A zero-length
 * read succeeds without touching output. An optional configured cycle limit
 * returns EOF with the valid prefix; exact-length reads return OK. */
Atari8RmtResult atari8_rmt_stream_read(Atari8RmtStream *stream,
    int16_t (*output)[2], size_t capacity, size_t *produced);
uint64_t atari8_rmt_stream_tell(const Atari8RmtStream *stream);
const Atari8RmtInfo *atari8_rmt_stream_info(const Atari8RmtStream *stream);
/* Copies caller tables. Only at frame zero; invalidates cached checkpoints.
 * NULL restores built-in tuning. No module or player code is imported. */
Atari8RmtResult atari8_rmt_stream_set_tuning(Atari8RmtStream *stream,
                                               const Atari8RmtTuning *tuning);
/* Select the reset and optional one-video-frame silent chip run together.
 * The frame follows the reset, before PLAY and PCM. */
Atari8RmtResult atari8_rmt_stream_set_startup(Atari8RmtStream *stream,bool skctl,bool frame);
/* At frame zero, hold SKCTL=0 for 64 clocks and release with 3 before
 * playback, or restore native reset. Invalidates cached checkpoints. */
Atari8RmtResult atari8_rmt_stream_set_skctl_init(Atari8RmtStream *stream,bool enabled);
/* Select experimental register write timing at frame zero. */
Atari8RmtResult atari8_rmt_stream_set_timed_writes(Atari8RmtStream *stream, bool enabled);
Atari8RmtResult atari8_rmt_stream_set_write_timing(Atari8RmtStream *stream, Atari8RmtWriteTiming timing);
/* Override player-call interval in scanlines before configuring limits. */
Atari8RmtResult atari8_rmt_stream_set_fastplay(Atari8RmtStream *stream, uint16_t scanlines);
/* Opt in to a finite scheduler-based boundary: intro plus loop_count loops.
 * This cuts the stream at a tick boundary; it does not render an audio tail
 * or reset the synthesizer between loops. LIMIT means analysis or integer
 * range was exhausted. A failure leaves the previous limit unchanged. */
Atari8RmtResult atari8_rmt_stream_set_cycle_limit(Atari8RmtStream *stream,
    uint32_t loop_count, uint64_t max_rows);
/* At frame zero, cap a single PAL v1 pass at the reported non-looping
 * duration only if the subsequent 100 video frames have no volume. */
bool atari8_rmt_stream_try_reported_limit(Atari8RmtStream *stream);
/* Like the scheduler limit, but include voice and register control state.
 * This still does not establish a sample-exact PCM loop. */
Atari8RmtResult atari8_rmt_stream_set_control_cycle_limit(Atari8RmtStream *stream,
    uint32_t loop_count, uint64_t max_ticks);
void atari8_rmt_stream_clear_limit(Atari8RmtStream *stream);
bool atari8_rmt_stream_length(const Atari8RmtStream *stream, uint64_t *frames);
/* Return the most recently configured control cycle, if that limit is active. */
bool atari8_rmt_stream_control_cycle(const Atari8RmtStream *stream, Atari8RmtControlCycle *cycle);
/* Set a declared-duration boundary. Transactional and independent of
 * scheduler cycle detection; zero duration is a valid empty stream. */
Atari8RmtResult atari8_rmt_stream_set_duration(Atari8RmtStream *stream, uint32_t milliseconds);
/* Replays privately from the nearest current/cached/initial state. Keeps up
 * to 16 optional checkpoints, 10 seconds apart. Failed seek leaves playback
 * position and state unchanged; cache allocation failures only affect speed.
 * Seeking to zero always rebuilds initial state, even after an error before
 * the first PCM frame. Configured tuning/timing/FASTPLAY are reapplied. */
Atari8RmtResult atari8_rmt_stream_seek(Atari8RmtStream *stream, uint64_t position);
/* A nonzero callback ends replay with LIMIT, preserving the old cursor.
 * Called on the seeking thread every 1024 replay frames. Do not reenter. */
Atari8RmtResult atari8_rmt_stream_seek_interruptible(Atari8RmtStream *stream,
    uint64_t position, int (*cancel)(void *), void *user);
/* Absolute seek target ceiling, independent of cached replay cost and song
 * length. Default UINT64_MAX preserves unrestricted seeking. Zero allows
 * reset only; normal playback remains unrestricted. A target past known
 * length is BAD_FORMAT, otherwise a target past this ceiling is LIMIT.
 * Rejection preserves playback and last successful seek diagnostics. */
void atari8_rmt_stream_set_seek_limit(Atari8RmtStream *stream,uint64_t max_frames);
/* Number of discarded PCM frames in the last successful seek. */
uint64_t atari8_rmt_stream_last_seek_replayed(const Atari8RmtStream *stream);

#endif
