#ifndef ATARI8_MPT_STARTUP_H
#define ATARI8_MPT_STARTUP_H
#include "atari8_mpt_init.h"
#include "atari8_mpt_memory.h"
#include "atari8_mpt_resident.h"
#include "atari8_mpt_stack_play.h"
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
    next.audio.pcm=fresh;next.audio.position=next.audio.end_position=0;
    next.audio.count=next.audio.index=0;memset(next.audio.events,0,sizeof next.audio.events);
    unsigned low=(c->module->load_address+0x40u)&255u;
    next.pending=(Atari8MptStackContext){c->player_address,
        (uint8_t)(c->module->variant==ATARI8_MPT_MD1?5:6),
        (uint8_t)(c->bank_variant==ATARI8_MPT_D15),2,(uint8_t)(0x20u|(low>=128u?0x40u:0))};
    next.first_service=next.audio.cycle+9u;
    *s=next;return ATARI8_MPT_OK;
}
#endif
