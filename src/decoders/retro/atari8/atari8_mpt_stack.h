#ifndef ATARI8_MPT_STACK_H
#define ATARI8_MPT_STACK_H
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
#endif
