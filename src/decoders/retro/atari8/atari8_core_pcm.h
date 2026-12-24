#ifndef ATARI8_CORE_PCM_H
#define ATARI8_CORE_PCM_H
#include "atari8_core.h"
#include "atari8_pcm.h"
#include "atari8_pokey_quiet_kernel.h"
/* Render up to `cycles` clocks without register writes, stopping after the
 * clock which completes a frame. Returns the clocks done. The same result as
 * feeding atari8_pcm_pokey_dac() levels and stepping clock by clock, but the
 * level is held over all clocks on which the chips cannot change it. */
static inline uint32_t atari8_pokey_pcm_run(Atari8Pokey *first,Atari8Pokey *second,
    Atari8Pcm *pcm,uint32_t cycles,double gain,int16_t frame[2],bool *ready)
{
    const uint32_t room=atari8_pcm_cycles_to_frame(pcm);
    if (cycles>room) cycles=room;
    uint32_t left=cycles; *ready=false;
    while (left) {
        uint16_t level[2]={atari8_pcm_pokey_dac(first),0};
        uint32_t run=atari8_pokey_quiet(first,left);
        if (!run) { atari8_pokey_step_full(first,1u); run=1u; }
        left-=run;
        if (!second) { *ready=atari8_pcm_feed_u16_run(pcm,level,run,gain,frame); continue; }
        while (run) {
            level[1]=atari8_pcm_pokey_dac(second);
            uint32_t part=atari8_pokey_quiet(second,run);
            if (!part) { atari8_pokey_step_full(second,1u); part=1u; }
            run-=part; *ready=atari8_pcm_feed_u16_run(pcm,level,part,gain,frame);
        }
    }
    return cycles;
}
static inline uint32_t atari8_core_pcm_run(Atari8Core *core,Atari8Pcm *pcm,
    uint32_t cycles,double gain,int16_t frame[2],bool *ready)
{ return atari8_pokey_pcm_run(&core->pokey[0],core->stereo ? &core->pokey[1] : NULL,pcm,cycles,gain,frame,ready); }
#endif
