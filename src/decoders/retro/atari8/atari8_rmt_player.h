#ifndef ATARI8_RMT_PLAYER_H
#define ATARI8_RMT_PLAYER_H

#include "atari8_core.h"
#include "atari8_pcm.h"
#include "atari8_rmt_voice.h"

/* SAP driver timing is independent of the embedded module version.
 * The numbered profiles specify the first store after PLAY starts. */
typedef enum {
    RMT_WRITES_SIMULTANEOUS,
    RMT_WRITES_STAGGERED,
    RMT_WRITES_40,
    RMT_WRITES_41,
    RMT_WRITES_SKCTL /* stereo v1, refresh both SKCTL after AUDCTL */
} Atari8RmtWriteTiming;

/* Experimental streaming subset, not a registered decoder. The module is
 * borrowed for the player's lifetime. Instrument speeds 1x..8x and a
 * subset of effects are supported; tuning remains approximate. Unsupported
 * features fail explicitly when reached. A module can loop indefinitely. */
typedef struct {
    Atari8RmtSong song;
    Atari8RmtVoice voice[8];
    bool active[8];
    uint8_t track_volume[8];
    uint8_t volume_phase[8]; /* fractional slide phase; retained by volume-only events */
    Atari8Core core;
    Atari8Pcm pcm;
    uint32_t interval_cycles, interval_base, remaining_cycles;
    uint8_t interval_remainder, interval_divisor, interval_phase;
    uint8_t pending_registers[18], pending_index;
    uint8_t pending_skctl[2];
    uint8_t legacy_registers[18]; /* v0 output prepared for the following call */
    Atari8RmtWriteTiming timed_writes; /* experimental reference-driver schedule */
    bool register_only; /* logical-tick analysis cannot be resumed as PCM */
    unsigned remaining_ticks;
    uint64_t frames;
    const Atari8RmtTuning *tuning;
} Atari8RmtPlayer;

Atari8RmtResult atari8_rmt_player_open(Atari8RmtPlayer *player,
                                        const uint8_t *data, size_t size,
                                        size_t start_line, uint32_t rate,
                                        bool ntsc);
Atari8RmtResult atari8_rmt_player_next(Atari8RmtPlayer *player,
                                        int16_t frame[2]);
/* Advance exactly one POKEY cycle; ready indicates whether PCM was emitted. */
Atari8RmtResult atari8_rmt_player_cycle(Atari8RmtPlayer *player,
                                         int16_t frame[2], bool *ready);
/* Advance one logical tracker tick without evolving POKEY or PCM. Use a
 * dedicated player instance; after success it cannot render audio. */
Atari8RmtResult atari8_rmt_player_register_tick(Atari8RmtPlayer *player);
typedef struct {
    uint64_t intro_ticks, loop_ticks;
} Atari8RmtControlCycle;
/* Bounded logical tracker-state cycle; it does not imply a POKEY or PCM
 * loop. The input player and result are unchanged on failure. */
Atari8RmtResult atari8_rmt_player_control_cycle(const Atari8RmtPlayer *player,
                                                  uint64_t max_ticks,
                                                  Atari8RmtControlCycle *result);
/* Only before rendering; the optional tuning must outlive the player. */
Atari8RmtResult atari8_rmt_player_set_tuning(Atari8RmtPlayer *player,
                                              const Atari8RmtTuning *tuning);
/* Diagnostic experiment only; select before producing any PCM. */
Atari8RmtResult atari8_rmt_player_set_timed_writes(Atari8RmtPlayer *player, bool enabled);
Atari8RmtResult atari8_rmt_player_set_write_timing(Atari8RmtPlayer *player, Atari8RmtWriteTiming timing);
Atari8RmtResult atari8_rmt_player_set_fastplay(Atari8RmtPlayer *player, uint16_t scanlines);

#endif
