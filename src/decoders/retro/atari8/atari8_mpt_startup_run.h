#ifndef ATARI8_MPT_STARTUP_RUN_H
#define ATARI8_MPT_STARTUP_RUN_H
#include "atari8_mpt_startup_sampler.h"
#include "atari8_mpt_md1_run.h"
#include "atari8_mpt_md2_run.h"
/* First PLAY was admitted at frame origin + 9; subsequent requests stay
 * anchored to that origin, not to admission or completion of the first call.
 * This composes the existing instruction-boundary grid, not ASAP's coarse
 * scanline-event scheduler. Stack/RAM projection and audio draining remain
 * the owner's responsibility. Explicit STOP drains through the sampler's
 * internal calls and stops before its unframed outer RTS; that instruction
 * and any target outside the known player are not executed. TRACK0 remains
 * the existing finite-policy checkpoint, not a physical driver STOP. Legacy
 * run constructors retain their synthetic outer-return profile. No tail
 * silence or invented return frame is appended. */
static inline Atari8MptResult atari8_mpt_startup_next_play(
    const Atari8MptStartup *s,unsigned scanlines,uint64_t *out)
{
    if(!s||!out||s->first_service<9u||!scanlines||scanlines>65535u)
        return ATARI8_MPT_BAD_FORMAT;
    uint64_t origin=s->first_service-9u,period=(uint64_t)scanlines*114u;
    if(origin>UINT64_MAX-period)return ATARI8_MPT_LIMIT;
    *out=origin+period;return ATARI8_MPT_OK;
}
/* Queue bootstrap first; these constructors may be called before draining.
 * A too-early next deadline (before sampler entry) is rejected by run_open.
 * Neither constructor consumes audio or changes the borrowed startup/bank.
 * Player/run outputs commit together, preserving the bootstrap I/V state. */
static inline Atari8MptResult atari8_mpt_startup_md1_run(Atari8MptMd1Player *player,
    Atari8MptMd1Run *run,const Atari8MptStartup *s,const Atari8MptStartupFrame *frame,
    const Atari8MptBank *bank,unsigned scanlines)
{
    if(!player||!run)return ATARI8_MPT_BAD_FORMAT;
    uint64_t first;Atari8MptMd1Player p;Atari8MptMd1Exec e;Atari8MptMd1Run r;
    Atari8MptResult status=atari8_mpt_startup_next_play(s,scanlines,&first);
    if(status==ATARI8_MPT_OK)status=atari8_mpt_startup_md1_sampler(&p,&e,s,frame,bank);
    if(status==ATARI8_MPT_OK)status=atari8_mpt_md1_run_open_entry(&r,&e,first,scanlines);
    if(status!=ATARI8_MPT_OK)return status;
    r.stop_before_outer_rts=true;
    *player=p;*run=r;return ATARI8_MPT_OK;
}
static inline Atari8MptResult atari8_mpt_startup_md2_run(Atari8MptMd2Player *player,
    Atari8MptMd2Run *run,const Atari8MptStartup *s,const Atari8MptStartupFrame *frame,
    const Atari8MptBank *bank,unsigned scanlines,bool ntsc)
{
    if(!player||!run)return ATARI8_MPT_BAD_FORMAT;
    uint64_t first;Atari8MptMd2Player p;Atari8MptMd2Exec e;Atari8MptMd2Run r;
    Atari8MptResult status=atari8_mpt_startup_next_play(s,scanlines,&first);
    if(status==ATARI8_MPT_OK)status=atari8_mpt_startup_md2_sampler(&p,&e,s,frame,bank,ntsc);
    if(status==ATARI8_MPT_OK)status=atari8_mpt_md2_run_open(&r,&e,
        (uint16_t)(s->resident.address+0x545u),first,scanlines);
    if(status!=ATARI8_MPT_OK)return status;
    r.stop_before_outer_rts=true;
    *player=p;*run=r;return ATARI8_MPT_OK;
}
#endif
