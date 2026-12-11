#include "atari8_mpt_md1_stream_pcm.h"
#include "atari8_cpu_clock.h"
static bool ready(const Atari8MptMd1Player *p,const Atari8MptPcm *a)
{
    return p&&a&&p->sequence.module&&p->sequence.module==p->instrument.module&&
        p->sequence.module==p->sampler.module&&p->sampler.bank&&a->pcm.clock_units&&
        a->pcm.channels==1&&!a->core.stereo&&a->cycle==a->end_cycle&&a->index==a->count;
}
Atari8MptResult atari8_mpt_md1_stream_pcm_init_timed(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *p,Atari8MptPcm *a,uint16_t init,uint64_t entry,bool refresh,Atari8MptSamplerInitFrame *out)
{
    if(!s||!out||!ready(p,a))return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Player next=*p;Atari8MptPcm audio=*a;Atari8MptMd1PcmStream state={0};
    Atari8MptSamplerInitFrame frame;
    next.sampler.active=false;
    Atari8MptResult r=atari8_mpt_sampler_init_queue(&audio,5,
        next.sampler.bank->variant==ATARI8_MPT_D15?1u:0u,init,entry,refresh,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_md1_clock_open_timed(&state.clock,&next.sampler,frame.end_cycle,refresh);
    if(r!=ATARI8_MPT_OK)return r;
    state.parked=true;state.point=ATARI8_MD1_PCM_ENTRY;state.checkpoint_cycle=frame.end_cycle;
    *s=state;*p=next;*a=audio;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stream_pcm_init(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *p,Atari8MptPcm *a,uint16_t init,uint64_t entry,Atari8MptSamplerInitFrame *out)
{return atari8_mpt_md1_stream_pcm_init_timed(s,p,a,init,entry,false,out);}
Atari8MptResult atari8_mpt_md1_stream_pcm_next(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *p,Atari8MptPcm *a,Atari8MptMd1PcmSlice *out)
{
    if(!s||!out||!ready(p,a)||s->parked)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1PcmStream next=*s;Atari8MptMd1 sample=p->sampler;Atari8MptMd1PcmSlice frame={0};
    Atari8MptResult r=atari8_mpt_md1_clock_next(&next.clock,&sample,&frame.sample);
    if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF)return r;
    frame.has_write=r==ATARI8_MPT_OK;frame.end_cycle=frame.has_write?frame.sample.cycle:next.clock.finish_cycle;
    if(!frame.has_write&&a->cycle>=frame.end_cycle)return ATARI8_MPT_EOF;
    Atari8MptPcmEvent event={frame.sample.cycle,frame.sample.write.address,frame.sample.write.value};
    Atari8MptPcm audio=*a;r=atari8_mpt_pcm_queue(&audio,&event,frame.has_write?1u:0u,frame.end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    *s=next;p->sampler=sample;*a=audio;*out=frame;return ATARI8_MPT_OK;
}
static Atari8MptResult boundary(const Atari8MptMd1Clock *c,const Atari8MptMd1 *p,
    Atari8MptMd1PcmPoint point,uint64_t *out)
{
    switch(point){
    case ATARI8_MD1_PCM_J7:return atari8_mpt_md1_clock_boundary(c,p,out);
    case ATARI8_MD1_PCM_HALF:return atari8_mpt_md1_clock_half_boundary(c,p,out);
    case ATARI8_MD1_PCM_LOADED:return atari8_mpt_md1_clock_loaded_boundary(c,p,out);
    case ATARI8_MD1_PCM_PREPARED:return atari8_mpt_md1_clock_prepared_boundary(c,p,out);
    case ATARI8_MD1_PCM_AFTER_PATCH:case ATARI8_MD1_PCM_BEFORE_DAC:
        return atari8_mpt_md1_clock_sync_boundary(c,p,point==ATARI8_MD1_PCM_AFTER_PATCH?
            ATARI8_MD1_SYNC_AFTER_PATCH:ATARI8_MD1_SYNC_BEFORE_DAC,out);
    case ATARI8_MD1_PCM_BYTE:return atari8_mpt_md1_clock_byte_boundary(c,p,out);
    default:return ATARI8_MPT_BAD_FORMAT;
    }
}
Atari8MptResult atari8_mpt_md1_stream_pcm_loop(Atari8MptMd1PcmStream *s,
    const Atari8MptMd1Player *p,Atari8MptPcm *a,uint16_t init,uint64_t *out)
{
    if(!s||!out||!ready(p,a)||s->parked||s->clock.remaining||
        a->cycle!=s->clock.finish_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Clock checked=s->clock;Atari8MptMd1 sample=p->sampler;Atari8MptMd1TimedFrame ignored;
    if(atari8_mpt_md1_clock_next(&checked,&sample,&ignored)!=ATARI8_MPT_EOF)return ATARI8_MPT_BAD_FORMAT;
    uint64_t duration=13u+(((uint16_t)(init+0x13au)>>8)!=((uint16_t)(init+0x132u)>>8));
    if(s->clock.refresh)duration=sauti_atari8_cpu_clocks((uint32_t)(a->cycle%114u),(uint32_t)duration);
    if(a->cycle>UINT64_MAX-duration)return ATARI8_MPT_LIMIT;
    uint64_t cycle=a->cycle+duration;Atari8MptPcm audio=*a;
    Atari8MptResult r=atari8_mpt_pcm_queue(&audio,NULL,0,cycle);
    if(r!=ATARI8_MPT_OK)return r;
    s->parked=true;s->point=ATARI8_MD1_PCM_ENTRY;s->checkpoint_cycle=cycle;*a=audio;*out=cycle;
    return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stream_pcm_park(Atari8MptMd1PcmStream *s,
    const Atari8MptMd1Player *p,Atari8MptPcm *a,Atari8MptMd1PcmPoint point,uint64_t *out)
{
    if(!s||!out||!ready(p,a)||s->parked)return ATARI8_MPT_BAD_FORMAT;
    uint64_t cycle;Atari8MptResult r=boundary(&s->clock,&p->sampler,point,&cycle);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPcm audio=*a;r=atari8_mpt_pcm_queue(&audio,NULL,0,cycle);
    if(r!=ATARI8_MPT_OK)return r;
    s->parked=true;s->point=point;s->checkpoint_cycle=cycle;*a=audio;*out=cycle;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stream_pcm_play(Atari8MptMd1PcmStream *s,
    Atari8MptMd1Player *p,Atari8MptPcm *a,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *schedule,const uint8_t *unmapped,Atari8MptMd1PlayFrame *out)
{
    if(!s||!schedule||!out||!ready(p,a)||!s->parked||schedule->entry_stall||
        a->cycle<s->checkpoint_cycle)return ATARI8_MPT_BAD_FORMAT;
    if(schedule->play.refresh!=s->clock.refresh)return ATARI8_MPT_UNSUPPORTED;
    if(s->point==ATARI8_MD1_PCM_ENTRY){
        Atari8MptMd1Clock check=s->clock;Atari8MptMd1 sample=p->sampler;Atari8MptMd1TimedFrame ignored;
        if(atari8_mpt_md1_clock_next(&check,&sample,&ignored)!=ATARI8_MPT_EOF)return ATARI8_MPT_BAD_FORMAT;
    }else{
        uint64_t cycle;Atari8MptResult checked=boundary(&s->clock,&p->sampler,s->point,&cycle);
        if(checked!=ATARI8_MPT_OK)return checked;
        if(cycle!=s->checkpoint_cycle)return ATARI8_MPT_BAD_FORMAT;
    }
    Atari8MptMd1PcmStream next=*s;Atari8MptMd1Player player=*p;Atari8MptPcm audio=*a;
    Atari8MptMd1PlaySchedule call=*schedule;Atari8MptMd1PlayFrame frame;
    Atari8MptResult r;
    if(s->point==ATARI8_MD1_PCM_AFTER_PATCH||s->point==ATARI8_MD1_PCM_BEFORE_DAC){
        r=atari8_mpt_md1_clock_play_stall(&s->clock,&p->sampler,s->point==ATARI8_MD1_PCM_AFTER_PATCH?
            ATARI8_MD1_SYNC_AFTER_PATCH:ATARI8_MD1_SYNC_BEFORE_DAC,call.play.entry_cycle,&call.entry_stall);
        if(r!=ATARI8_MPT_OK)return r;
    }
    r=atari8_mpt_md1_play_pcm_step(&player,&audio,bass,&call,&frame);
    if(r==ATARI8_MPT_EOF){p->sequence=player.sequence;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptMd1HalfChange change=frame.frame.triggered?ATARI8_MD1_HALF_TRIGGER:
        (frame.frame.cancelled||frame.frame.music.control.stopped?ATARI8_MD1_HALF_CANCEL:ATARI8_MD1_HALF_KEEP);
    uint64_t entry=audio.end_cycle;
    switch(s->point){
    case ATARI8_MD1_PCM_ENTRY:r=atari8_mpt_md1_clock_open_timed(&next.clock,&player.sampler,entry,s->clock.refresh);break;
    case ATARI8_MD1_PCM_J7:r=atari8_mpt_md1_clock_resume(&next.clock,&player.sampler,entry);break;
    case ATARI8_MD1_PCM_HALF:r=atari8_mpt_md1_clock_resume_half(&next.clock,&player.sampler,entry,change,unmapped);break;
    case ATARI8_MD1_PCM_LOADED:r=atari8_mpt_md1_clock_resume_loaded(&next.clock,&player.sampler,entry,change);break;
    case ATARI8_MD1_PCM_PREPARED:r=atari8_mpt_md1_clock_resume_prepared(&next.clock,&player.sampler,entry,change);break;
    case ATARI8_MD1_PCM_AFTER_PATCH:case ATARI8_MD1_PCM_BEFORE_DAC:
        r=atari8_mpt_md1_clock_resume_sync(&next.clock,&player.sampler,entry,change,
            s->point==ATARI8_MD1_PCM_AFTER_PATCH?ATARI8_MD1_SYNC_AFTER_PATCH:ATARI8_MD1_SYNC_BEFORE_DAC);break;
    case ATARI8_MD1_PCM_BYTE:r=atari8_mpt_md1_clock_resume_byte(&next.clock,&player.sampler,entry,change);break;
    default:return ATARI8_MPT_BAD_FORMAT;
    }
    if(r!=ATARI8_MPT_OK)return r;
    next.parked=false;*s=next;*p=player;*a=audio;*out=frame;return ATARI8_MPT_OK;
}
