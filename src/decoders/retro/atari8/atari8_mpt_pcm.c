#include "atari8_mpt_pcm.h"
#include "atari8_core_pcm.h"
Atari8MptResult atari8_mpt_pcm_seed(Atari8MptPcm *s,const Atari8Core *core,
    const Atari8Pcm *pcm,uint64_t cycle,bool nonlinear)
{
    if (!s || !core || !pcm || core->stereo || pcm->channels!=1 ||
        pcm->rate<8000u || pcm->rate>192000u || !pcm->clock_units ||
        !pcm->cycle_units || pcm->cycle_units>pcm->clock_units ||
        pcm->phase>=pcm->clock_units) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptPcm next={0};next.core=*core;next.pcm=*pcm;
    next.cycle=next.end_cycle=cycle;next.nonlinear=nonlinear;
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_pcm_open(Atari8MptPcm *s,uint32_t rate,bool ntsc,
    bool dc_block,bool nonlinear)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8Core core;Atari8Pcm pcm;atari8_core_reset(&core,ntsc,false);
    bool ok=ntsc ? atari8_pcm_init_ntsc_exact(&pcm,rate,1,dc_block)
        : atari8_pcm_init(&pcm,core.pokey[0].clock_hz,rate,1,dc_block);
    if (!ok) return ATARI8_MPT_UNSUPPORTED;
    atari8_pcm_set_band_limited(&pcm,dc_block);
    return atari8_mpt_pcm_seed(s,&core,&pcm,0,nonlinear);
}
Atari8MptResult atari8_mpt_pcm_queue(Atari8MptPcm *s,
    const Atari8MptPcmEvent *events,size_t count,uint64_t end_cycle)
{
    if (!s || !s->pcm.clock_units || (count && !events) ||
        count>ATARI8_MPT_PCM_EVENTS || s->cycle!=s->end_cycle || s->index!=s->count ||
        end_cycle<s->cycle) return ATARI8_MPT_BAD_FORMAT;
    Atari8Core checked=s->core;uint64_t last=s->cycle;
    for(size_t i=0;i<count;i++){
        if (events[i].cycle<last || (i && events[i].cycle==last) ||
            events[i].cycle>end_cycle || !atari8_core_write(&checked,events[i].address,events[i].value))
            return ATARI8_MPT_BAD_FORMAT;
        last=events[i].cycle;
    }
    uint64_t delta=end_cycle-s->cycle,den=s->pcm.clock_units,units=s->pcm.cycle_units;
    uint64_t whole=delta/den,tail=((delta%den)*units+s->pcm.phase)/den;
    if (whole>UINT64_MAX/units || whole*units>UINT64_MAX-tail ||
        s->position>UINT64_MAX-(whole*units+tail)) return ATARI8_MPT_LIMIT;
    s->end_position=s->position+whole*units+tail;s->end_cycle=end_cycle;
    s->count=(unsigned)count;s->index=0;
    for(size_t i=0;i<count;i++)s->events[i]=events[i];
    return ATARI8_MPT_OK;
}
static void apply_events(Atari8MptPcm *s)
{
    while(s->index<s->count && s->events[s->index].cycle==s->cycle){
        const Atari8MptPcmEvent *e=&s->events[s->index++];
        (void)atari8_core_write(&s->core,e->address,e->value);
    }
}
Atari8MptResult atari8_mpt_pcm_read(Atari8MptPcm *s,int16_t (*out)[2],
    size_t capacity,size_t *produced)
{
    if (produced) *produced=0;
    if (!s || !produced || !s->pcm.clock_units || (capacity && !out) ||
        capacity>SIZE_MAX/sizeof(*out)) return ATARI8_MPT_BAD_FORMAT;
    if (!capacity) return ATARI8_MPT_OK;
    apply_events(s);
    while(s->cycle<s->end_cycle){
        int16_t frame[2];
        bool ready;
        if(s->nonlinear){
            /* Up to the next register write; past events never remain. */
            uint64_t left=s->end_cycle-s->cycle;
            if(s->index<s->count && s->events[s->index].cycle-s->cycle<left)left=s->events[s->index].cycle-s->cycle;
            s->cycle+=atari8_core_pcm_run(&s->core,&s->pcm,left>UINT32_MAX?UINT32_MAX:(uint32_t)left,1.0,frame,&ready);
        }else{
            uint8_t level[2];atari8_core_levels(&s->core,level);
            ready=atari8_pcm_feed(&s->pcm,level,frame);
            atari8_core_step(&s->core,1);++s->cycle;
        }
        apply_events(s);
        if(ready){
            out[*produced][0]=frame[0];out[*produced][1]=frame[1];++*produced;++s->position;
            /* Drain the fractional tail when this interval's final complete
             * PCM frame was emitted, even if the caller buffer is now full. */
            if(*produced==capacity && s->position<s->end_position) return ATARI8_MPT_OK;
        }
    }
    return ATARI8_MPT_EOF;
}
