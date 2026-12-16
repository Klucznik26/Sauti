#ifndef ATARI8_MPT_INSTRUMENT_CLOCK_H
#define ATARI8_MPT_INSTRUMENT_CLOCK_H
#include "atari8_mpt_instrument.h"
typedef struct {
    uint32_t first_write_cycle; /* R5 entry to end of STA SKCTL. */
    uint32_t random_cycle[4]; /* End of AND RANDOM, zero when not read. */
} Atari8MptInstrumentTime;
/* Private original MPT 2.4 MPT/MPD/MD2 timing, after control/note setup has
 * reached R5. Pass instrument state BEFORE this call and its decoded control
 * frame. Predicts envelope/action/modulation/filter paths without RANDOM
 * values or CPU execution. Real CPU cycles, no refresh/DMA/IRQ. Does not
 * mutate input, render PCM, or predict the writes after SKCTL. MD2 assumes
 * mode 2 after INIC8 (owner channel 2): only channels 1/0 execute normal
 * instruments, while RANDOM offsets for sample channels 2/3 remain zero.
 * No early drum-write timing (use the separate MD2 control clock for that).
 * STOP and MD1 are unsupported here. Errors preserve output. */
Atari8MptResult atari8_mpt_instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint16_t play_address,
    Atari8MptInstrumentTime *out);
/* Explicit TYPSMP=0, all four voices, including MD1/MD2 before INIT 5/6.
 * Otherwise the same transactional/raw-cycle contract as above. */
Atari8MptResult atari8_mpt_mode0_instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint16_t play_address,
    Atari8MptInstrumentTime *out);
/* MD1 mode-1 R5->SKCTL/RANDOM timing. Unlike MD2, all four channels execute
 * the normal loop, including the current sample owner. live_instruments is
 * the low-four-bit physical pointer mask AFTER processing this PLAY's notes
 * (Atari8MptMd1PlayerFrame.live_instruments), not sequence selection intent.
 * A sample note clears that pointer; instrument-only selection restores it.
 * before is the instrument state before this tick. STOP is unsupported.
 * No control-prefix, AUDC suppression, sampler, IRQ or whole-PLAY timing.
 * Inputs are immutable and failed calls preserve output. */
Atari8MptResult atari8_mpt_md1_instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint8_t live_instruments,
    uint16_t play_address,Atari8MptInstrumentTime *out);
#endif
