#ifndef ATARI8_MPT_INIT_H
#define ATARI8_MPT_INIT_H
#include "atari8_mpt_pcm.h"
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
#endif
