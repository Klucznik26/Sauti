#ifndef ATARI8_VGM_H
#define ATARI8_VGM_H
#include "atari8_core.h"
#include "atari8_pcm.h"
#include <stddef.h>

typedef enum {
    ATARI8_VGM_OK=0, ATARI8_VGM_BAD_FORMAT, ATARI8_VGM_UNSUPPORTED,
    ATARI8_VGM_LIMIT, ATARI8_VGM_EOF
} Atari8VgmResult;
typedef struct {
    const uint8_t *data; /* Borrowed immutable image. */
    size_t start, end;
    uint32_t clock_hz, second_clock_hz, version;
    uint16_t chip_volume[2]; /* Effective Q8 values; default 256 / chip count. */
    bool dual_pokey;
    uint8_t volume_modifier; /* header 7C: -63..192, special -63 means -64 */
    uint64_t ticks; /* 44100 Hz timeline; calculated from commands. */
    size_t loop;
    uint64_t loop_ticks;
    uint32_t commands,loop_commands;
} Atari8VgmInfo;
typedef struct {
    Atari8Pcm pcm;
    size_t offset;
    uint64_t ticks, cycle, until;
    uint32_t loops_left;
} Atari8VgmLane;
typedef struct {
    Atari8VgmInfo info;
    Atari8Core core;
    Atari8Pcm pcm;
    size_t offset;
    uint64_t ticks, cycle, until, position, length,seek_limit;
    uint32_t extra_loops,loops_left;
    bool infinite;
    double gain; /* header presentation gain, after DC filter before clipping */
    Atari8VgmLane lane[2]; /* Independent clocks/filters when dual settings differ. */
    double lane_gain[2];
    bool separate;
    Atari8VgmResult terminal;
} Atari8Vgm;

/* POKEY-only uncompressed VGM 1.61/1.70/1.71 subset.
 * Supports 00 NOP, BB writes, 61/62/63 and 70..7F waits, 66 end and finite native
 * loops. Version-defined reserved command ranges are skipped with bounded
 * operand lengths. Clock bit 30 enables two POKEYs; BB register bit 7 selects chip 2.
 * Sauti routes chip 1 left and chip 2 right (mono with one chip). This is
 * an Atari rendering policy, not panning metadata supplied by VGM.
 * This native API requires an expanded image; the public adapter handles VGZ.
 * Header 7C volume modifier is applied after DC filtering before S16
 * clipping; zero preserves the existing unity rendering.
 * VGM 1.70/1.71 extra-header second-chip clock and per-chip volumes are
 * supported. Volumes scale the existing separated-channel rendering relative
 * to its default (128 dual, 256 mono); no global libvgm mix normalization.
 * Unused 67/66 data blocks are skipped as opaque bounded payloads.
 * Their data is not allocated, decoded or executed; DAC/data-bank consumers
 * and other chips remain unsupported.
 * Limits: 8 MiB, 2M commands, one hour of waits.
 * Explicit header clock: 192000..20000000 Hz. All source commands are
 * validated at open; failed open/seek leaves caller state unchanged. */
Atari8VgmResult atari8_vgm_parse(const uint8_t *data,size_t size,Atari8VgmInfo *out);
Atari8VgmResult atari8_vgm_open(Atari8Vgm *s,const uint8_t *data,size_t size,uint32_t rate);
Atari8VgmResult atari8_vgm_next(Atari8Vgm *s,int16_t out[2]);
/* Before playback only: N additional native-loop passes, default zero.
 * Preserve chip/PCM state at the loop point. Expanded playback is bounded
 * by the same 2M-command/one-hour caps; no loop or zero-duration loop cannot
 * be repeated. Failure leaves state unchanged. Seek/reset retain N. */
Atari8VgmResult atari8_vgm_set_loops(Atari8Vgm *s,uint32_t extra_loops);
/* Before playback only; requires a valid positive-duration native loop.
 * Infinite duration is represented by UINT64_MAX; seek ceiling still applies. */
Atari8VgmResult atari8_vgm_set_infinite(Atari8Vgm *s);
/* Absolute target ceiling, default 600 seconds at the selected PCM rate.
 * Zero permits reset only. Playback/length are unaffected; reset retains it. */
void atari8_vgm_set_seek_limit(Atari8Vgm *s,uint64_t max_frames);
/* Sample-exact replay; over-ceiling targets return LIMIT, state unchanged. */
Atari8VgmResult atari8_vgm_seek(Atari8Vgm *s,uint64_t position);
#endif
