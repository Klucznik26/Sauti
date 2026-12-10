#ifndef ATARI8_MPT_CONTROL_CLOCK_H
#define ATARI8_MPT_CONTROL_CLOCK_H
#include "atari8_mpt_sequence.h"
typedef struct { uint8_t sample_owner; } Atari8MptControlClock;
typedef struct {
    Atari8MptSequenceFrame control;
    uint32_t cycles;
    bool stop_entry; /* INIC2 reached instead of R5. */
} Atari8MptControlTime;
/* Private MPT/MPD PLAY control-prefix clock for original MPT 2.4 layout.
 * Start clock.sample_owner at zero after INIT 0/2. Includes note setup and
 * CZEST called while parsing a row, but stops BEFORE instrument ticks R5
 * (or before INIC2 on STOP). Not a first-POKEY-write or full PLAY predictor.
 * Counts real CPU cycles without DMA/refresh/IRQ or host JSR overhead.
 * play_address is the actual PLAY address; module pointers preserve indexed
 * crossings. State, clock and output must be disjoint; errors leave all
 * unchanged. Finite EOF only publishes sequence-end metadata, as usual.
 * No CPU execution, allocation, RANDOM input, POKEY application or PCM. */
Atari8MptResult atari8_mpt_control_clock_step(Atari8MptSequence *sequence,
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
#endif
