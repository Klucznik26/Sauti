#include "atari8_mpt_player.h"
#include "atari8_mpt_init.h"

Atari8MptResult atari8_mpt_player_open(Atari8MptPlayer *s,const Atari8MptPlayerConfig *config)
{
    if(!s||!config||!config->module||
        (uint16_t)(config->play_address+0x6cau)!=config->init_address)
        return ATARI8_MPT_BAD_FORMAT;
    const Atari8MptInstrumentMemory *memory=&config->module->instrument_memory;
    if(memory->data){
        uint32_t base=config->play_address>=3u?config->play_address-3u:65536u;
        uint32_t last=base+0x920u;
        if(last>65536u || (memory->address<last &&
            (uint32_t)memory->address+memory->size>base))return ATARI8_MPT_UNSUPPORTED;
        if(config->bass.count>256u)return ATARI8_MPT_BAD_FORMAT;
        const uint16_t tables[]={config->bass_low_address,config->bass_high_address};
        for(unsigned i=0;i<2;++i)if(config->bass.count){
            uint32_t end=(uint32_t)tables[i]+(uint32_t)config->bass.count;
            if(end>65536u || (memory->address<end &&
                (uint32_t)memory->address+memory->size>tables[i]))return ATARI8_MPT_UNSUPPORTED;
        }
    }
    Atari8MptPlayer next={0};next.config=*config;
    Atari8MptResult r=atari8_mpt_engine_open(&next.engine,config->module,
        config->start_position,config->call_limit);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sequence_set_end_policy(&next.engine.sequence,config->end_policy);
    if(r!=ATARI8_MPT_OK)return r;
    unsigned lines=config->scanlines?config->scanlines:config->module->call_scanlines;
    if(!lines)return ATARI8_MPT_BAD_FORMAT;
    next.period=(uint64_t)lines*114u;
    r=atari8_mpt_pcm_open(&next.audio,config->rate,config->ntsc,config->dc_block,config->nonlinear);
    if(r!=ATARI8_MPT_OK)return r;
    for(unsigned command=0;command<=2;command+=2){
        Atari8MptInitFrame init;
        r=config->refresh?atari8_mpt_init_queue_refresh(&next.audio,command,
            config->module->load_address,config->init_address,next.audio.cycle,&init):
            atari8_mpt_init_queue(&next.audio,command,config->module->load_address,
                config->init_address,next.audio.cycle,&init);
        if(r!=ATARI8_MPT_OK)return r;
        int16_t scratch[256][2];size_t n;
        do{r=atari8_mpt_pcm_read(&next.audio,scratch,256,&n);}while(r==ATARI8_MPT_OK);
        if(r!=ATARI8_MPT_EOF)return r;
    }
    next.next_entry=next.audio.cycle;*s=next;return ATARI8_MPT_OK;
}
static Atari8MptResult queue_next(Atari8MptPlayer *s)
{
    if(s->config.stop_calls&&s->engine.sequence.calls>=s->config.stop_calls){s->eof=true;return ATARI8_MPT_EOF;}
    Atari8MptEngine engine=s->engine;Atari8MptControlClock clock=s->clock;
    Atari8MptPcm audio=s->audio;Atari8MptPlayFrame frame;
    Atari8MptPlaySchedule schedule={s->next_entry,0,s->config.play_address,
        s->config.bass_low_address,s->config.bass_high_address,s->config.refresh};
    Atari8MptResult r=atari8_mpt_play_pcm_step(&engine,&clock,&audio,&s->config.bass,&schedule,&frame);
    if(r==ATARI8_MPT_EOF){s->engine=engine;s->eof=true;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    uint64_t end=frame.return_cycle,missed=0;
    if(!frame.frame.control.stopped){
        uint64_t duration=end-s->next_entry;
        uint64_t slots=duration/s->period+(duration%s->period!=0);
        if(!slots)slots=1;
        if(slots>(UINT64_MAX-s->next_entry)/s->period)return ATARI8_MPT_LIMIT;
        end=s->next_entry+slots*s->period;missed=slots-1;
        if(missed>UINT64_MAX-s->missed_intervals)return ATARI8_MPT_LIMIT;
        /* PLAY has only planned writes: extend its unrendered queue from
         * the original drained audio, keeping the predicted engine/clock. */
        Atari8MptPcm extended=s->audio;
        r=atari8_mpt_pcm_queue(&extended,audio.events,audio.count,end);
        if(r!=ATARI8_MPT_OK)return r;
        audio=extended;
    }
    s->engine=engine;s->clock=clock;s->audio=audio;s->next_entry=end;
    s->missed_intervals+=missed;s->stop_pending=frame.frame.control.stopped;
    return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_player_read(Atari8MptPlayer *s,int16_t (*out)[2],size_t capacity,size_t *produced)
{
    if(produced)*produced=0;
    if(!s||!produced||!s->period||!s->audio.pcm.clock_units||
        (capacity&&!out)||capacity>SIZE_MAX/sizeof(*out))return ATARI8_MPT_BAD_FORMAT;
    if(!capacity)return ATARI8_MPT_OK;
    if(s->status!=ATARI8_MPT_OK)return s->status;
    while(!s->eof){
        size_t n;Atari8MptResult r=atari8_mpt_pcm_read(&s->audio,out+*produced,capacity-*produced,&n);
        *produced+=n;s->position+=n;
        if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF){s->status=r;return r;}
        if(r==ATARI8_MPT_EOF&&s->stop_pending){s->eof=true;break;}
        if(*produced==capacity)return ATARI8_MPT_OK;
        if(r==ATARI8_MPT_EOF){
            r=queue_next(s);
            if(r==ATARI8_MPT_EOF)break;
            if(r!=ATARI8_MPT_OK){s->status=r;return r;}
        }
    }
    return ATARI8_MPT_EOF;
}
Atari8MptResult atari8_mpt_player_reset(Atari8MptPlayer *s)
{
    if(!s||!s->period)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptPlayerConfig config=s->config;
    return atari8_mpt_player_open(s,&config);
}
Atari8MptResult atari8_mpt_player_seek(Atari8MptPlayer *s,uint64_t frame)
{
    if(!s||!s->period)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptPlayer next;Atari8MptResult r=atari8_mpt_player_open(&next,&s->config);
    if(r!=ATARI8_MPT_OK)return r;
    int16_t scratch[512][2];
    while(next.position<frame){
        uint64_t remaining=frame-next.position;size_t n;
        r=atari8_mpt_player_read(&next,scratch,remaining>512?512:(size_t)remaining,&n);
        if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF)return r;
        if(r==ATARI8_MPT_EOF&&next.position<frame)return ATARI8_MPT_OUT_OF_RANGE;
    }
    *s=next;return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_player_length(const Atari8MptPlayerConfig *config,
    uint64_t max_calls,uint64_t *frames)
{
    if(!config||!frames||!max_calls||max_calls>1000000u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptPlayer initial;
    Atari8MptResult r=atari8_mpt_player_open(&initial,config);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptControlCycle control={0};
    bool cut=config->stop_calls!=0;
    if(cut)control.end_calls=config->stop_calls;
    else{
        r=atari8_mpt_analyze_control(config->module,config->start_position,config->end_policy,max_calls,&control);
        if(r!=ATARI8_MPT_OK)return r;
        if(control.loop_calls)return ATARI8_MPT_UNSUPPORTED;
    }
    if(control.end_calls>max_calls)return ATARI8_MPT_LIMIT;
    if(control.end_calls>config->call_limit)return ATARI8_MPT_LIMIT;
    Atari8MptEngine engine=initial.engine;Atari8MptControlClock clock=initial.clock;
    Atari8MptRandomClock random=atari8_mpt_random_from_pokey(&initial.audio.core.pokey[0]);
    uint64_t cycle=initial.audio.cycle,origin=cycle,entry=initial.next_entry;
    for(uint64_t i=0;i<control.end_calls;++i){
        Atari8MptPlaySchedule schedule={entry,0,config->play_address,
            config->bass_low_address,config->bass_high_address,config->refresh};
        Atari8MptPlayFrame frame;
        r=atari8_mpt_play_time_step(&engine,&clock,&random,&cycle,&config->bass,&schedule,&frame);
        if(cut&&r==ATARI8_MPT_EOF)break; /* the song has its own, earlier end */
        if(r!=ATARI8_MPT_OK)return r;
        if(!frame.frame.control.stopped){
            uint64_t duration=cycle-entry,slots=duration/initial.period+(duration%initial.period!=0);
            if(!slots)slots=1;
            if(slots>(UINT64_MAX-entry)/initial.period)return ATARI8_MPT_LIMIT;
            entry+=slots*initial.period;
            atari8_mpt_random_advance(&random,entry-cycle);cycle=entry;
        }
    }
    /* Confirm a true zero-call EOF; LIMIT/corruption is never a length. */
    Atari8MptSequenceFrame unused;
    if(!cut&&(atari8_mpt_sequence_step(&engine.sequence,&unused)!=ATARI8_MPT_EOF ||
       engine.sequence.calls!=control.end_calls || engine.sequence.end_reason!=control.end_reason))
        return ATARI8_MPT_BAD_FORMAT;
    uint64_t delta=cycle-origin,den=initial.audio.pcm.clock_units,units=initial.audio.pcm.cycle_units;
    uint64_t whole=delta/den,tail=((delta%den)*units+initial.audio.pcm.phase)/den;
    if(whole>UINT64_MAX/units||whole*units>UINT64_MAX-tail)return ATARI8_MPT_LIMIT;
    *frames=whole*units+tail;return ATARI8_MPT_OK;
}
