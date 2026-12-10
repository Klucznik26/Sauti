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
#endif
