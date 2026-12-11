#ifndef ATARI8_MPT_MD1_CLOCK_H
#define ATARI8_MPT_MD1_CLOCK_H
#include "atari8_mpt_md1.h"
typedef struct {
    Atari8MptMd1 expected;
    uint64_t next_cycle,finish_cycle,remaining;
    uint64_t boundary_cycle;
    uint16_t period;
    bool boundary_valid,refresh;
    uint64_t half_cycle,tail_next_cycle,byte_cycle;
    bool half_valid,fresh_entry,tail_pending,tail_fresh,byte_valid;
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
 * Writes end at scanline phase 109, spaced 228/114 cycles.
 * First-write phase includes loop setup, RDY delay and the 103/104 deadline.
 * finish_cycle includes the final pointer update and RTS (or inactive return).
 * No refresh/DMA stalls, arbitrary IRQ placement, native PLAY timing or PCM.
 * Use boundary/resume below for external interventions at J7; otherwise
 * restart after changes. next rejects externally changed stream state.
 * Clock, stream and output must be distinct. Each next commits them together;
 * errors/EOF leave all unchanged. Overflow of the entire burst is checked
 * before open succeeds. No allocation, I/O or changes to shared sound code. */
Atari8MptResult atari8_mpt_md1_clock_open(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle);
/* Optional headless ANTIC refresh (slots 25,29,...,57). Uses the shared
 * CPU-clock kernel for the first burst prefix and WSYNC bus accesses.
 * D15 may lose the free read to refresh: upper DAC writes can end at
 * h=110; lower writes re-lock to h=109. Per-half timing includes page ends.
 * Open requires a fresh burst; all boundary/resume APIs retain its profile.
 * Refreshed pointer tails, in-flight writes and pending WSYNC are included.
 * No arbitrary-PC interrupt entry or automatic IRQ scheduling. */
Atari8MptResult atari8_mpt_md1_clock_open_timed(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle,bool refresh);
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
/* After the following ORA #$10: A holds the final DAC byte, seven cycles
 * after the upper STA. Same register/bank requirements and state transitions
 * as resume_loaded, but only 4 D8 / 10 D15 cycles remain before first WSYNC.
 * This checkpoint precedes the D8 STA / D15 three-NOP patch; it is not a
 * checkpoint after WSYNC. The caller must preserve A/X/Y/P across music. */
Atari8MptResult atari8_mpt_md1_clock_prepared_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle);
Atari8MptResult atari8_mpt_md1_clock_resume_prepared(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle,Atari8MptMd1HalfChange change);
typedef enum {
    ATARI8_MD1_SYNC_AFTER_PATCH, /* D8: first WSYNC store done; D15: three NOPs done. */
    ATARI8_MD1_SYNC_BEFORE_DAC   /* Second WSYNC store done; next instruction is STA AUDC,X. */
} Atari8MptMd1SyncPoint;
/* Known checkpoint RDY contribution to an immediate PLAY call. PLAY starts
 * with consecutive reads: the first may use WSYNC's one free cycle, then
 * the outstanding window stalls its next read. Returns only the extra
 * master cycles beyond the selected profile's first two CPU reads.
 * PLAY must map those two reads first, add this delay, then map its remaining
 * CPU cycles from the resulting phase (not add a stall after full refresh).
 * entry_cycle must be at/after this checkpoint. AFTER_PATCH in D15 has no
 * pending WSYNC. No generic IRQ/arbitrary-PC/HALT model. Errors preserve out. */
Atari8MptResult atari8_mpt_md1_clock_play_stall(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,Atari8MptMd1SyncPoint point,
    uint64_t entry_cycle,uint32_t *out);
/* Later checkpoints with the DAC byte already in A. The caller must reach
 * the exact PC, preserve A/X/Y/P and keep bank bytes immutable.
 * AFTER_PATCH has one remaining WSYNC in both modes. BEFORE_DAC has none:
 * its pending write is entry_cycle+5 only after the pending RDY window ends.
 * The following J7 entry realigns future writes, without repeating a WSYNC
 * store which completed before music. Pending RDY can still delay the next
 * read. No interrupts inside an already suspended CPU read are modeled.
 * Same transient byte/channel/page rules and transactional errors as above. */
Atari8MptResult atari8_mpt_md1_clock_sync_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,Atari8MptMd1SyncPoint point,uint64_t *cycle);
Atari8MptResult atari8_mpt_md1_clock_resume_sync(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry_cycle,Atari8MptMd1HalfChange change,
    Atari8MptMd1SyncPoint point);
/* Immediately after a real lower STA, before INY/pointer/page update.
 * Also valid for the final byte, although the logical stream is already EOF.
 * A transient lower write created by resume_half/sync is not accepted here.
 * Resume executes the pending pointer tail in the model and atomically
 * commits BOTH stream and clock, with no additional DAC write. At old Y=255
 * a new trigger advances its NEW pointer, skipping/ending its first page.
 * Preserve A/X/Y/P during music; supply its final trigger/cancel/keep action.
 * Logical EOF can precede physical CZYSMP clearing at this checkpoint.
 * Native controller actions depend on ownership, not that early EOF flag.
 * This API still does not model arbitrary IRQ placement or ISR duration. */
Atari8MptResult atari8_mpt_md1_clock_byte_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle);
Atari8MptResult atari8_mpt_md1_clock_resume_byte(Atari8MptMd1Clock *s,
    Atari8MptMd1 *stream,uint64_t entry_cycle,Atari8MptMd1HalfChange change);
#endif
