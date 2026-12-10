#ifndef ATARI8_MPT_ENGINE_PCM_H
#define ATARI8_MPT_ENGINE_PCM_H
#include "atari8_mpt_engine.h"
#include "atari8_mpt_pcm.h"
typedef struct {
    uint64_t first_write_cycle,end_cycle;
    uint16_t play_address,bass_low_address,bass_high_address;
} Atari8MptEngineTiming;
/* Private MPT/MPD engine-to-PCM bridge. The caller supplies the first bus
 * write's absolute ending edge, end of the interval, original PLAY layout
 * and RANDOM/bass inputs. Relative write timing is raw CPU time, without
 * refresh. Use the autonomous PLAY scheduler for refreshed bus timing.
 * Does NOT predict first-write latency, INIT, IRQ or RANDOM read times.
 * Drain audio before the next call via atari8_mpt_pcm_read. Successful calls
 * publish engine, queue and frame together. Failures leave all unchanged;
 * EOF may update only finite sequence-end metadata, as engine_step does.
 * Borrowed module/table lifetimes and disjoint-state requirements apply.
 * No allocation, I/O, CPU execution, public decoder or song scheduler. */
Atari8MptResult atari8_mpt_engine_pcm_step(Atari8MptEngine *engine,
    Atari8MptPcm *audio,const uint8_t random[4],const Atari8MptBassTable *bass,
    const Atari8MptEngineTiming *timing,Atari8MptEngineFrame *out);
#endif
