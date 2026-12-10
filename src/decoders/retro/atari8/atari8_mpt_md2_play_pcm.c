#include "atari8_mpt_md2_play_pcm.h"
#include "atari8_mpt_instrument_clock.h"
#include "atari8_mpt_init.h"
#include "atari8_cpu_clock.h"
static unsigned indexed(uint16_t a,unsigned i){return (a&255u)+i>255u;}
static unsigned crossing(uint16_t play,unsigned after,unsigned target)
{return ((uint16_t)(play+after)>>8)!=((uint16_t)(play+target)>>8);}
static bool edge(const Atari8MptPlaySchedule *s,uint64_t cpu,uint64_t *cycle)
{
    if(cpu>UINT32_MAX)return false;
    uint64_t delta=s->refresh?sauti_atari8_cpu_clocks((uint32_t)(s->entry_cycle%114u),(uint32_t)cpu):cpu;
    if(s->entry_cycle>UINT64_MAX-delta)return false;
    *cycle=s->entry_cycle+delta;return true;
}
static void advance(Atari8Core *core,uint64_t count)
{
    while(count){uint32_t n=count>UINT32_MAX?UINT32_MAX:(uint32_t)count;atari8_core_step(core,n);count-=n;}
}
Atari8MptResult atari8_mpt_md2_play_pcm_step(Atari8MptMd2Player *player,
    Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,
    const Atari8MptBassTable *bass,const Atari8MptMd2PlaySchedule *schedule,
    Atari8MptMd2PlayFrame *out)
{
    if(!player||!audio||!schedule||!out||!audio->pcm.clock_units||audio->pcm.channels!=1||audio->core.stereo||
        audio->cycle!=audio->end_cycle||audio->index!=audio->count||schedule->play.entry_cycle<audio->cycle||
        !player->control.sequence.module||player->control.sequence.module!=player->instrument.module||
        schedule->control.bank!=player->control.sampler.melody.bank||
        schedule->control.bank!=player->control.sampler.drum.bank)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequence seq=player->control.sequence;Atari8MptMd2ControlTime control;
    const Atari8MptPlaySchedule *s=&schedule->play;
    Atari8MptResult r=atari8_mpt_md2_control_clock_step(&seq,s->play_address,&schedule->control,&control);
    if(r==ATARI8_MPT_EOF){player->control.sequence=seq;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptMd2PlayFrame result={0};Atari8MptInstrumentTime instrument={0};
    uint64_t latency=control.prefix.cycles;
    if(control.prefix.stop_entry){
        uint16_t init=(uint16_t)(s->play_address+0x6cau);Atari8MptInitFrame clear;
        r=atari8_mpt_init_plan(1,seq.module->load_address,init,0,&clear);
        if(r!=ATARI8_MPT_OK)return r;
        latency+=clear.writes[0].cycle-31u-indexed((uint16_t)(init-16u),1)-indexed((uint16_t)(init-8u),1);
    }else{
        r=atari8_mpt_instrument_clock(&player->instrument,&control.prefix.control,s->play_address,&instrument);
        if(r!=ATARI8_MPT_OK)return r;
        latency+=instrument.first_write_cycle;
    }
    uint64_t normal_first;
    if(!edge(s,latency,&normal_first))return ATARI8_MPT_LIMIT;
    Atari8Core random_core=audio->core;uint64_t cursor=audio->cycle;
    if(control.drum_write_cycle){
        if(!edge(s,control.drum_write_cycle,&result.writes[0].cycle))return ATARI8_MPT_LIMIT;
        result.writes[0].address=0xd207;result.writes[0].value=0x18;
        if(result.writes[0].cycle<cursor||result.writes[0].cycle>=normal_first)return ATARI8_MPT_BAD_FORMAT;
        advance(&random_core,result.writes[0].cycle-cursor);cursor=result.writes[0].cycle;
        (void)atari8_core_write(&random_core,0xd207,0x18);
    }
    for(int ch=1;ch>=0;--ch)if(instrument.random_cycle[ch]){
        uint64_t cycle;
        if(!edge(s,(uint64_t)control.prefix.cycles+instrument.random_cycle[ch],&cycle))return ATARI8_MPT_LIMIT;
        if(cycle<cursor||cycle>=normal_first)return ATARI8_MPT_BAD_FORMAT;
        advance(&random_core,cycle-cursor);cursor=cycle;result.random_cycle[ch]=cycle;
        if(!atari8_core_read(&random_core,0xd20a,&result.random[ch]))return ATARI8_MPT_BAD_FORMAT;
    }
    Atari8MptMd2Player next=*player;
    r=atari8_mpt_md2_player_step(&next,tables,result.random,bass,&result.frame);
    if(r!=ATARI8_MPT_OK)return r;
    if(result.frame.samples.music.stopped!=control.prefix.stop_entry||
        result.frame.samples.drum_triggered!=(control.drum_write_cycle!=0))return ATARI8_MPT_BAD_FORMAT;
    unsigned skip=control.drum_write_cycle?1u:0u;uint16_t offsets[9]={0};
    if(control.prefix.stop_entry){
        if(result.frame.write_count!=9)return ATARI8_MPT_BAD_FORMAT;
        unsigned spacing=10u+crossing(s->play_address,0x73c,0x736);
        for(unsigned i=0;i<9;++i)offsets[i]=(uint16_t)(i*spacing);
    }else{
        if(result.frame.write_count!=8u+skip)return ATARI8_MPT_BAD_FORMAT;
        unsigned first=16u+crossing(s->play_address,0x103,0x112);
        if(result.frame.registers.envelopes[1].audctl&0x10u){
            unsigned pitch=next.instrument.channels[1].pitch;
            first=35u+indexed(s->bass_low_address,pitch)+indexed(s->bass_high_address,pitch);
        }
        unsigned volume=crossing(s->play_address,0x136,0x13b);
        const unsigned relative[]={0,first,first+8u,first+16u,first+24u,first+43u+volume,
            first+55u+volume,first+80u+volume+crossing(s->play_address,0x14c,0x160)};
        for(unsigned i=0;i<8;++i)offsets[i+skip]=(uint16_t)relative[i];
    }
    unsigned last=result.frame.write_count-1u;
    if(!edge(s,latency+offsets[last]+(control.prefix.stop_entry?10u:6u),&result.return_cycle))return ATARI8_MPT_LIMIT;
    for(unsigned i=skip;i<result.frame.write_count;++i){
        if(!edge(s,latency+offsets[i],&result.writes[i].cycle))return ATARI8_MPT_LIMIT;
        result.writes[i].address=result.frame.writes[i].address;result.writes[i].value=result.frame.writes[i].value;
    }
    result.first_write_cycle=result.writes[0].cycle;
    uint64_t end=s->interval_end?s->interval_end:result.return_cycle;
    if(end<result.return_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptPcm queued=*audio;
    r=atari8_mpt_pcm_queue(&queued,result.writes,result.frame.write_count,end);
    if(r!=ATARI8_MPT_OK)return r;
    *player=next;*audio=queued;*out=result;return ATARI8_MPT_OK;
}
