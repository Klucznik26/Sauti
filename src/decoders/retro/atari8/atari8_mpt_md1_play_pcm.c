#include "atari8_mpt_md1_play_pcm.h"
#include "atari8_mpt_instrument_clock.h"
#include "atari8_cpu_clock.h"
static bool edge(const Atari8MptMd1PlaySchedule *s,uint64_t cpu,uint64_t *cycle)
{
    if(cpu>UINT32_MAX)return false;
    uint64_t delta=cpu+s->entry_stall;
    if(s->play.refresh){
        /* Known checkpoint RDY acts during PLAY's first two reads. Map
         * that prefix first, then restart refresh rank at its actual end.
         * All predicted observations occur after those initial reads. */
        if(s->entry_stall){
            if(cpu<2)return false;
            uint64_t prefix=sauti_atari8_cpu_clocks((uint32_t)(s->play.entry_cycle%114u),2)+s->entry_stall;
            if(s->play.entry_cycle>UINT64_MAX-prefix)return false;
            delta=prefix+sauti_atari8_cpu_clocks((uint32_t)((s->play.entry_cycle+prefix)%114u),(uint32_t)cpu-2u);
        }else delta=sauti_atari8_cpu_clocks((uint32_t)(s->play.entry_cycle%114u),(uint32_t)cpu);
    }
    if(s->play.entry_cycle>UINT64_MAX-delta)return false;
    *cycle=s->play.entry_cycle+delta;return true;
}
static void advance(Atari8Core *core,uint64_t count)
{
    while(count){uint32_t n=count>UINT32_MAX?UINT32_MAX:(uint32_t)count;atari8_core_step(core,n);count-=n;}
}
Atari8MptResult atari8_mpt_md1_play_pcm_step(Atari8MptMd1Player *player,
    Atari8MptPcm *audio,const Atari8MptBassTable *bass,
    const Atari8MptMd1PlaySchedule *s,Atari8MptMd1PlayFrame *out)
{
    if(!player||!audio||!s||!out||!audio->pcm.clock_units||audio->pcm.channels!=1||audio->core.stereo||
        audio->cycle!=audio->end_cycle||audio->index!=audio->count||s->play.entry_cycle<audio->cycle||s->entry_stall>114u||
        !player->sequence.module||player->sequence.module!=player->instrument.module||player->sequence.module!=player->sampler.module||
        s->control.bank!=player->sampler.bank)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequence seq=player->sequence;Atari8MptMd1ControlClock clock={player->sampler.channel,0};
    for(unsigned ch=0;ch<4;++ch)if(player->instrument_live[ch])clock.live_instruments|=(uint8_t)(1u<<ch);
    Atari8MptControlTime control;
    Atari8MptResult r=atari8_mpt_md1_control_clock_step(&seq,&clock,s->play.play_address,&s->control,&control);
    if(r==ATARI8_MPT_EOF){player->sequence=seq;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptMd1PlayFrame result={0};Atari8MptInstrumentTime instrument={0};
    if(!control.stop_entry){
        r=atari8_mpt_md1_instrument_clock(&player->instrument,&control.control,clock.live_instruments,s->play.play_address,&instrument);
        if(r!=ATARI8_MPT_OK)return r;
    }
    /* RANDOM action 7 changes only frequency values, not the write-tail
     * path/pitch. Validate every ending timestamp before advancing a copy
     * across a potentially large entry gap. */
    Atari8MptMd1Player preview=*player;const uint8_t zero[4]={0};
    r=atari8_mpt_md1_player_step(&preview,zero,bass,&result.frame);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptMd1WriteTime timing;
    r=atari8_mpt_md1_player_write_time(&result.frame,s->play.play_address,s->play.bass_low_address,s->play.bass_high_address,&timing);
    if(r!=ATARI8_MPT_OK)return r;
    uint64_t latency=(uint64_t)control.cycles+(control.stop_entry?timing.stop_first_cycle:instrument.first_write_cycle);
    if(!edge(s,latency,&result.first_write_cycle)||!edge(s,latency+timing.return_offset,&result.return_cycle))return ATARI8_MPT_LIMIT;
    uint64_t end=s->play.interval_end?s->play.interval_end:result.return_cycle;
    if(end<result.return_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8Core random_core=audio->core;uint64_t cursor=audio->cycle;
    for(int ch=3;ch>=0;--ch)if(instrument.random_cycle[ch]){
        uint64_t cycle;if(!edge(s,(uint64_t)control.cycles+instrument.random_cycle[ch],&cycle))return ATARI8_MPT_LIMIT;
        if(cycle<cursor||cycle>=result.first_write_cycle)return ATARI8_MPT_BAD_FORMAT;
        advance(&random_core,cycle-cursor);cursor=cycle;result.random_cycle[ch]=cycle;
        if(!atari8_core_read(&random_core,0xd20a,&result.random[ch]))return ATARI8_MPT_BAD_FORMAT;
    }
    Atari8MptMd1Player next=*player;
    r=atari8_mpt_md1_player_step(&next,result.random,bass,&result.frame);
    if(r!=ATARI8_MPT_OK)return r;
    if(result.frame.music.control.stopped!=control.stop_entry||clock.sample_owner!=next.sampler.channel||
        clock.live_instruments!=result.frame.live_instruments)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1WriteTime actual;
    r=atari8_mpt_md1_player_write_time(&result.frame,s->play.play_address,s->play.bass_low_address,s->play.bass_high_address,&actual);
    if(r!=ATARI8_MPT_OK)return r;
    if(actual.return_offset!=timing.return_offset||actual.stop_first_cycle!=timing.stop_first_cycle)return ATARI8_MPT_BAD_FORMAT;
    for(unsigned i=0;i<result.frame.music.write_count;++i)if(actual.offsets[i]!=timing.offsets[i])return ATARI8_MPT_BAD_FORMAT;
    for(unsigned i=0;i<result.frame.music.write_count;++i){
        if(!edge(s,latency+timing.offsets[i],&result.writes[i].cycle))return ATARI8_MPT_LIMIT;
        result.writes[i].address=result.frame.music.writes[i].address;result.writes[i].value=result.frame.music.writes[i].value;
    }
    Atari8MptPcm queued=*audio;r=atari8_mpt_pcm_queue(&queued,result.writes,result.frame.music.write_count,end);
    if(r!=ATARI8_MPT_OK)return r;
    *player=next;*audio=queued;*out=result;return ATARI8_MPT_OK;
}
