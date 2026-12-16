#include "atari8_mpt_md1_stack.h"
#include "atari8_mpt_stack_play.h"
Atari8MptResult atari8_mpt_md1_stack_open(Atari8MptMd1Stack *s,const uint8_t initial[256],uint8_t sp)
{return atari8_mpt_stack_seed(s,initial,sp)?ATARI8_MPT_OK:ATARI8_MPT_BAD_FORMAT;}
Atari8MptResult atari8_mpt_md1_stack_init_call(Atari8MptMd1Stack *s,unsigned cmd,uint16_t init,uint16_t ret)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(cmd!=0&&cmd!=2&&cmd!=3)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd1Stack next=*s;atari8_mpt_stack_word(&next,(uint16_t)(ret-1u));
    if(cmd==2)atari8_mpt_stack_residue(&next,0,(uint16_t)(init+0x75u));
    next.sp=s->sp;*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stack_sampler(Atari8MptMd1Stack *s,uint16_t init,uint16_t ret)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(ret!=0xffffu)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd1Stack next=*s;atari8_mpt_stack_word(&next,(uint16_t)(ret-1u));
    atari8_mpt_stack_word(&next,(uint16_t)(init+0x134u));*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stack_step(Atari8MptMd1Stack *s,
    const Atari8MptMd1Exec *entry,const Atari8MptMd1ExecFrame *frame)
{
    if(!s||!entry||!frame||frame->pc!=entry->pc||frame->begin_cycle!=entry->cycle||
       frame->end_cycle<=frame->begin_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Stack next=*s;unsigned offset=(uint16_t)(entry->pc-entry->init_address-0xb3u);
    if(offset==127u)atari8_mpt_stack_word(&next,(uint16_t)(entry->pc+2u));
    else if(offset==61u||offset==65507u||offset==135u){
        uint16_t expected=offset==135u?0xffffu:(uint16_t)(entry->init_address+0x135u);
        if((uint16_t)(atari8_mpt_stack_peek(&next)+1u)!=expected)return ATARI8_MPT_BAD_FORMAT;
        next.sp=(uint8_t)(next.sp+2u);
    }
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_stack_play(Atari8MptMd1Stack *s,
    const Atari8MptMd1Exec *entry,const Atari8MptMd1Player *before,
    const Atari8MptMd1PlayerFrame *frame,uint16_t play,uint16_t wrapper)
{
    if(!s||!entry||!before||!frame||!before->sequence.module||!before->sequence.module->data||
       before->sequence.module!=before->instrument.module||before->sequence.module!=before->sampler.module||
       before->sequence.module->variant!=ATARI8_MPT_MD1||
       (uint32_t)play+0x6cau!=entry->init_address||wrapper>65521u||
       (entry->flags&0x38u)!=0x20u||entry->returned)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptStackContext context={entry->pc,entry->a,entry->x,entry->y,entry->flags};
    return atari8_mpt_stack_project_play(s,&context,&before->sequence,&before->instrument,
        &frame->music.control,&frame->music.registers,frame->live_instruments,play,wrapper,1);
}

bool atari8_mpt_md1_stack_read(const Atari8MptMd1Stack *s,uint16_t address,uint8_t *out)
{return atari8_mpt_stack_read(s,address,out);}
