#ifndef ATARI8_MPT_SEQUENCE_H
#define ATARI8_MPT_SEQUENCE_H
#include "atari8_mpt.h"

enum {
    ATARI8_MPT_EVENT_NOTE=1u, ATARI8_MPT_EVENT_INSTRUMENT=2u,
    ATARI8_MPT_EVENT_VOLUME=4u, ATARI8_MPT_EVENT_SPACING=8u,
    ATARI8_MPT_EVENT_TEMPO=16u, ATARI8_MPT_EVENT_BREAK=32u,
    ATARI8_MPT_EVENT_NO_NOTE=64u
};
typedef struct {
    uint8_t pattern,transpose,order_position;
    uint8_t instrument,note,pitch,attenuation;
    uint8_t spacing,skip,offset;
    bool instrument_selected;
} Atari8MptChannel;
typedef enum {
    ATARI8_MPT_END_STRICT=0, /* Report reads beyond logical tracks as malformed. */
    ATARI8_MPT_END_TRACK0    /* Finite track0 extent/jump cycle/reserved tail; not a guest STOP. */
} Atari8MptEndPolicy;
typedef enum {
    ATARI8_MPT_ENDED_NONE=0, ATARI8_MPT_ENDED_STOP, ATARI8_MPT_ENDED_TRACK0
} Atari8MptEndReason;
typedef struct {
    const Atari8Mpt *module; /* Parsed module and its image must outlive state. */
    Atari8MptChannel channels[4];
    uint64_t calls,call_limit;
    uint8_t next_position,row,timer,tempo;
    bool playing,track_end_pending;
    Atari8MptEndPolicy end_policy;
    Atari8MptEndReason end_reason;
} Atari8MptSequence;
typedef struct {
    uint64_t call;
    bool pattern_started,row_decoded,stopped;
    uint8_t stop_channel; /* Valid on explicit stopped: track whose command stopped PLAY. */
    uint8_t row,tempo;
    uint8_t flags[4];
    Atari8MptChannel channels[4]; /* Final snapshots, not ordered command logs. */
} Atari8MptSequenceFrame;

/* Music-control layer for the original MPT 2.4 profile, no instruments,
 * sample triggering, POKEY writes or PCM yet. One step = one player call;
 * call_scanlines supplies MPT/MPD scheduling to a future renderer. Row
 * commands and per-track order/jump resolution use checked NASM on x86-64,
 * portable C on other/PORTABLE hosts.
 * MD1/MD2 control parsing alone does not waive their sample-bank requirement.
 * Preserve raw 8-bit timer/transpose/cursor behavior, including wrapping.
 * Mandatory finite call limit. Bounded logical tracks and module image:
 * do not emulate reads into unrelated guest RAM. Failed open/step leaves
 * state and output unchanged. Stop produces one final OK frame, then EOF.
 * A configured natural end returns EOF without another frame/call, retaining
 * the last valid control state except playing/end_reason. */
Atari8MptResult atari8_mpt_sequence_open(Atari8MptSequence *s,
    const Atari8Mpt *module,unsigned start_position,uint64_t call_limit);
Atari8MptResult atari8_mpt_sequence_step(Atari8MptSequence *s,Atari8MptSequenceFrame *out);
/* Fresh state only. TRACK0 ends before the next order load after a normal
 * fallthrough beyond track 0's final entry, including byte-index wrap at 128
 * entries. A channel-0 jump cycle without an intervening pattern is also
 * finite; jumps resolving to a pattern still make musical progress. After
 * at least one successful PLAY, a track-0 reserved pattern (64..253),
 * including one reached through jumps, is a finite container boundary.
 * Reserved patterns at initial entry or in other channels remain errors.
 * Explicit jumps outside any track remain errors. No extra player
 * call or implicit clearing of channels. Track 0 is limited to <=128 entries;
 * larger layouts require a different driver/end interpretation. Default is
 * STRICT and retains original control behavior within bounded memory. */
Atari8MptResult atari8_mpt_sequence_set_end_policy(Atari8MptSequence *s,Atari8MptEndPolicy policy);

typedef struct {
    uint64_t intro_calls,loop_calls; /* Nonzero loop_calls denotes a control cycle. */
    uint64_t end_calls;             /* Finite result, including a final STOP call. */
    Atari8MptEndReason end_reason;  /* NONE for a cycle, STOP or TRACK0 for a finite result. */
} Atari8MptControlCycle;
/* Analyze the immutable music-control state with constant scratch memory.
 * No instruments, sampler, POKEY or PCM are advanced. A repeated control
 * state does NOT establish a repeated waveform or an audio length.
 * max_calls (1..1000000) bounds the forward detection pass; an insufficient
 * budget returns LIMIT even if a shorter cycle exists. Locating the intro
 * requires at most two further passes of that size. No allocations or
 * changes to the module/caller's player. Errors leave result unchanged.
 * TRACK0 retains its finite-container interpretation, not a driver STOP.
 * A zero-call EOF check at the budget boundary does not consume another call. */
Atari8MptResult atari8_mpt_analyze_control(const Atari8Mpt *module,
    unsigned start_position,Atari8MptEndPolicy policy,uint64_t max_calls,
    Atari8MptControlCycle *result);
/* The listener's view of the same walk: how many PLAY calls until track 0
 * loads an order position for the `passes`th time after it was first heard.
 * A finite song gives its own end and loop_calls 0. Channel leftovers may
 * differ between passes, so this is not a repeated-state claim. A later order
 * entry the driver cannot play (a jump past the track, a reserved pattern)
 * ends the song before that call and sets `cut`. */
typedef struct { uint64_t calls,loop_calls; bool cut; } Atari8MptSongPass;
Atari8MptResult atari8_mpt_song_pass(const Atari8Mpt *module,unsigned start_position,
    Atari8MptEndPolicy policy,unsigned passes,uint64_t max_calls,Atari8MptSongPass *result);
#endif
