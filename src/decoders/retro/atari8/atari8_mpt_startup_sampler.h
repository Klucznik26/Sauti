#ifndef ATARI8_MPT_STARTUP_SAMPLER_H
#define ATARI8_MPT_STARTUP_SAMPLER_H
#include "atari8_mpt_startup.h"
#include "atari8_mpt_md1_player.h"
#include "atari8_mpt_md1_exec.h"
#include "atari8_mpt_md2_player.h"
#include "atari8_mpt_md2_exec.h"
/* Bind the queued bootstrap to the borrowed bank and existing instruction
 * executor. The source remains unchanged; both outputs commit together.
 * Execution is allowed only after startup.audio drains to sampler.end_cycle.
 * No fabricated whole RAM, music scheduling or end-of-song policy. */
static inline Atari8MptResult atari8_mpt_startup_md1_sampler(Atari8MptMd1Player *player,
    Atari8MptMd1Exec *exec,const Atari8MptStartup *s,const Atari8MptStartupFrame *frame,
    const Atari8MptBank *bank)
{
    if(!player||!exec||!s||!frame||!bank||s->mode0.sequence.calls!=1u||
       frame->sampler.boundary!=ATARI8_MPT_INIT_MD1_J7||
       s->audio.end_cycle!=frame->sampler.end_cycle||
       frame->sampler_context.pc!=frame->sampler.next_address||
       frame->sampler_context.pc!=(uint32_t)s->resident.address+0x780u||
       frame->sampler_context.a!=1||frame->sampler_context.y!=5||
       (frame->sampler_context.flags&0x38u)!=0x20u)return ATARI8_MPT_BAD_FORMAT;
    if((bank->variant!=ATARI8_MPT_D8&&bank->variant!=ATARI8_MPT_D15)||
       frame->sampler_context.x!=(bank->variant==ATARI8_MPT_D15))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd1Player p;Atari8MptMd1Exec e;
    Atari8MptResult r=atari8_mpt_md1_player_from_mode0(&p,&s->mode0,&s->clock,bank);
    if(r==ATARI8_MPT_OK)r=atari8_mpt_md1_exec_open(&e,bank,(uint16_t)(s->resident.address+0x6cdu),frame->sampler.end_cycle,true);
    if(r!=ATARI8_MPT_OK)return r;
    e.a=frame->sampler_context.a;e.x=frame->sampler_context.x;e.y=frame->sampler_context.y;e.flags=frame->sampler_context.flags;
    *player=p;*exec=e;return ATARI8_MPT_OK;
}
static inline Atari8MptResult atari8_mpt_startup_md2_sampler(Atari8MptMd2Player *player,
    Atari8MptMd2Exec *exec,const Atari8MptStartup *s,const Atari8MptStartupFrame *frame,
    const Atari8MptBank *bank,bool ntsc)
{
    if(!player||!exec||!s||!frame||!bank||s->mode0.sequence.calls!=1u||
       frame->sampler.boundary!=ATARI8_MPT_INIT_MD2_K2||
       s->audio.end_cycle!=frame->sampler.end_cycle||
       frame->sampler_context.pc!=frame->sampler.next_address||
       frame->sampler_context.pc!=(uint32_t)s->resident.address+0x82du||
       frame->sampler_context.a!=0xad||frame->sampler_context.y||
       (frame->sampler_context.flags&0x38u)!=0x20u)return ATARI8_MPT_BAD_FORMAT;
    if(bank->variant!=ATARI8_MPT_D8||s->audio.core.pokey[0].clock_hz!=(ntsc?1789773u:1773447u))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd2Tables tables={s->resident.bytes+0x645u,s->resident.bytes+0x681u,s->resident.bytes+0x545u,256,256};
    Atari8MptMd2Player p;Atari8MptMd2Exec e;Atari8MptWrite init;
    Atari8MptResult r=atari8_mpt_md2_player_from_mode0(&p,&s->mode0,&s->clock,bank,
        (uint16_t)(s->resident.address+0x811u),&tables,&init);
    Atari8MptMd2PairTiming timing={frame->sampler.end_cycle,(uint16_t)(s->resident.address+0x82du),
        (uint16_t)(s->resident.address+0x875u),(uint16_t)(s->resident.address+0x545u+s->clock.volume_level*16u),ntsc,true,true};
    if(r==ATARI8_MPT_OK)r=atari8_mpt_md2_exec_open(&e,&p.control.sampler,&timing);
    if(r!=ATARI8_MPT_OK)return r;
    e.a=frame->sampler_context.a;e.x=frame->sampler_context.x;e.y=frame->sampler_context.y;e.flags=frame->sampler_context.flags;
    *player=p;*exec=e;return ATARI8_MPT_OK;
}
#endif
