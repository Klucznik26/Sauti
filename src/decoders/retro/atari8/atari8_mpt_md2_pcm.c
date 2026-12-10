#include "atari8_mpt_md2_pcm.h"
static bool consistent(const Atari8MptMd2Player *s)
{
    return s&&s->control.sequence.module&&s->control.sequence.module==s->instrument.module&&
        s->control.sequence.module==s->control.sampler.melody.module&&
        s->control.sequence.module==s->control.sampler.drum.module&&
        s->control.sampler.melody.bank&&s->control.sampler.melody.bank==s->control.sampler.drum.bank;
}
Atari8MptResult atari8_mpt_md2_pcm_init(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,
    const Atari8MptMd2PcmProfile *profile,uint64_t entry,Atari8MptSamplerInitFrame *out)
{
    if(!consistent(player)||!audio||!profile||!out)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Player next=*player;Atari8MptPcm queued=*audio;
    Atari8MptWrite write;Atari8MptSamplerInitFrame frame;
    Atari8MptResult r=atari8_mpt_md2_player_init_sampler(&next,
        (uint16_t)(profile->init_address+0x144u),tables,&write);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sampler_init_queue(&queued,6,0,profile->init_address,entry,profile->refresh,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    *player=next;*audio=queued;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_pcm_pair(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t external_bytes[2],bool repeat,Atari8MptMd2TimedPair *out)
{
    if(!consistent(player)||!audio||!profile||!out||!audio->pcm.clock_units||
        audio->cycle!=audio->end_cycle||audio->index!=audio->count)return ATARI8_MPT_BAD_FORMAT;
    if(!player->control.volume_ready)return ATARI8_MPT_UNSUPPORTED;
    uint32_t clock=audio->core.pokey[0].clock_hz;
    if(clock!=1773447u&&clock!=1789773u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=player->control.sampler;Atari8MptMd2TimedPair frame;
    const uint8_t idle[2]={0x18,0x18};
    Atari8MptMd2PairTiming timing={audio->cycle,(uint16_t)(profile->init_address+0x160u),
        (uint16_t)(profile->init_address+0x1a8u),profile->volume_address,clock==1789773u,repeat,profile->refresh};
    Atari8MptResult r=atari8_mpt_md2_sampler_next_timed(&next,player->control.volume,
        external_bytes?external_bytes:idle,&timing,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    if(!external_bytes)for(unsigned i=0;i<2;++i)
        if(frame.pair.melody[i].external&&frame.pair.melody[i].sample_address!=(uint16_t)(profile->init_address+0x144u))
            return ATARI8_MPT_UNSUPPORTED;
    Atari8MptPcmEvent events[4];
    for(unsigned i=0;i<frame.pair.write_count;++i)
        events[i]=(Atari8MptPcmEvent){frame.cycles[i],frame.pair.writes[i].address,frame.pair.writes[i].value};
    Atari8MptPcm queued=*audio;
    r=atari8_mpt_pcm_queue(&queued,events,frame.pair.write_count,frame.next_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    player->control.sampler=next;*audio=queued;*out=frame;return ATARI8_MPT_OK;
}
static Atari8MptResult half_pcm(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t *external_byte,bool resume,bool repeat,
    Atari8MptMd2PairBoundary *boundary,Atari8MptMd2TimedHalf *out)
{
    if(!consistent(player)||!audio||!profile||!boundary||!out||!audio->pcm.clock_units||
        audio->cycle!=audio->end_cycle||audio->index!=audio->count||
        (!resume&&boundary->pending))return ATARI8_MPT_BAD_FORMAT;
    if(!player->control.volume_ready)return ATARI8_MPT_UNSUPPORTED;
    uint32_t clock=audio->core.pokey[0].clock_hz;
    if(clock!=1773447u&&clock!=1789773u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=player->control.sampler;Atari8MptMd2TimedHalf frame;
    Atari8MptMd2PairBoundary checkpoint=*boundary;const uint8_t idle=0x18;
    Atari8MptMd2PairTiming timing={audio->cycle,(uint16_t)(profile->init_address+0x160u),
        (uint16_t)(profile->init_address+0x1a8u),profile->volume_address,clock==1789773u,repeat,profile->refresh};
    Atari8MptResult r=(resume?atari8_mpt_md2_sampler_resume:atari8_mpt_md2_sampler_begin)(
        &next,player->control.volume,external_byte?external_byte:&idle,&timing,&checkpoint,&frame);
    if(r!=ATARI8_MPT_OK)return r;
    if(!external_byte&&frame.melody.external&&frame.melody.sample_address!=(uint16_t)(profile->init_address+0x144u))
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptPcmEvent events[2];
    for(unsigned i=0;i<frame.write_count;++i)
        events[i]=(Atari8MptPcmEvent){frame.cycles[i],frame.writes[i].address,frame.writes[i].value};
    Atari8MptPcm queued=*audio;
    r=atari8_mpt_pcm_queue(&queued,events,frame.write_count,frame.next_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    player->control.sampler=next;*audio=queued;*boundary=checkpoint;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_pcm_begin(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t *external_byte,Atari8MptMd2PairBoundary *boundary,Atari8MptMd2TimedHalf *out)
{return half_pcm(player,audio,profile,external_byte,false,true,boundary,out);}
Atari8MptResult atari8_mpt_md2_pcm_resume(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2PcmProfile *profile,
    const uint8_t *external_byte,bool repeat,Atari8MptMd2PairBoundary *boundary,Atari8MptMd2TimedHalf *out)
{return half_pcm(player,audio,profile,external_byte,true,repeat,boundary,out);}
