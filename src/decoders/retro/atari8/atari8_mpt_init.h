#ifndef ATARI8_MPT_INIT_H
#define ATARI8_MPT_INIT_H
#include "atari8_mpt_pcm.h"
/* INIT 0's final ADC #$80 sets V from the wrapped module-low + $40.
 * INIT 3/2 and sampler INIT 5/6 preserve it. This is only the inherited
 * overflow bit, not a complete CPU context or a change to exec_open's
 * explicit cold-entry contract. */
static inline uint8_t atari8_mpt_init_overflow(uint16_t module_address)
{return (uint8_t)(((module_address+0x40u)&0x80u)?0x40u:0);}
typedef struct {
    Atari8MptPcmEvent writes[9];
    uint64_t end_cycle;
} Atari8MptInitFrame;
/* Original MPT 2.4 INIT commands 0 (module), 1 (stop), 2 (start).
 * Sound-side plan: nine descending zero writes plus complete call time.
 * Module address affects command-0 carry and indexed-read timing. INIT is
 * the actual dispatch address in an otherwise unmodified code layout;
 * relocations may change branch and table page crossings. No DMA/refresh,
 * host JSR or interrupt overhead. Other commands are unsupported.
 * Does not patch guest RAM, select a sample bank, or change engine state.
 * Use engine_open for fresh native MPT/MPD control/instrument state.
 * No allocation; errors leave output unchanged. */
Atari8MptResult atari8_mpt_init_plan(unsigned command,uint16_t module_address,
    uint16_t init_address,uint64_t entry_cycle,Atari8MptInitFrame *out);
/* Queue the whole sound-side INIT interval, including time before/after
 * writes. Requires drained audio and entry >= current cycle. Copies events;
 * queue and frame commit together, with no imported CPU hardware state.
 * Audio state and output frame must occupy disjoint storage. */
Atari8MptResult atari8_mpt_init_queue(Atari8MptPcm *audio,unsigned command,
    uint16_t module_address,uint16_t init_address,uint64_t entry_cycle,
    Atari8MptInitFrame *out);
/* As queue above, but each bus write and return includes the headless
 * machine's nine refresh slots per 114 master clocks. No video DMA/IRQ. */
Atari8MptResult atari8_mpt_init_queue_refresh(Atari8MptPcm *audio,unsigned command,
    uint16_t module_address,uint16_t init_address,uint64_t entry_cycle,
    Atari8MptInitFrame *out);
typedef enum {
    ATARI8_MPT_INIT_RETURN, ATARI8_MPT_INIT_MD1_J7, ATARI8_MPT_INIT_MD2_K2
} Atari8MptSamplerInitBoundary;
typedef struct {
    Atari8MptPcmEvent write; /* Only command 6 emits a POKEY write. */
    uint64_t end_cycle;
    uint16_t next_address; /* 0 after RTS, otherwise first loop opcode. */
    unsigned write_count;
    Atari8MptSamplerInitBoundary boundary;
} Atari8MptSamplerInitFrame;
/* Original INIT dispatch commands 3 (set borrowed bank pointer), 5 (MD1
 * loop entry), 6 (MD2 loop entry), 7 (disable sampler). x is original X:
 * command 5 selects D8 when even, D15 when odd. Commands 3/7 end after RTS;
 * command 5 stops BEFORE J7's first opcode, after K1's JSR, and command 6
 * BEFORE K2's first opcode. They are blocking loops, not completed calls.
 * Predicts sound-side time/write only: no guest RAM, bank binding, controller
 * mode mutation, sample execution, interrupts or WSYNC. Command 6 writes
 * D207=$18; other commands retain all POKEY latches. Command 4 (audition)
 * and other commands are unsupported. Optional headless refresh uses the
 * shared NASM clock. INIT address describes the unmodified MPT 2.4 layout.
 * All timing starts at INIT, excluding host JSR. Errors preserve output. */
Atari8MptResult atari8_mpt_sampler_init_plan(unsigned command,uint8_t x,
    uint16_t init_address,uint64_t entry_cycle,bool refresh,
    Atari8MptSamplerInitFrame *out);
/* Queue only the initialization prefix up to the boundary above. Requires
 * drained audio; queue/output commit together, with disjoint storage. Caller
 * must apply corresponding native controller changes and schedule the loop
 * from end_cycle; draining this queue alone does not play an MD1/MD2 song. */
Atari8MptResult atari8_mpt_sampler_init_queue(Atari8MptPcm *audio,unsigned command,
    uint8_t x,uint16_t init_address,uint64_t entry_cycle,bool refresh,
    Atari8MptSamplerInitFrame *out);
typedef struct {
    Atari8MptPcmEvent writes[9];
    uint64_t return_cycle,end_cycle;
    unsigned write_count;
} Atari8MptFramedInitFrame;
/* Cold framed INIT 0/3/2 entered through the player-base JMP vector.
 * Own headless ANTIC bus clock, not ASAP's coarser instruction refresh.
 * Includes native RTS, then parked hardware time to the PAL/NTSC frame end.
 * entry must be an absolute frame boundary; no CPU, RAM/stack changes,
 * implicit muting or PCM-origin reset. Queue/output commit together. */
Atari8MptResult atari8_mpt_framed_init_queue(Atari8MptPcm *audio,unsigned command,
    uint16_t module_address,uint16_t player_address,uint64_t entry_cycle,bool ntsc,
    Atari8MptFramedInitFrame *out);
#endif
