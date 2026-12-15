#ifndef ATARI8_MPT_MD1_EXEC_H
#define ATARI8_MPT_MD1_EXEC_H
#include "atari8_mpt.h"
/* Private MPT 2.4 mode-1 sampler, stopped at real instruction boundaries.
 * Start after canonical INIT 5 (X=0 for D8 / 1 for D15, Y=0) reaches
 * J7, with its native INIT timing. The dispatcher leaves sampler Y=5.
 * Complete D8/D15 J7 and K1 paths, including page tails and inactive polling.
 * The bank is immutable and borrowed. Missing physical reads require a pure
 * guest callback; NULL never supplies fabricated RAM. No CPU/ROM import.
 * Flags retain full binary-mode P (U set, B/D clear). Cold INIT 5 uses
 * P=$24 for D8 / $25 for D15; a caller with another known I/V state
 * must set it explicitly before execution. PLAY must preserve
 * A/X/Y/flags/PC; trigger/cancel/stop update the shared driver RAM separately.
 * pause advances host-owned callback time without executing the sampler and
 * keeps pending WSYNC windows. All failures preserve state and output;
 * callbacks must not mutate model state. This is not yet a periodic player,
 * arbitrary 6502 interpreter, hardware IRQ entry or public decoder. */
typedef bool (*Atari8MptMd1GuestRead)(void *context,uint16_t address,
    uint64_t cycle,uint8_t *value);
typedef struct {
    const Atari8MptBank *bank;
    uint64_t cycle,wsync_start[2],wsync_end[2];
    uint16_t init_address,pc;
    uint8_t a,x,y,flags,pointer_page,end_page,active,write_offset,mode;
    bool refresh,returned;
} Atari8MptMd1Exec;
typedef struct {
    uint64_t begin_cycle,end_cycle;
    uint16_t pc,address;
    uint8_t value;
    bool has_write;
} Atari8MptMd1ExecFrame;
Atari8MptResult atari8_mpt_md1_exec_open(Atari8MptMd1Exec *s,
    const Atari8MptBank *bank,uint16_t init_address,uint64_t entry,bool refresh);
Atari8MptResult atari8_mpt_md1_exec_trigger(Atari8MptMd1Exec *s,uint8_t note,unsigned channel);
Atari8MptResult atari8_mpt_md1_exec_cancel(Atari8MptMd1Exec *s);
Atari8MptResult atari8_mpt_md1_exec_stop(Atari8MptMd1Exec *s);
Atari8MptResult atari8_mpt_md1_exec_pause(Atari8MptMd1Exec *s,uint64_t end_cycle);
/* Host callback prologue/epilogue clock, like a preserving 6502 wrapper:
 * PHP/PHA/TXA/PHA/TYA/PHA/JSR, then PLA/TAY/PLA/TAX/PLA/RTI.
 * Host pushes the return PC without modeled CPU cycles. This is an explicit
 * player profile, not hardware IRQ entry. Queries preserve the sampler;
 * return_cycle is the native PLAY RTS ending edge. */
Atari8MptResult atari8_mpt_md1_exec_call_entry(const Atari8MptMd1Exec *s,uint64_t *out);
Atari8MptResult atari8_mpt_md1_exec_call_return(const Atari8MptMd1Exec *s,
    uint64_t return_cycle,uint64_t *out);
Atari8MptResult atari8_mpt_md1_exec_step(Atari8MptMd1Exec *s,
    Atari8MptMd1GuestRead read,void *context,Atari8MptMd1ExecFrame *out);
#endif
