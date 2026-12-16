#include "atari8_mpt_md2_stack.h"
#include "atari8_mpt_stack_play.h"
#include <string.h>
Atari8MptResult atari8_mpt_md2_stack_open(Atari8MptMd2Stack *s,const uint8_t initial[256],uint8_t sp)
{
    return atari8_mpt_stack_seed(s,initial,sp)?ATARI8_MPT_OK:ATARI8_MPT_BAD_FORMAT;
}
Atari8MptResult atari8_mpt_md2_stack_enter(Atari8MptMd2Stack *s,uint16_t return_pc)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    atari8_mpt_stack_word(s,(uint16_t)(return_pc-1u));return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stack_init_call(Atari8MptMd2Stack *s,
    unsigned command,uint16_t init,uint16_t return_pc)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(command!=0&&command!=2&&command!=3)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd2Stack next=*s;atari8_mpt_stack_word(&next,(uint16_t)(return_pc-1u));
    if(command==2)atari8_mpt_stack_residue(&next,0,(uint16_t)(init+0x75u));
    next.sp=s->sp;*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stack_step(Atari8MptMd2Stack *s,
    const Atari8MptMd2Exec *entry,const Atari8MptMd2ExecFrame *frame)
{
    if(!s||!entry||!frame||frame->pc!=entry->pc||frame->begin_cycle!=entry->cycle||
       frame->end_cycle<=frame->begin_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Stack next=*s;
    unsigned offset=(uint16_t)(entry->pc-(entry->in_melody?entry->melody_address:entry->pair_address));
    if(!entry->in_melody&&(offset==14u||offset==55u))atari8_mpt_stack_word(&next,(uint16_t)(entry->pc+2u));
    else if((entry->in_melody&&(offset==29u||offset==48u))||(!entry->in_melody&&offset==71u)){
        uint16_t expected=entry->in_melody?entry->return_pc:0xffffu;
        if((uint16_t)(atari8_mpt_stack_peek(&next)+1u)!=expected)return ATARI8_MPT_BAD_FORMAT;
        next.sp=(uint8_t)(next.sp+2u);
    }
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stack_play(Atari8MptMd2Stack *s,
    const Atari8MptMd2Exec *entry,const Atari8MptMd2Player *before,
    const Atari8MptMd2PlayerFrame *frame,uint16_t play,uint16_t wrapper)
{
    if(!s||!entry||!before||!frame||!before->control.sequence.module||
       !before->control.sequence.module->data||
       before->control.sequence.module!=before->instrument.module||
       before->control.sequence.module!=entry->sampler.melody.module||
       before->control.sequence.module->variant!=ATARI8_MPT_MD2||
       (uint32_t)play+0x82au!=entry->pair_address||
       wrapper>65527u||(entry->flags&0x18u)||(entry->flags&0x20u)==0)
        return ATARI8_MPT_BAD_FORMAT;
    if(entry->in_melody&&(uint16_t)(atari8_mpt_stack_peek(s)+1u)!=entry->return_pc)return ATARI8_MPT_BAD_FORMAT;
    uint8_t live=0;
    if(!frame->samples.music.stopped)for(unsigned ch=0;ch<2;++ch){
        const Atari8MptChannel *voice=&frame->samples.music.channels[ch];
        if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
        if(voice->instrument_selected&&before->control.sequence.module->instruments[voice->instrument].data)
            live|=(uint8_t)(1u<<ch);
    }
    Atari8MptStackContext context={entry->pc,entry->a,entry->x,entry->y,entry->flags};
    return atari8_mpt_stack_project_play(s,&context,&before->control.sequence,&before->instrument,
        &frame->samples.music,&frame->registers,live,play,wrapper,2);
}

bool atari8_mpt_md2_stack_read(const Atari8MptMd2Stack *s,uint16_t address,uint8_t *out)
{
    return atari8_mpt_stack_read(s,address,out);
}
