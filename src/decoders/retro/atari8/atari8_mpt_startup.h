#ifndef ATARI8_MPT_STARTUP_H
#define ATARI8_MPT_STARTUP_H
#include "atari8_mpt_init.h"
#include "atari8_mpt_memory.h"
#include "atari8_mpt_resident.h"
#include "atari8_mpt_stack_play.h"
#include "atari8_mpt_play_pcm.h"
#include "atari8_cpu_clock.h"
typedef struct {
    Atari8MptEngine mode0;
    Atari8MptControlClock clock;
    Atari8MptResident resident;
    Atari8MptZeroPage zero_page;
    Atari8MptStack stack;
    Atari8MptPcm audio;
    Atari8MptStackContext pending;
    uint64_t first_service;
} Atari8MptStartup;
typedef struct {
    const Atari8Mpt *module;
    const uint8_t *cold;
    size_t cold_size;
    uint64_t call_limit;
    uint32_t rate;
    uint16_t player_address,bank_header;
    unsigned start_position;
    Atari8MptVariant bank_variant;
    Atari8MptEndPolicy end_policy;
    bool ntsc,dc_block,nonlinear;
} Atari8MptStartupConfig;
/* Cold MD1/MD2 prefix through complete framed INIT 0/3/2. Returns BEFORE
 * the first preserving PLAY and before pending sampler INIT 5/6 executes.
 * Owns snapshots of known ZP/stack/resident, borrows the parsed music image.
 * Bank header/format are explicit; bank loading/binding remains caller-owned.
 * Three hardware frames elapse, but user PCM starts with a fresh integrator,
 * position and sample phase. First service is at cycle 9 of the next frame;
 * subsequent instruction edges use Sauti's physical refresh clock.
 * No allocation, CPU execution, sampler, repeated-call grid or public API.
 * Source/config/output must not alias; errors preserve output. */
static inline Atari8MptResult atari8_mpt_startup_prefix_open(Atari8MptStartup *s,
    const Atari8MptStartupConfig *c)
{
    if(!s||!c||!c->module||!c->cold||c->start_position>=128u)return ATARI8_MPT_BAD_FORMAT;
    if((c->module->variant!=ATARI8_MPT_MD1&&c->module->variant!=ATARI8_MPT_MD2)||
       (c->bank_variant!=ATARI8_MPT_D8&&c->bank_variant!=ATARI8_MPT_D15)||
       (c->module->variant==ATARI8_MPT_MD2&&c->bank_variant!=ATARI8_MPT_D8))return ATARI8_MPT_UNSUPPORTED;
    if(c->player_address<0x200u||(uint32_t)c->player_address+ATARI8_MPT_RESIDENT_SIZE>0xd000u)
        return ATARI8_MPT_BAD_FORMAT;
    if(c->module->load_address<0x200u||c->module->end_address>=0xd000u||
       (c->module->load_address<(uint32_t)c->player_address+ATARI8_MPT_RESIDENT_SIZE&&
        c->player_address<=c->module->end_address))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptStartup next={0};
    Atari8MptResult r=atari8_mpt_engine_open_mode0(&next.mode0,c->module,c->start_position,c->call_limit);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sequence_set_end_policy(&next.mode0.sequence,c->end_policy);if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_resident_open_mode0(&next.resident,c->cold,c->cold_size,
        (uint16_t)(c->player_address+3u),&next.mode0.sequence);if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_zero_page_open_mode0(&next.zero_page,NULL,c->bank_header);if(r!=ATARI8_MPT_OK)return r;
    if(!atari8_mpt_stack_seed(&next.stack,NULL,0xff))return ATARI8_MPT_BAD_FORMAT;
    r=atari8_mpt_pcm_open(&next.audio,c->rate,c->ntsc,c->dc_block,c->nonlinear);if(r!=ATARI8_MPT_OK)return r;
    const unsigned commands[]={0,3,2};
    for(unsigned i=0;i<3;++i){
        Atari8MptFramedInitFrame frame;
        r=atari8_mpt_framed_init_queue(&next.audio,commands[i],c->module->load_address,
            c->player_address,next.audio.cycle,c->ntsc,&frame);if(r!=ATARI8_MPT_OK)return r;
        int16_t discard[128][2];size_t n;
        do{r=atari8_mpt_pcm_read(&next.audio,discard,128,&n);}while(r==ATARI8_MPT_OK);
        if(r!=ATARI8_MPT_EOF)return r;
        r=atari8_mpt_stack_asap_init(&next.stack,commands[i],(uint16_t)(c->player_address+0x6cdu));
        if(r!=ATARI8_MPT_OK)return r;
    }
    Atari8Pcm fresh;
    bool ok=c->ntsc?atari8_pcm_init_ntsc_exact(&fresh,c->rate,1,c->dc_block):
        atari8_pcm_init(&fresh,next.audio.core.pokey[0].clock_hz,c->rate,1,c->dc_block);
    if(!ok)return ATARI8_MPT_UNSUPPORTED;
    atari8_pcm_set_band_limited(&fresh,c->dc_block);
    next.audio.pcm=fresh;next.audio.position=next.audio.end_position=0;
    next.audio.count=next.audio.index=0;memset(next.audio.events,0,sizeof next.audio.events);
    next.pending=(Atari8MptStackContext){c->player_address,
        (uint8_t)(c->module->variant==ATARI8_MPT_MD1?5:6),
        (uint8_t)(c->bank_variant==ATARI8_MPT_D15),2,(uint8_t)(0x20u|atari8_mpt_init_overflow(c->module->load_address))};
    next.first_service=next.audio.cycle+9u;
    *s=next;return ATARI8_MPT_OK;
}
typedef struct {
    Atari8MptPlayFrame music;
    Atari8MptSamplerInitFrame sampler;
    Atari8MptStackContext sampler_context;
    uint64_t wrapper_end;
    bool music_stopped;
} Atari8MptStartupFrame;
static inline bool atari8_mpt_startup_clock(uint64_t entry,uint32_t cycles,uint64_t *out)
{
    uint64_t delta=sauti_atari8_cpu_clocks((uint32_t)(entry%114u),cycles);
    if(entry>UINT64_MAX-delta)return false;
    *out=entry+delta;return true;
}
/* Queue the user-visible first preserving PLAY and direct INIT 5/6 in one
 * transaction. Leaves the audio undrained for the caller; no initial PCM is
 * discarded. Known RAM/stack/control state is already projected to J7/K2,
 * but instruction execution must wait until the entire queue drains.
 * pending retains the original interrupted INIT context; sampler_context
 * describes the new boundary, including the inherited I/V and actual Y.
 * This is a one-shot transition, not the subsequent periodic-call grid. */
static inline Atari8MptResult atari8_mpt_startup_first_queue(Atari8MptStartup *s,
    const Atari8MptBassTable *bass,Atari8MptStartupFrame *out)
{
    if(!s||!out||!s->mode0.sequence.module||s->mode0.sequence.calls||
       s->audio.cycle!=s->audio.end_cycle||s->audio.index!=s->audio.count||
       s->pending.pc!=s->resident.address||s->pending.y!=2||s->stack.sp!=255||
       (s->pending.flags!=0x20&&s->pending.flags!=0x60)||s->pending.x>1u)
        return ATARI8_MPT_BAD_FORMAT;
    bool md1=s->mode0.sequence.module->variant==ATARI8_MPT_MD1;
    if((!md1&&s->mode0.sequence.module->variant!=ATARI8_MPT_MD2)||
       s->pending.a!=(md1?5:6)||(!md1&&s->pending.x))return ATARI8_MPT_UNSUPPORTED;
    if(s->audio.cycle>UINT64_MAX-9u)return ATARI8_MPT_LIMIT;
    if(s->first_service!=s->audio.cycle+9u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptStartup next=*s;Atari8MptStartupFrame result={0};uint64_t entry;
    if(!atari8_mpt_startup_clock(s->first_service,22,&entry))return ATARI8_MPT_LIMIT;
    uint16_t play=(uint16_t)(s->resident.address+3u),init=(uint16_t)(s->resident.address+0x6cdu);
    Atari8MptPlaySchedule schedule={entry,0,play,(uint16_t)(play+0x4c3u),(uint16_t)(play+0x502u),true};
    Atari8MptResult r=atari8_mpt_play_pcm_step(&next.mode0,&next.clock,&next.audio,bass,&schedule,&result.music);
    if(r!=ATARI8_MPT_OK)return r;
    if(!atari8_mpt_startup_clock(result.music.return_cycle,22,&result.wrapper_end))return ATARI8_MPT_LIMIT;
    uint64_t dispatch;if(!atari8_mpt_startup_clock(result.wrapper_end,3,&dispatch))return ATARI8_MPT_LIMIT;
    r=atari8_mpt_sampler_init_plan(s->pending.a,s->pending.x,init,dispatch,true,&result.sampler);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptPcmEvent events[ATARI8_MPT_PCM_EVENTS];unsigned count=next.audio.count;
    if(count+result.sampler.write_count>ATARI8_MPT_PCM_EVENTS)return ATARI8_MPT_LIMIT;
    memcpy(events,next.audio.events,count*sizeof events[0]);
    if(result.sampler.write_count)events[count++]=result.sampler.write;
    next.audio=s->audio;r=atari8_mpt_pcm_queue(&next.audio,events,count,result.sampler.end_cycle);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_stack_mode0_play(&next.stack,&s->pending,&s->mode0,&result.music.frame,play,0xd200);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_zero_page_mode0_play(&next.zero_page,&next.mode0,&result.music.frame);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_resident_mode0_play(&next.resident,&s->mode0,&next.mode0,&result.music.frame,&next.clock);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_resident_mode0_sampler_init_regs(&next.resident,s->pending.a,s->pending.x,s->pending.y);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_zero_page_mode0_sampler_init(&next.zero_page,s->pending.a,(uint16_t)(s->resident.address+0x811u));
    if(r==ATARI8_MPT_OK)r=atari8_mpt_stack_mode0_sampler_init(&next.stack,s->pending.a,init);
    if(r!=ATARI8_MPT_OK)return r;
    result.sampler_context=(Atari8MptStackContext){result.sampler.next_address,
        (uint8_t)(md1?1:0xad),s->pending.x,(uint8_t)(md1?5:0),
        (uint8_t)((s->pending.flags&0x44u)|0x20u|(md1?s->pending.x:2u))};
    result.music_stopped=result.music.frame.control.stopped;
    *s=next;*out=result;return ATARI8_MPT_OK;
}
#endif
