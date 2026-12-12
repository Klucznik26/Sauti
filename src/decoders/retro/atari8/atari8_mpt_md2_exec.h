#ifndef ATARI8_MPT_MD2_EXEC_H
#define ATARI8_MPT_MD2_EXEC_H
#include "atari8_mpt_md2_sampler.h"
typedef bool (*Atari8MptMd2GuestRead)(void *context,uint16_t address,
    uint64_t cycle,uint8_t *value);
typedef struct {
    Atari8MptMd2Sampler sampler;
    uint64_t cycle;
    uint16_t pc,pair_address,melody_address,volume_address,return_pc;
    uint8_t a,x,y,flags,mode; /* Full binary-mode P; bit 5 set, decimal flag clear. */
    bool refresh,ntsc,upper_write,lower_write,in_melody,returned;
} Atari8MptMd2Exec;
typedef struct {
    uint64_t begin_cycle,end_cycle;
    uint16_t pc,address;
    uint8_t value;
    bool has_write;
} Atari8MptMd2ExecFrame;
/* Private original MPT 2.4 K2..K8 instruction executor. Start at explicit
 * K2 with an already initialized/triggered sampler and Y=0; neutral A/X
 * and P=$20 may be replaced by the caller's known binary-mode registers. This is not
 * automatic INIT or a song scheduler. No driver binary is loaded.
 * Module/bank are immutable and borrowed; no stack RAM is reconstructed.
 * Physical reads use immutable bank spans first, then a pure guest callback
 * at their final bus cycle. This includes disabled drum loads (LDA D207),
 * not fabricated zeros. volume[16] is the current lookup at each step.
 * Every instruction is a pause boundary, including VCOUNT waits, split
 * cursor updates and separate self-modifying upper/lower drum opcodes.
 * PLAY must preserve CPU registers/flags/PC/internal return PC. Its time
 * can be applied with pause; no callback duration or IRQ entry is inferred.
 * All mutable objects/output must be disjoint; errors preserve them. */
Atari8MptResult atari8_mpt_md2_exec_open(Atari8MptMd2Exec *s,
    const Atari8MptMd2Sampler *sampler,const Atari8MptMd2PairTiming *timing);
Atari8MptResult atari8_mpt_md2_exec_drum_trigger(Atari8MptMd2Exec *s,unsigned instrument);
Atari8MptResult atari8_mpt_md2_exec_pause(Atari8MptMd2Exec *s,uint64_t end_cycle);
Atari8MptResult atari8_mpt_md2_exec_step(Atari8MptMd2Exec *s,
    const uint8_t volume[16],Atari8MptMd2GuestRead read,void *context,
    Atari8MptMd2ExecFrame *out);
#endif
