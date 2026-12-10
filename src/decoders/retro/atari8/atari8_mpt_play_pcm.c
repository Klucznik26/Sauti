#include "atari8_mpt_play_pcm.h"
#include "atari8_mpt_instrument_clock.h"
#include "atari8_mpt_init.h"
static unsigned indexed(uint16_t address,unsigned index)
{ return (address&255u)+index>255u; }
static void advance(Atari8Core *core,uint64_t cycles)
{
    while(cycles){
        uint32_t step=cycles>UINT32_MAX?UINT32_MAX:(uint32_t)cycles;
        atari8_core_step(core,step);cycles-=step;
    }
}
Atari8MptResult atari8_mpt_play_pcm_step(Atari8MptEngine *engine,
    Atari8MptControlClock *clock,Atari8MptPcm *audio,
    const Atari8MptBassTable *bass,const Atari8MptPlaySchedule *schedule,
    Atari8MptPlayFrame *out)
{
    if(!engine||!clock||!audio||!schedule||!out||!audio->pcm.clock_units||
        audio->cycle!=audio->end_cycle||audio->index!=audio->count||
        schedule->entry_cycle<audio->cycle||!engine->sequence.module||
        engine->sequence.module!=engine->instrument.module)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequence seq=engine->sequence;Atari8MptControlClock next_clock=*clock;
    Atari8MptControlTime control;
    Atari8MptResult r=atari8_mpt_control_clock_step(&seq,&next_clock,schedule->play_address,&control);
    if(r==ATARI8_MPT_EOF){engine->sequence=seq;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPlayFrame result={0};uint64_t latency=control.cycles;
    Atari8MptInstrumentTime instrument={0};
    if(control.stop_entry){
        /* STOP jumps directly into INIC2. Reuse INIT's clear plan, removing
         * only command 1's dispatch before that entry. Original INIT-PLAY=$6ca. */
        uint16_t init=(uint16_t)(schedule->play_address+0x6cau);
        Atari8MptInitFrame clear;
        r=atari8_mpt_init_plan(1,engine->sequence.module->load_address,init,0,&clear);
        if(r!=ATARI8_MPT_OK)return r;
        unsigned dispatch=31u+indexed((uint16_t)(init-16u),1)+indexed((uint16_t)(init-8u),1);
        latency+=clear.writes[0].cycle-dispatch;
    }else{
        r=atari8_mpt_instrument_clock(&engine->instrument,&control.control,schedule->play_address,&instrument);
        if(r!=ATARI8_MPT_OK)return r;
        latency+=instrument.first_write_cycle;
    }
    if(schedule->entry_cycle>UINT64_MAX-latency)return ATARI8_MPT_LIMIT;
    result.first_write_cycle=schedule->entry_cycle+latency;
    /* All RANDOM reads precede this call's first POKEY write. A copy can
     * predict polynomial state without consuming PCM or changing live audio. */
    Atari8Core random_core=audio->core;uint64_t cursor=audio->cycle;
    for(int ch=3;ch>=0;--ch)if(instrument.random_cycle[ch]){
        uint64_t cycle=schedule->entry_cycle+control.cycles+instrument.random_cycle[ch];
        if(cycle<cursor||cycle>=result.first_write_cycle)return ATARI8_MPT_BAD_FORMAT;
        advance(&random_core,cycle-cursor);cursor=cycle;
        result.random_cycle[ch]=cycle;
        if(!atari8_core_read(&random_core,0xd20a,&result.random[ch]))return ATARI8_MPT_BAD_FORMAT;
    }
    Atari8MptEngine next=*engine;
    r=atari8_mpt_engine_step(&next,result.random,bass,&result.frame);
    if(r!=ATARI8_MPT_OK)return r;
    uint16_t offsets[10];
    r=atari8_mpt_engine_write_offsets(&result.frame,schedule->play_address,
        schedule->bass_low_address,schedule->bass_high_address,offsets);
    if(r!=ATARI8_MPT_OK)return r;
    unsigned last=result.frame.write_count-1u;
    uint64_t tail=offsets[last]+(control.stop_entry?10u:6u);
    if(result.first_write_cycle>UINT64_MAX-tail)return ATARI8_MPT_LIMIT;
    result.return_cycle=result.first_write_cycle+tail;
    uint64_t end=schedule->interval_end?schedule->interval_end:result.return_cycle;
    if(end<result.return_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptPcmEvent events[10];
    for(unsigned i=0;i<result.frame.write_count;++i)
        events[i]=(Atari8MptPcmEvent){result.first_write_cycle+offsets[i],
            result.frame.writes[i].address,result.frame.writes[i].value};
    Atari8MptPcm queued=*audio;
    r=atari8_mpt_pcm_queue(&queued,events,result.frame.write_count,end);
    if(r!=ATARI8_MPT_OK)return r;
    *engine=next;*clock=next_clock;*audio=queued;*out=result;return ATARI8_MPT_OK;
}
