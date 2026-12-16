#ifndef ATARI8_MPT_CONTROL_CLOCK_H
#define ATARI8_MPT_CONTROL_CLOCK_H
#include "atari8_mpt_sequence.h"
typedef struct {
    uint8_t sample_owner;
    uint8_t volume_level; /* Retained VOLSMP row, initially 0; also set in mode 0. */
} Atari8MptControlClock;
typedef struct {
    Atari8MptSequenceFrame control;
    uint32_t cycles;
    bool stop_entry; /* INIC2 reached instead of R5. */
} Atari8MptControlTime;
/* Private MPT/MPD PLAY control-prefix clock for original MPT 2.4 layout.
 * Zero-initialize the whole clock for a cold driver start. INIT 0/2 reset
 * sample_owner to zero; warm INIT does not reset the retained VOLSMP row.
 * Includes note setup and
 * CZEST called while parsing a row, but stops BEFORE instrument ticks R5
 * (or before INIC2 on STOP). Not a first-POKEY-write or full PLAY predictor.
 * Counts real CPU cycles without DMA/refresh/IRQ or host JSR overhead.
 * play_address is the actual PLAY address; module pointers preserve indexed
 * crossings. State, clock and output must be disjoint; errors leave all
 * unchanged. Finite EOF only publishes sequence-end metadata, as usual.
 * No CPU execution, allocation, RANDOM input, POKEY application or PCM. */
Atari8MptResult atari8_mpt_control_clock_step(Atari8MptSequence *sequence,
    Atari8MptControlClock *clock,uint16_t play_address,Atari8MptControlTime *out);
/* Same timing/state contract, explicitly TYPSMP=0, also for MD1/MD2
 * before INIT 5/6. No sample-note branches or bank reads in this mode. */
Atari8MptResult atari8_mpt_mode0_control_clock_step(Atari8MptSequence *sequence,
    Atari8MptControlClock *clock,uint16_t play_address,Atari8MptControlTime *out);
typedef struct {
    const Atari8MptBank *bank;
    uint16_t bank_address,pitch_low_address,pitch_high_address;
} Atari8MptMd2ControlProfile;
typedef struct {
    Atari8MptControlTime prefix;
    uint32_t drum_write_cycle; /* PLAY-relative D207=$18 bus edge, or zero. */
} Atari8MptMd2ControlTime;
/* MD2 mode-2 variant of the control-prefix clock. Requires the actual D8
 * bank and guest header/pitch-table addresses. Pitch values are unnecessary;
 * parsed bank-slot presence selects the corresponding original branch.
 * Starts after sampler INIT with owner 2; no mutable owner input is needed.
 * Accounts for melodic/percussion note triggers, empty slots, transposition
 * wrap and page crossings; reports the early drum write BEFORE R5. Normal
 * instrument note setup applies only to channels 0/1. Returns raw CPU cycles
 * through R5 or INIC2, not the rest of PLAY or IRQ/sampler execution. Caller
 * maps each returned offset from PLAY entry when using headless refresh.
 * Sequence/output must be disjoint; errors preserve both, finite EOF may
 * only publish sequence end metadata. No controller/sample cursor changes,
 * allocation, driver data, guessed pitch values, POKEY application or PCM. */
Atari8MptResult atari8_mpt_md2_control_clock_step(Atari8MptSequence *sequence,
    uint16_t play_address,const Atari8MptMd2ControlProfile *profile,
    Atari8MptMd2ControlTime *out);
typedef struct { uint8_t sample_owner,live_instruments; } Atari8MptMd1ControlClock;
typedef struct { const Atari8MptBank *bank; uint16_t bank_address; } Atari8MptMd1ControlProfile;
/* MD1 mode-1 PLAY->R5/INIC2 prefix. Start with owner=0, live mask=0 after
 * INIT 0/2. Tracks physical instrument pointers independently of sequence
 * intent: sample notes clear a pointer and change owner, instrument-only
 * selections restore it, conventional owner notes cancel ownership only
 * with a live pointer. Requires actual D8/D15 bank/header address; sample
 * selection uses the raw note, not transposed pitch. Counts raw CPU cycles
 * and page crossings, not refresh/IRQ, sample playback, or POKEY writes.
 * Returns post-prefix liveness for md1_instrument_clock. Inputs/output must
 * be disjoint; errors preserve all, finite EOF commits only sequence end. */
Atari8MptResult atari8_mpt_md1_control_clock_step(Atari8MptSequence *sequence,
    Atari8MptMd1ControlClock *clock,uint16_t play_address,
    const Atari8MptMd1ControlProfile *profile,Atari8MptControlTime *out);
#endif
