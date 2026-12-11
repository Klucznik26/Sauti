#include "atari8_mpt_md1_run.h"
#include <string.h>
Atari8MptResult atari8_mpt_md1_zero_page_open(Atari8MptMd1ZeroPage *s,
    const uint8_t *initial,uint16_t bank_header)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1ZeroPage next={0};
    if(initial)memcpy(next.bytes,initial,0xecu);
    next.bytes[0xfe]=(uint8_t)bank_header;next.bytes[0xff]=(uint8_t)(bank_header>>8);
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_zero_page_play(Atari8MptMd1ZeroPage *s,
    const Atari8MptMd1Player *p,const Atari8MptMd1PlayerFrame *frame)
{
    if(!s||!p||!frame||!p->sequence.module||p->sequence.module->variant!=ATARI8_MPT_MD1)
        return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *module=p->sequence.module;
    const Atari8MptSequenceFrame *control=&frame->music.control;
    Atari8MptMd1ZeroPage next=*s;uint16_t address;
    if(control->stopped){
        if(control->stop_channel>=4u)return ATARI8_MPT_BAD_FORMAT;
        address=module->tracks[control->stop_channel].address;
    }else{
        if(control->channels[0].instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
        address=p->instrument_live[0]?module->instruments[control->channels[0].instrument].address:0;
        for(int ch=3;ch>=0;--ch){
            unsigned instrument=control->channels[ch].instrument;
            if(instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            if((control->flags[ch]&ATARI8_MPT_EVENT_NOTE)&&instrument!=31u){
                uint16_t word=p->instrument_live[ch]?module->instruments[instrument].address:0;
                next.bytes[0xee]=(uint8_t)word;next.bytes[0xef]=(uint8_t)(word>>8);
            }
            next.bytes[0xf0u+ch]=p->instrument.envelopes[ch].audctl;
            next.bytes[0xf4u+ch]=p->instrument.envelopes[ch].offset;
        }
    }
    next.bytes[0xec]=(uint8_t)address;next.bytes[0xed]=(uint8_t)(address>>8);
    *s=next;return ATARI8_MPT_OK;
}
bool atari8_mpt_md1_zero_page_read(const Atari8MptMd1ZeroPage *s,
    const Atari8MptMd1Exec *sampler,uint16_t address,uint8_t *out)
{
    if(!s||!sampler||!out||address>=256u)return false;
    switch(address){
    case 0xf8:*out=sampler->end_page;break;
    case 0xfc:*out=0;break;
    case 0xfd:*out=sampler->pointer_page;break;
    default:*out=s->bytes[address];break;
    }
    return true;
}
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
