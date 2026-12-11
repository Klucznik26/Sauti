#include "atari8_mpt_md1_run.h"
Atari8MptResult atari8_mpt_md1_run_open(Atari8MptMd1Run *s,
    const Atari8MptBank *bank,uint16_t init,uint64_t entry,
    uint64_t first,unsigned scanlines,bool refresh)
{
    if(!s||!scanlines||scanlines>65535u||first<entry)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Run next={0};
    Atari8MptResult r=atari8_mpt_md1_exec_open(&next.sampler,bank,init,entry,refresh);
    if(r!=ATARI8_MPT_OK)return r;
    next.next_play=first;next.period=(uint64_t)scanlines*114u;*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_run_next(Atari8MptMd1Run *s,
    Atari8MptMd1Player *p,Atari8MptPcm *a,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *profile,Atari8MptMd1GuestRead read,void *context,
    Atari8MptMd1RunFrame *out)
{
    if(!s||!p||!a||!profile||!out||!s->period||!p->sequence.module||
       p->sequence.module!=p->instrument.module||p->sequence.module!=p->sampler.module||
       p->sampler.bank!=s->sampler.bank||a->cycle!=s->sampler.cycle||
       !a->pcm.clock_units||a->core.stereo||a->pcm.channels!=1||
       a->cycle!=a->end_cycle||a->index!=a->count||profile->play.entry_cycle||
       profile->play.interval_end||profile->entry_stall||profile->control.bank!=s->sampler.bank)
        return ATARI8_MPT_BAD_FORMAT;
    if(profile->play.refresh!=s->sampler.refresh)return ATARI8_MPT_UNSUPPORTED;
    if(s->sampler.returned)return ATARI8_MPT_EOF;
    Atari8MptMd1Run next=*s;Atari8MptMd1Player player=*p;Atari8MptPcm audio=*a;Atari8MptMd1RunFrame frame={0};
    Atari8MptResult r;
    if(!s->music_stopped&&s->sampler.cycle>=s->next_play){
        if(s->next_play>UINT64_MAX-s->period)return ATARI8_MPT_LIMIT;
        Atari8MptMd1PlaySchedule call=*profile;
        r=atari8_mpt_md1_exec_call_entry(&next.sampler,&call.play.entry_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        r=atari8_mpt_md1_play_pcm_step(&player,&audio,bass,&call,&frame.music);
        if(r==ATARI8_MPT_EOF){p->sequence=player.sequence;return r;}
        if(r!=ATARI8_MPT_OK)return r;
        r=atari8_mpt_md1_exec_call_return(&next.sampler,frame.music.return_cycle,&frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        audio=*a;r=atari8_mpt_pcm_queue(&audio,frame.music.writes,
            frame.music.frame.music.write_count,frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        if(frame.music.frame.music.control.stopped){
            r=atari8_mpt_md1_exec_stop(&next.sampler);next.music_stopped=true;
        }else if(frame.music.frame.triggered){
            r=atari8_mpt_md1_exec_trigger(&next.sampler,(uint8_t)((player.sampler.sample+1u)&15u),player.sampler.channel);
        }else if(frame.music.frame.cancelled)r=atari8_mpt_md1_exec_cancel(&next.sampler);
        if(r!=ATARI8_MPT_OK)return r;
        r=atari8_mpt_md1_exec_pause(&next.sampler,frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
        next.next_play+=next.period;frame.is_music=true;frame.entry_cycle=call.play.entry_cycle;
    }else{
        r=atari8_mpt_md1_exec_step(&next.sampler,read,context,&frame.instruction);
        if(r!=ATARI8_MPT_OK)return r;
        frame.end_cycle=frame.instruction.end_cycle;
        Atari8MptPcmEvent event={frame.end_cycle,frame.instruction.address,frame.instruction.value};
        r=atari8_mpt_pcm_queue(&audio,&event,frame.instruction.has_write?1u:0u,frame.end_cycle);
        if(r!=ATARI8_MPT_OK)return r;
    }
    *s=next;*p=player;*a=audio;*out=frame;return ATARI8_MPT_OK;
}
