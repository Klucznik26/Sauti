#include "atari8_mpt_play_pcm.h"
#include "atari8_mpt_instrument_clock.h"
#include "atari8_mpt_init.h"
#include "atari8_cpu_clock.h"
static unsigned indexed(uint16_t address,unsigned index)
{ return (address&255u)+index>255u; }
static uint64_t elapsed(const Atari8MptPlaySchedule *schedule,uint32_t cycles)
{
    return schedule->refresh?sauti_atari8_cpu_clocks((uint32_t)(schedule->entry_cycle%114u),cycles):cycles;
}
typedef struct {
    Atari8MptPlayFrame frame;
    Atari8MptPcmEvent events[10];
    uint64_t end;
} PlayPlan;
static Atari8MptResult plan_play(Atari8MptEngine *engine,
    Atari8MptControlClock *clock,const Atari8MptRandomClock *random,uint64_t current,
    const Atari8MptBassTable *bass,const Atari8MptPlaySchedule *schedule,
    PlayPlan *out)
{
    if(!engine||!clock||!random||!schedule||!out||
        schedule->entry_cycle<current||!engine->sequence.module||
        engine->sequence.module!=engine->instrument.module)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequence seq=engine->sequence;Atari8MptControlClock next_clock=*clock;
    Atari8MptControlTime control;
    Atari8MptResult r=atari8_mpt_mode0_control_clock_step(&seq,&next_clock,schedule->play_address,&control);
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
        r=atari8_mpt_mode0_instrument_clock(&engine->instrument,&control.control,schedule->play_address,&instrument);
        if(r!=ATARI8_MPT_OK)return r;
        latency+=instrument.first_write_cycle;
    }
    if(latency>UINT32_MAX)return ATARI8_MPT_LIMIT;
    uint64_t first=elapsed(schedule,(uint32_t)latency);
    if(schedule->entry_cycle>UINT64_MAX-first)return ATARI8_MPT_LIMIT;
    result.first_write_cycle=schedule->entry_cycle+first;
    /* All RANDOM reads precede this call's first POKEY write. A copy can
     * predict polynomial state without consuming PCM or changing live audio. */
    Atari8MptRandomClock random_clock=*random;uint64_t cursor=current;
    for(int ch=3;ch>=0;--ch)if(instrument.random_cycle[ch]){
        uint64_t cycle=schedule->entry_cycle+elapsed(schedule,control.cycles+instrument.random_cycle[ch]);
        if(cycle<cursor||cycle>=result.first_write_cycle)return ATARI8_MPT_BAD_FORMAT;
        atari8_mpt_random_advance(&random_clock,cycle-cursor);cursor=cycle;
        result.random_cycle[ch]=cycle;
        result.random[ch]=atari8_mpt_random_value(&random_clock);
    }
    Atari8MptEngine next=*engine;
    r=atari8_mpt_engine_step(&next,result.random,bass,&result.frame);
    if(r!=ATARI8_MPT_OK)return r;
    uint16_t offsets[10];
    r=atari8_mpt_engine_write_offsets(&result.frame,schedule->play_address,
        schedule->bass_low_address,schedule->bass_high_address,offsets);
    if(r!=ATARI8_MPT_OK)return r;
    unsigned last=result.frame.write_count-1u;
    uint64_t cpu_end=latency+offsets[last]+(control.stop_entry?10u:6u);
    if(cpu_end>UINT32_MAX)return ATARI8_MPT_LIMIT;
    uint64_t duration=elapsed(schedule,(uint32_t)cpu_end);
    if(schedule->entry_cycle>UINT64_MAX-duration)return ATARI8_MPT_LIMIT;
    result.return_cycle=schedule->entry_cycle+duration;
    uint64_t end=schedule->interval_end?schedule->interval_end:result.return_cycle;
    if(end<result.return_cycle)return ATARI8_MPT_BAD_FORMAT;
    PlayPlan plan={0};plan.frame=result;plan.end=end;
    for(unsigned i=0;i<result.frame.write_count;++i)
        plan.events[i]=(Atari8MptPcmEvent){schedule->entry_cycle+elapsed(schedule,(uint32_t)(latency+offsets[i])),
            result.frame.writes[i].address,result.frame.writes[i].value};
    *engine=next;*clock=next_clock;*out=plan;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_play_pcm_step(Atari8MptEngine *engine,
    Atari8MptControlClock *clock,Atari8MptPcm *audio,
    const Atari8MptBassTable *bass,const Atari8MptPlaySchedule *schedule,
    Atari8MptPlayFrame *out)
{
    if(!engine||!clock||!audio||!schedule||!out||!audio->pcm.clock_units||
        audio->cycle!=audio->end_cycle||audio->index!=audio->count)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptEngine next=*engine;Atari8MptControlClock next_clock=*clock;
    Atari8MptRandomClock random=atari8_mpt_random_from_pokey(&audio->core.pokey[0]);
    PlayPlan plan;
    Atari8MptResult r=plan_play(&next,&next_clock,&random,audio->cycle,bass,schedule,&plan);
    if(r==ATARI8_MPT_EOF){engine->sequence=next.sequence;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPcm queued=*audio;
    r=atari8_mpt_pcm_queue(&queued,plan.events,plan.frame.frame.write_count,plan.end);
    if(r!=ATARI8_MPT_OK)return r;
    *engine=next;*clock=next_clock;*audio=queued;*out=plan.frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_play_time_step(Atari8MptEngine *engine,
    Atari8MptControlClock *clock,Atari8MptRandomClock *random,uint64_t *cycle,
    const Atari8MptBassTable *bass,const Atari8MptPlaySchedule *schedule,
    Atari8MptPlayFrame *out)
{
    if(!engine||!clock||!random||!cycle||!schedule||!out)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptEngine next=*engine;Atari8MptControlClock next_clock=*clock;
    Atari8MptRandomClock rng=*random;PlayPlan plan;
    Atari8MptResult r=plan_play(&next,&next_clock,&rng,*cycle,bass,schedule,&plan);
    if(r==ATARI8_MPT_EOF){engine->sequence=next.sequence;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    uint64_t cursor=*cycle;
    for(unsigned i=0;i<plan.frame.frame.write_count;++i){
        const Atari8MptPcmEvent *event=&plan.events[i];
        if(event->cycle<cursor||event->cycle>plan.end)return ATARI8_MPT_BAD_FORMAT;
        atari8_mpt_random_advance(&rng,event->cycle-cursor);cursor=event->cycle;
        if(!atari8_mpt_random_write(&rng,event->address,event->value))return ATARI8_MPT_BAD_FORMAT;
    }
    atari8_mpt_random_advance(&rng,plan.end-cursor);
    *engine=next;*clock=next_clock;*random=rng;*cycle=plan.end;*out=plan.frame;
    return ATARI8_MPT_OK;
}
