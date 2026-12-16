#include "atari8_mpt_md2_run.h"
#include "atari8_antic.h"
#include "atari8_cpu_clock.h"
static bool cpu_time(uint64_t *cycle,unsigned count,bool refresh)
{
    uint64_t delta=refresh?sauti_atari8_cpu_clocks((uint32_t)(*cycle%114u),count):count;
    if(*cycle>UINT64_MAX-delta)return false;
    *cycle+=delta;return true;
}
Atari8MptResult atari8_mpt_md2_run_open(Atari8MptMd2Run *s,
    const Atari8MptMd2Exec *entry,uint16_t dac,uint64_t first,unsigned scanlines)
{
    if(!s||!entry||!scanlines||scanlines>65535u||first<entry->cycle||
       entry->mode!=2u||(entry->flags&16u)||(uint32_t)dac+256u>65536u||
       entry->pair_address<0x82au||
       (uint32_t)entry->pair_address+72u!=entry->melody_address)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Run next={0};next.sampler=*entry;
    Atari8MptResult r=atari8_mpt_md2_exec_pause(&next.sampler,entry->cycle);
    if(r!=ATARI8_MPT_OK)return r;
    next.next_play=first;next.period=(uint64_t)scanlines*114u;
    next.dac_address=dac;*s=next;return ATARI8_MPT_OK;
}
typedef struct {
    const Atari8MptMd2Run *run;
    const Atari8MptPcm *audio;
    Atari8MptMd2GuestRead read;
    void *context;
} Guest;
static bool guest(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{
    const Guest *g=context;
    if((address&0xff00u)==0xd200u){
        if(cycle<g->audio->cycle||cycle==UINT64_MAX)return false;
        Atari8Core core=g->audio->core;uint64_t remaining=cycle+1u-g->audio->cycle;
        while(remaining){uint32_t n=remaining>UINT32_MAX?UINT32_MAX:(uint32_t)remaining;
            atari8_core_step(&core,n);remaining-=n;}
        if(atari8_core_read(&core,address,value))return true;
    }
    if((address&0xff0fu)==0xd40bu){
        *value=(uint8_t)atari8_antic_vcount(cycle,g->run->sampler.ntsc);return true;
    }
    if(address==(uint16_t)(g->run->sampler.pair_address-0x1cu)){
        *value=0x18;return true;
    }
    return g->read&&g->read(g->context,address,cycle,value);
}
Atari8MptResult atari8_mpt_md2_run_next(Atari8MptMd2Run *s,
    Atari8MptMd2Player *p,Atari8MptPcm *a,
    const Atari8MptMd2Tables *tables,const Atari8MptBassTable *bass,
    const Atari8MptMd2PlaySchedule *profile,
    Atari8MptMd2GuestRead read,void *context,Atari8MptMd2RunFrame *out)
{
    if(!s||!p||!a||!profile||!out||!s->period||s->period%114u||
       s->period>65535u*114u||!p->control.sequence.module||
       p->control.sequence.module!=p->instrument.module||
       p->control.sequence.module!=p->control.sampler.melody.module||
       p->control.sequence.module!=p->control.sampler.drum.module||
       p->control.sequence.module!=s->sampler.sampler.melody.module||
       p->control.sequence.module!=s->sampler.sampler.drum.module||
       p->control.sampler.melody.bank!=s->sampler.sampler.melody.bank||
       p->control.sampler.drum.bank!=s->sampler.sampler.drum.bank||
       a->cycle!=s->sampler.cycle||a->cycle!=a->end_cycle||a->index!=a->count||
       !a->pcm.clock_units||a->pcm.channels!=1||a->core.stereo||
       profile->play.entry_cycle||profile->play.interval_end||
       (uint32_t)profile->play.play_address+0x82au!=s->sampler.pair_address||
       profile->control.bank!=s->sampler.sampler.melody.bank||
       s->music_stopped!=(s->sampler.mode==0u)||
       (s->sampler.flags&16u)||!p->control.volume_ready||p->control.volume_level>=16u||
       (uint32_t)s->dac_address+256u>65536u||
       s->sampler.volume_address!=(uint32_t)s->dac_address+p->control.volume_level*16u)
        return ATARI8_MPT_BAD_FORMAT;
    if(profile->play.refresh!=s->sampler.refresh||
       a->core.pokey[0].clock_hz!=(s->sampler.ntsc?1789773u:1773447u))
        return ATARI8_MPT_UNSUPPORTED;
    if(s->sampler.returned)return ATARI8_MPT_EOF;
    Atari8MptMd2Run next=*s;Atari8MptMd2Player player=*p;Atari8MptPcm audio=*a;
    Atari8MptMd2RunFrame frame={0};Atari8MptResult r;
    r=atari8_mpt_md2_exec_pause(&next.sampler,next.sampler.cycle);
    if(r!=ATARI8_MPT_OK)return r;
    if(s->stop_before_outer_rts&&s->music_stopped&&!s->sampler.mode&&
       !s->sampler.in_melody&&!player.control.sequence.playing&&
       player.control.sequence.end_reason==ATARI8_MPT_ENDED_STOP&&
       s->sampler.pc==(uint16_t)(s->sampler.pair_address+71u))return ATARI8_MPT_EOF;
    if(!s->music_stopped&&s->sampler.cycle>=s->next_play){
        if(s->next_play>UINT64_MAX-s->period)return ATARI8_MPT_LIMIT;
        Atari8MptMd2PlaySchedule call=*profile;call.play.entry_cycle=s->sampler.cycle;
        if(!cpu_time(&call.play.entry_cycle,22u,s->sampler.refresh))return ATARI8_MPT_LIMIT;
        player.control.sampler=next.sampler.sampler;
        r=atari8_mpt_md2_play_pcm_step(&player,&audio,tables,bass,&call,&frame.music);
        if(r==ATARI8_MPT_EOF){p->control.sequence=player.control.sequence;return r;}
        if(r!=ATARI8_MPT_OK)return r;
        frame.end_cycle=frame.music.return_cycle;
        if(!cpu_time(&frame.end_cycle,22u,s->sampler.refresh))return ATARI8_MPT_LIMIT;
        audio=*a;r=atari8_mpt_pcm_queue(&audio,frame.music.writes,
            frame.music.frame.write_count,frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        next.sampler.sampler=player.control.sampler;
        if(frame.music.frame.samples.drum_triggered)
            next.sampler.upper_write=next.sampler.lower_write=player.control.sampler.drum.enabled;
        if(frame.music.frame.samples.music.stopped){next.sampler.mode=0;next.music_stopped=true;}
        next.sampler.volume_address=(uint16_t)(s->dac_address+player.control.volume_level*16u);
        r=atari8_mpt_md2_exec_pause(&next.sampler,frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        next.next_play+=next.period;frame.is_music=true;frame.entry_cycle=call.play.entry_cycle;
    }else{
        Guest memory={s,a,read,context};
        r=atari8_mpt_md2_exec_step(&next.sampler,player.control.volume,guest,&memory,&frame.instruction);
        if(r!=ATARI8_MPT_OK)return r;
        frame.entry_cycle=frame.instruction.begin_cycle;frame.end_cycle=frame.instruction.end_cycle;
        Atari8MptPcmEvent event={frame.end_cycle,frame.instruction.address,frame.instruction.value};
        r=atari8_mpt_pcm_queue(&audio,&event,frame.instruction.has_write?1u:0u,frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        player.control.sampler=next.sampler.sampler;
    }
    *s=next;*p=player;*a=audio;*out=frame;return ATARI8_MPT_OK;
}
