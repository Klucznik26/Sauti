#ifndef ATARI8_MPT_MD2_STACK_H
#define ATARI8_MPT_MD2_STACK_H
#include "atari8_mpt_md2_run.h"
#include "atari8_mpt_stack.h"
typedef Atari8MptStack Atari8MptMd2Stack;
/* Private original MPT 2.4 stack history at instruction/callback boundaries.
 * Explicit initial stack image; NULL selects a defined zero cold image.
 * This does not initialize the CPU or invent the host's calling convention. */
Atari8MptResult atari8_mpt_md2_stack_open(Atari8MptMd2Stack *s,
    const uint8_t initial[256],uint8_t sp);
/* Explicit host setup of a pending RTS destination (no emulated cycles).
 * For direct ASAP INIT 6 entry there is no such host push. */
Atari8MptResult atari8_mpt_md2_stack_enter(Atari8MptMd2Stack *s,uint16_t return_pc);
/* Completed host-call INIT 0/2/3. Records its synthetic RTS frame and
 * INIT 2's internal JSR; restores SP, retaining bytes written below it. */
Atari8MptResult atari8_mpt_md2_stack_init_call(Atari8MptMd2Stack *s,
    unsigned command,uint16_t init_address,uint16_t return_pc);
/* Apply one successful sampler instruction, using its entry context.
 * JSR writes its return address; RTS validates the saved destination and
 * restores SP. Reads see this state BEFORE the instruction; apply only
 * after successful execution. A rejected frame leaves the stack unchanged. */
Atari8MptResult atari8_mpt_md2_stack_step(Atari8MptMd2Stack *s,
    const Atari8MptMd2Exec *entry,const Atari8MptMd2ExecFrame *frame);
/* Apply one successful complete preserving wrapper/PLAY interval. before
 * is the player at entry, frame the completed PLAY. The actual wrapper
 * address matters for its JSR return bytes. All internal calls have
 * returned before this boundary, so temporary PHA bytes overwritten by
 * later JSR are not separately published. No sampler executes inside PLAY.
 * Preserves SP, including entry inside K6. Errors preserve all stack bytes.
 * This is not a trace of intermediate PLAY instructions or a full RAM model.
 * Inputs, stack and outputs must be disjoint; update in chronological order. */
Atari8MptResult atari8_mpt_md2_stack_play(Atari8MptMd2Stack *s,
    const Atari8MptMd2Exec *entry,const Atari8MptMd2Player *before,
    const Atari8MptMd2PlayerFrame *frame,uint16_t play_address,uint16_t wrapper_address);
bool atari8_mpt_md2_stack_read(const Atari8MptMd2Stack *s,uint16_t address,uint8_t *out);
#endif
