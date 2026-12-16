#ifndef ATARI8_MPT_STACK_H
#define ATARI8_MPT_STACK_H
#include "atari8_mpt.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
/* Byte storage shared by native MPT sampler profiles. These operations do
 * not supply CPU cycles or infer the caller's stack convention. */
typedef struct {uint8_t bytes[256],sp;} Atari8MptStack;
static inline void atari8_mpt_stack_push(Atari8MptStack *s,uint8_t byte)
{s->bytes[s->sp--]=byte;}
static inline void atari8_mpt_stack_word(Atari8MptStack *s,uint16_t value)
{atari8_mpt_stack_push(s,(uint8_t)(value>>8));atari8_mpt_stack_push(s,(uint8_t)value);}
static inline uint16_t atari8_mpt_stack_peek(const Atari8MptStack *s)
{return (uint16_t)(s->bytes[(uint8_t)(s->sp+1u)]|((unsigned)s->bytes[(uint8_t)(s->sp+2u)]<<8));}
static inline void atari8_mpt_stack_residue(Atari8MptStack *s,unsigned depth,uint16_t address)
{uint8_t sp=s->sp;s->sp=(uint8_t)(sp-depth);atari8_mpt_stack_word(s,address);s->sp=sp;}
static inline bool atari8_mpt_stack_seed(Atari8MptStack *s,const uint8_t initial[256],uint8_t sp)
{
    if(!s)return false;
    Atari8MptStack next={{0},sp};if(initial)memcpy(next.bytes,initial,256);
    *s=next;return true;
}
static inline bool atari8_mpt_stack_read(const Atari8MptStack *s,uint16_t address,uint8_t *out)
{
    if(!s||!out||(address&0xff00u)!=0x100u)return false;
    *out=s->bytes[address&255u];return true;
}
/* ASAP Do6502Init writes D1FF at 1FE/1FF and forces SP=FD; after
 * completed INIT 0/3/2 the outer RTS leaves SP=FF. No host JSR push.
 * INIT 2 additionally leaves its internal INIC2 JSR residue at 1FC/1FD. */
static inline Atari8MptResult atari8_mpt_stack_asap_init(Atari8MptStack *s,
    unsigned command,uint16_t init)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(command!=0&&command!=2&&command!=3)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptStack next=*s;next.bytes[0xfe]=0xff;next.bytes[0xff]=0xd1;next.sp=0xfd;
    if(command==2)atari8_mpt_stack_residue(&next,0,(uint16_t)(init+0x75u));
    next.sp=0xff;*s=next;return ATARI8_MPT_OK;
}
/* Direct pending INIT 5/6 after mode-0 service, with no synthetic outer
 * return frame. INIT 5 reaches J7 with K1's JSR frame, overwriting NOPY's
 * temporary return at that depth. INIT 6 reaches K2 without a stack write.
 * Retains previous wrapper/PLAY residue and supports physical SP wrapping. */
static inline Atari8MptResult atari8_mpt_stack_mode0_sampler_init(Atari8MptStack *s,
    unsigned command,uint16_t init)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(command!=5&&command!=6)return ATARI8_MPT_UNSUPPORTED;
    if(command==5)atari8_mpt_stack_word(s,(uint16_t)(init+0x134u));
    return ATARI8_MPT_OK;
}
#endif
