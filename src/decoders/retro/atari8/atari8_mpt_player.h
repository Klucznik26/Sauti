#ifndef ATARI8_MPT_PLAYER_H
#define ATARI8_MPT_PLAYER_H
#include "atari8_mpt_play_pcm.h"
typedef struct {
    const Atari8Mpt *module;
    Atari8MptBassTable bass;
    uint64_t call_limit;
    uint64_t stop_calls; /* Nonzero: end cleanly after this many PLAY calls (a looped song). */
    uint32_t rate;
    unsigned start_position;
    uint16_t init_address,play_address,bass_low_address,bass_high_address;
    uint16_t scanlines; /* Zero uses module's 312/156; explicit even for NTSC. */
    Atari8MptEndPolicy end_policy;
    bool ntsc,dc_block,nonlinear,refresh;
} Atari8MptPlayerConfig;
typedef struct {
    Atari8MptPlayerConfig config;
    Atari8MptEngine engine;
    Atari8MptControlClock clock;
    Atari8MptPcm audio;
    uint64_t period,next_entry,position,missed_intervals;
    Atari8MptResult status;
    bool stop_pending,eof;
} Atari8MptPlayer;
/* Private original MPT 2.4 MPT/MPD whole-song player. Borrowed parsed module,
 * image and bass tables must stay immutable and alive. Explicit original
 * code addresses/tables are required; INIT must equal PLAY+$6ca (mod 65536).
 * INIT 0/2 runs silently, preserving POKEY/integrator phase. First PLAY starts
 * immediately at INIT's return. Later entries lie on a fixed scanline grid;
 * an overlong call skips expired entries, with no reentrancy. STOP drains to
 * RTS; TRACK0 is an explicit finite-end policy, not duration discovery.
 * Optional immutable instrument memory is borrowed through module; its
 * physical range must not overlap [PLAY-3, PLAY-3+$920), bass resources or a wrapping
 * original-driver layout. No implicit zero-filled memory is constructed.
 * No allocation, CPU, video DMA/IRQ, driver bytes, MD1/MD2 or public adapter.
 * State/config/output buffers must be disjoint; failed open/reset/seek leave
 * state unchanged. Zero-initialized storage is not an open player. */
Atari8MptResult atari8_mpt_player_open(Atari8MptPlayer *s,const Atari8MptPlayerConfig *config);
/* EOF may carry a valid prefix. Other late errors also carry consumed frames
 * and remain sticky until reset/seek. Zero capacity is a no-op, even at EOF.
 * position counts song frames, excluding discarded INIT frames. */
Atari8MptResult atari8_mpt_player_read(Atari8MptPlayer *s,int16_t (*out)[2],size_t capacity,size_t *produced);
Atari8MptResult atari8_mpt_player_reset(Atari8MptPlayer *s);
/* Exact deterministic replay from INIT; linear cost, no checkpoint cache.
 * Seeking exactly to EOF succeeds; beyond EOF returns OUT_OF_RANGE. */
Atari8MptResult atari8_mpt_player_seek(Atari8MptPlayer *s,uint64_t frame);
/* Exact finite length from INIT phase and the full native PLAY scheduler,
 * without rendering song PCM. Bounded by max_calls (1..1000000); full
 * control cycles return UNSUPPORTED, never an invented audio-loop length,
 * unless stop_calls says how many calls of the cycle are wanted.
 * STOP and the explicitly selected TRACK0 policy are distinct. Includes
 * skipped deadlines and STOP's RTS tail. No allocations or caller mutation;
 * errors leave frames unchanged. MPT/MPD only, like player_open. */
Atari8MptResult atari8_mpt_player_length(const Atari8MptPlayerConfig *config,
    uint64_t max_calls,uint64_t *frames);
#endif
