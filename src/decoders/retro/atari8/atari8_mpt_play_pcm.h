#ifndef ATARI8_MPT_PLAY_PCM_H
#define ATARI8_MPT_PLAY_PCM_H
#include "atari8_mpt_engine_pcm.h"
#include "atari8_mpt_control_clock.h"
#include "atari8_mpt_random_clock.h"
typedef struct {
    uint64_t entry_cycle,interval_end; /* interval_end=0: drain through RTS. */
    uint16_t play_address,bass_low_address,bass_high_address;
    bool refresh; /* Display-disabled ANTIC refresh, nine stalls per line. */
} Atari8MptPlaySchedule;
typedef struct {
    Atari8MptEngineFrame frame;
    uint64_t first_write_cycle,return_cycle,random_cycle[4];
    uint8_t random[4]; /* Zero for channels without a RANDOM read. */
} Atari8MptPlayFrame;
/* Private original MPT 2.4 mode-0 native PLAY-to-PCM scheduler. No CPU,
 * observed timestamps or external RANDOM bytes. Pass drained audio, clock
 * initialized to zero after INIT 0/2, live explicit bass tables and original
 * code layout. Predicts writes, RANDOM reads and RTS, queues the whole call
 * plus optional idle tail. interval_end must cover RTS; entry may follow the
 * previous interval. Drain via atari8_mpt_pcm_read before calling again.
 * Inputs/output must be disjoint; all changes commit together. EOF may only
 * publish finite sequence-end metadata. Optional headless refresh maps every
 * write/read/RTS independently from entry, without accumulating rounding.
 * No video DMA/WSYNC/IRQ/host JSR, automatic
 * INIT, whole-song scheduling, seek API or active MD1/MD2 sampler support.
 * Explicit engine_open_mode0 also permits MD1/MD2 BEFORE sampler INIT 5/6;
 * it does not schedule those INITs or infer their interruption/transition. */
Atari8MptResult atari8_mpt_play_pcm_step(Atari8MptEngine *engine,
    Atari8MptControlClock *clock,Atari8MptPcm *audio,
    const Atari8MptBassTable *bass,const Atari8MptPlaySchedule *schedule,
    Atari8MptPlayFrame *out);
/* Same PLAY planner, but advances only the minimal RANDOM timeline through
 * all writes and the optional idle tail. Metadata analysis: no waveform,
 * integrator or PCM. Exact call timings, including RANDOM-dependent state,
 * are retained. The cycle pointer is the start of the drained interval.
 * Errors preserve every argument; EOF publishes only sequence end metadata.
 * This cannot be used to resume audible playback from the resulting state. */
Atari8MptResult atari8_mpt_play_time_step(Atari8MptEngine *engine,
    Atari8MptControlClock *clock,Atari8MptRandomClock *random,uint64_t *cycle,
    const Atari8MptBassTable *bass,const Atari8MptPlaySchedule *schedule,
    Atari8MptPlayFrame *out);
#endif
