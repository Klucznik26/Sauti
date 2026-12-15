#ifndef ATARI8_MPT_MD1_STACK_H
#define ATARI8_MPT_MD1_STACK_H
#include "atari8_mpt_md1_run.h"
#include "atari8_mpt_stack.h"
typedef Atari8MptStack Atari8MptMd1Stack;
/* Private original MPT 2.4 stack history. NULL initial selects the explicit
 * zero cold image. No CPU execution, arbitrary IRQ or default host profile. */
Atari8MptResult atari8_mpt_md1_stack_open(Atari8MptMd1Stack *s,const uint8_t initial[256],uint8_t sp);
/* Completed host INIT 0/2/3 with a synthetic RTS destination. Retains the
 * internal INIT 2 JSR residue while restoring SP. */
Atari8MptResult atari8_mpt_md1_stack_init_call(Atari8MptMd1Stack *s,unsigned command,
    uint16_t init_address,uint16_t return_pc);
/* Host-called INIT 5 has reached its first J7. Pushes the pending outer
 * host RTS and K1 JSR frames; the NOPY frame was overwritten by K1.
 * The current terminal sampler profile requires return_pc=$FFFF. */
Atari8MptResult atari8_mpt_md1_stack_sampler(Atari8MptMd1Stack *s,uint16_t init_address,uint16_t return_pc);
/* Apply AFTER successful instruction execution. JSR writes its return;
 * RTS validates the real destination. Other instructions preserve storage.
 * A failed operation preserves SP and every byte. */
Atari8MptResult atari8_mpt_md1_stack_step(Atari8MptMd1Stack *s,
    const Atari8MptMd1Exec *entry,const Atari8MptMd1ExecFrame *frame);
/* Completed preserving PHP/PHA/TXA/PHA/TYA/PHA/JSR + PLAY + restore/RTI.
 * Records final stack bytes, including nested PLAY calls, at the boundary;
 * the sampler never executes during PLAY. before is the entry player.
 * Wrapper and PLAY addresses are explicit. Inputs/output must not alias. */
Atari8MptResult atari8_mpt_md1_stack_play(Atari8MptMd1Stack *s,
    const Atari8MptMd1Exec *entry,const Atari8MptMd1Player *before,
    const Atari8MptMd1PlayerFrame *frame,uint16_t play_address,uint16_t wrapper_address);
bool atari8_mpt_md1_stack_read(const Atari8MptMd1Stack *s,uint16_t address,uint8_t *out);
#endif
