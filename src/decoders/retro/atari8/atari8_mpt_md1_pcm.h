#ifndef ATARI8_MPT_MD1_PCM_H
#define ATARI8_MPT_MD1_PCM_H
#include "atari8_mpt_md1_clock.h"
#include "atari8_core.h"
#include "atari8_pcm.h"
typedef struct {
    Atari8MptMd1 stream;
    Atari8MptMd1Clock clock;
    Atari8MptMd1TimedFrame pending;
    Atari8Core core;
    Atari8Pcm pcm;
    uint64_t cycle,end_cycle,position,length;
    uint8_t note,channel;
    bool ntsc,dc_block,has_pending;
} Atari8MptMd1Pcm;
/* Single MD1 sample audition, not a complete MD1 song decoder. Requires an
 * MD1 module and D8/D15 bank, borrowing immutable inputs. Starts a fresh J7
 * burst at cycle 0 on a clean mono POKEY; no other instruments/music IRQs.
 * Uses linear digital POKEY sum and the shared PCM integrator, optionally
 * DC-blocked, at 8000..192000 Hz. NTSC uses exact 1789772.5 Hz integration.
 * Writes apply AFTER their bus cycle; no EOF zero/fade or partial-frame pad.
 * Complete PCM frames through J7 return are included; length is exact floor.
 * Last successful read drains the remaining fractional tail; zero-frame
 * bursts are drained by open. EOF leaves state/output unchanged. Open/read/
 * seek failures are transactional; seek replays exactly from a clean start.
 * No allocation, I/O, native CPU, public adapter or song/interrupt scheduler. */
Atari8MptResult atari8_mpt_md1_pcm_open(Atari8MptMd1Pcm *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,uint8_t note,unsigned channel,
    uint32_t rate,bool ntsc,bool dc_block);
/* Same audition with optional headless refresh. Seek retains this profile. */
Atari8MptResult atari8_mpt_md1_pcm_open_timed(Atari8MptMd1Pcm *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,uint8_t note,unsigned channel,
    uint32_t rate,bool ntsc,bool dc_block,bool refresh);
Atari8MptResult atari8_mpt_md1_pcm_next(Atari8MptMd1Pcm *s,int16_t out[2]);
Atari8MptResult atari8_mpt_md1_pcm_seek(Atari8MptMd1Pcm *s,uint64_t position);
#endif
