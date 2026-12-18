#ifndef ATARI8_MPT_RANDOM_CLOCK_H
#define ATARI8_MPT_RANDOM_CLOCK_H
#include "atari8_mpt_kernels.h"
#include "atari8_pokey.h"

/* Minimal RANDOM timeline for metadata analysis only. Not a substitute for
 * POKEY waveform, timer, IRQ, serial or PCM state. The shared shift chain,
 * two selector stages and deterministic reset's first clock are retained. */
typedef struct {
    uint32_t shared;
    uint8_t select_delay,feedback_delay,audctl,skctl;
    bool initial_delay;
} Atari8MptRandomClock;
static inline void atari8_mpt_random_reset(Atari8MptRandomClock *s)
{*s=(Atari8MptRandomClock){0x100ffu,0,0,0,3,true};}
static inline Atari8MptRandomClock atari8_mpt_random_from_pokey(const Atari8Pokey *p)
{
    Atari8MptRandomClock s={p->poly_shared,p->poly_select_delay,p->poly_feedback_delay,
        p->audctl,p->skctl,p->initial_poly_delay};return s;
}
static inline void atari8_mpt_random_advance(Atari8MptRandomClock *s,uint64_t clocks)
{
    /* Two actual clocks settle a selector write even when the previous
     * selection and feedback stage disagree. Reset delay affects only the
     * first shared-state update, not progression of those two stages. */
    for(unsigned i=0;i<2&&clocks;++i,--clocks){
        uint32_t previous=s->shared,feedback=1u^(((previous>>13)^(previous>>8))&1u);
        bool init=!(s->skctl&3u);
        uint32_t top=init?0u:s->select_delay?(feedback&s->feedback_delay):(previous&1u);
        s->shared=((previous>>1)&0xff7fu)|(feedback<<7)|(top<<16);
        s->feedback_delay=s->select_delay;s->select_delay=s->audctl>>7;
        if(s->initial_delay&&!init)s->shared=previous;
        s->initial_delay=false;
    }
    if(clocks)s->shared=sauti_mpt_random_jump(s->shared,clocks,
        !(s->skctl&3u)?2u:s->select_delay?1u:0u);
}
static inline bool atari8_mpt_random_write(Atari8MptRandomClock *s,uint16_t address,uint8_t value)
{
    if((address&0xff00u)!=0xd200u)return false;
    unsigned reg=address&15u;
    if(reg==8)s->audctl=value;
    else if(reg==15)s->skctl=value;
    else if(reg>7)return false;
    return true;
}
static inline uint8_t atari8_mpt_random_value(const Atari8MptRandomClock *s)
{return (uint8_t)~(s->shared>>8);}
#endif
