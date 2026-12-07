#ifndef ATARI8_MPT_MD1_CLOCK_H
#define ATARI8_MPT_MD1_CLOCK_H
#include "atari8_mpt_md1.h"
typedef struct {
    Atari8MptMd1 expected;
    uint64_t next_cycle,finish_cycle,remaining;
    uint64_t boundary_cycle;
    uint16_t period;
    bool boundary_valid;
    uint64_t half_cycle;
    bool half_valid,fresh_entry,tail_pending,tail_fresh;
    uint8_t tail_y;
    Atari8MptMd1Frame tail_write;
    Atari8MptMd1 tail_stream;
} Atari8MptMd1Clock;
typedef struct {
    Atari8MptMd1Frame write;
    uint64_t cycle;
} Atari8MptMd1TimedFrame;
/* Continuous, uninterrupted MD1 J7-loop timing, in master cycles.
 * entry_cycle is the first LDA CZYSMP cycle boundary, without host JSR cost.
 * Active input must be freshly triggered (position 0, upper nibble next).
 * D8 retains both WSYNC stores; D15 replaces the first with three NOPs.
 * Writes occur five cycles after a scanline boundary, spaced 228/114 cycles.
 * First-write phase includes loop setup and WSYNC's strictly next boundary.
 * finish_cycle includes the final pointer update and RTS (or inactive return).
 * No refresh/DMA stalls, arbitrary IRQ placement, native PLAY timing or PCM.
 * Use boundary/resume below for external interventions at J7; otherwise
 * restart after changes. next rejects externally changed stream state.
 * Clock, stream and output must be distinct. Each next commits them together;
 * errors/EOF leave all unchanged. Overflow of the entire burst is checked
 * before open succeeds. No allocation, I/O or changes to shared sound code. */
Atari8MptResult atari8_mpt_md1_clock_open(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle);
Atari8MptResult atari8_mpt_md1_clock_next(Atari8MptMd1Clock *s,
    Atari8MptMd1 *stream,Atari8MptMd1TimedFrame *out);
/* After a complete byte, report the next J7 entry (after INY and any page
 * update). Unsupported after an upper nibble; EOF after the final byte.
 * Caller may then run music at that boundary, preserving CPU registers.
 * Resume at/after the boundary rebinds a continuing, retriggered or cancelled
 * stream. It preserves current byte position, rephases WSYNC and validates
 * the whole new tail before committing. This pair accepts full-byte/J7
 * checkpoints; the upper-nibble entry is separate below. Other instruction
 * IRQ phases and native PLAY duration remain outside the model. Open stays
 * fresh-trigger-only. */
Atari8MptResult atari8_mpt_md1_clock_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle);
Atari8MptResult atari8_mpt_md1_clock_resume(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle);
typedef enum {
    ATARI8_MD1_HALF_KEEP, ATARI8_MD1_HALF_TRIGGER, ATARI8_MD1_HALF_CANCEL
} Atari8MptMd1HalfChange;
/* Checkpoint immediately after the upper-nibble STA, before the next LDA.
 * X/Y are latched by the interrupted loop. A trigger therefore sends one
 * lower-nibble write to the OLD channel, using the new bank byte at old Y,
 * before J7 restarts the sample. Cancellation still allows this in-flight
 * write. A trigger at Y=255 can skip a page or terminate a one-page sample.
 * change must describe the final controller action (trigger wins over earlier
 * cancellations). An empty-slot trigger reads guest zero-page memory, not a
 * bank byte: unmapped_byte must supply that exact read, otherwise UNSUPPORTED.
 * No fabricated zero, arbitrary-PC IRQ timing or native PLAY duration.
 * Resume does not consume the transient write; next commits its resulting
 * stream state when it emits it. remaining, not stream.active, includes the
 * in-flight write after cancel. Errors preserve clock/stream/output. */
Atari8MptResult atari8_mpt_md1_clock_half_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle);
Atari8MptResult atari8_mpt_md1_clock_resume_half(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle,Atari8MptMd1HalfChange change,
    const uint8_t *unmapped_byte);
/* Checkpoint after the lower-byte LDA (five cycles after the upper STA).
 * A, X and Y must survive the callback. The pending DAC value is the old
 * sample byte already read into A, even after a new/empty trigger. No guest
 * zero-page read is needed here. Bank bytes must remain immutable, as for
 * the stream API. Pointer/page/fresh-J7 transitions match resume_half.
 * These APIs do not execute LDA; the caller must reach this exact checkpoint.
 * Errors leave clock, stream and cycle output unchanged. */
Atari8MptResult atari8_mpt_md1_clock_loaded_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle);
Atari8MptResult atari8_mpt_md1_clock_resume_loaded(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle,Atari8MptMd1HalfChange change);
#endif
