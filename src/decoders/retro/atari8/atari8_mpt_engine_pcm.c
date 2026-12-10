#include "atari8_mpt_engine_pcm.h"
Atari8MptResult atari8_mpt_engine_pcm_step(Atari8MptEngine *engine,
    Atari8MptPcm *audio,const uint8_t random[4],const Atari8MptBassTable *bass,
    const Atari8MptEngineTiming *timing,Atari8MptEngineFrame *out)
{
    if (!engine || !audio || !timing || !out || !audio->pcm.clock_units ||
        audio->cycle!=audio->end_cycle || audio->index!=audio->count ||
        timing->first_write_cycle<audio->cycle || timing->end_cycle<timing->first_write_cycle)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptEngine next=*engine;Atari8MptEngineFrame frame;
    Atari8MptResult r=atari8_mpt_engine_step(&next,random,bass,&frame);
    if(r==ATARI8_MPT_EOF){*engine=next;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    uint16_t offsets[10];
    r=atari8_mpt_engine_write_offsets(&frame,timing->play_address,
        timing->bass_low_address,timing->bass_high_address,offsets);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPcmEvent events[10];
    for(unsigned i=0;i<frame.write_count;++i){
        if(timing->first_write_cycle>UINT64_MAX-offsets[i])return ATARI8_MPT_LIMIT;
        events[i]=(Atari8MptPcmEvent){timing->first_write_cycle+offsets[i],
            frame.writes[i].address,frame.writes[i].value};
    }
    Atari8MptPcm queued=*audio;
    r=atari8_mpt_pcm_queue(&queued,events,frame.write_count,timing->end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    *engine=next;*audio=queued;*out=frame;return ATARI8_MPT_OK;
}
