#include "atari8_mpt_md1_stack.h"
#include "atari8_mpt_kernels.h"
static uint16_t relocated(uint16_t play,unsigned address){return (uint16_t)(play+address-0x503u);}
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
    const Atari8Mpt *module=before->sequence.module;const Atari8MptSequenceFrame *control=&frame->music.control;
    Atari8MptMd1Stack next=*s;
    atari8_mpt_stack_word(&next,entry->pc);atari8_mpt_stack_push(&next,(uint8_t)(entry->flags|0x30u));
    atari8_mpt_stack_push(&next,entry->a);atari8_mpt_stack_push(&next,entry->x);atari8_mpt_stack_push(&next,entry->y);
    atari8_mpt_stack_word(&next,(uint16_t)(wrapper+8u));
    if(!control->stopped){
        if(control->row_decoded)for(int ch=3;ch>=0;--ch){
            const Atari8MptChannel *old=&before->sequence.channels[ch],*voice=&control->channels[ch];
            if(old->pattern>=64u||voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            if(((uint8_t)(old->skip-1u)&128u)&&module->patterns[old->pattern].data){
                atari8_mpt_stack_residue(&next,0,relocated(play,0x597));
                if((control->flags[ch]&ATARI8_MPT_EVENT_NOTE)&&voice->instrument!=31u&&
                   (frame->live_instruments&(1u<<ch)))
                    atari8_mpt_stack_residue(&next,2,relocated(play,0x846));
            }
        }
        for(int ch=3;ch>=0;--ch){
            const Atari8MptChannel *voice=&control->channels[ch];
            const Atari8MptEnvelopeFrame *env=&frame->music.registers.envelopes[ch];
            if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            if(!env->active)continue;
            Atari8MptFrequency frequency=before->instrument.channels[ch];
            if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE){
                Atari8MptSpan span=module->instruments[voice->instrument];
                if(!span.data||span.data<module->data||(size_t)(span.data-module->data)>module->size||
                   module->size-(size_t)(span.data-module->data)<34u||!module->frequency_tables)return ATARI8_MPT_BAD_FORMAT;
                sauti_mpt_note(&frequency,module->frequency_tables,voice->pitch,
                    (uint16_t)(span.data[32]|((unsigned)span.data[33]<<8)));
            }
            if(env->action){
                if(env->action>7u)return ATARI8_MPT_BAD_FORMAT;
                atari8_mpt_stack_residue(&next,0,relocated(play,0x6cc));
                if(env->action==3u)atari8_mpt_stack_residue(&next,2,relocated(play,0x9a0));
            }else{
                atari8_mpt_stack_residue(&next,0,relocated(play,0x708));
                if(frequency.mode>7u)return ATARI8_MPT_BAD_FORMAT;
                if(!frequency.delay)switch(frequency.mode){
                case 3:case 5:atari8_mpt_stack_residue(&next,0,relocated(play,0x921));break;
                case 6:atari8_mpt_stack_residue(&next,0,relocated(play,0x944));break;
                case 7:atari8_mpt_stack_residue(&next,0,relocated(play,0x951));
                    atari8_mpt_stack_residue(&next,2,relocated(play,0x9a0));break;
                default:break;
                }
                if(ch<2&&(env->audctl&(ch==0?4u:2u)))atari8_mpt_stack_residue(&next,0,relocated(play,0x5f0));
            }
        }
    }
    next.sp=s->sp;*s=next;return ATARI8_MPT_OK;
}
bool atari8_mpt_md1_stack_read(const Atari8MptMd1Stack *s,uint16_t address,uint8_t *out)
{return atari8_mpt_stack_read(s,address,out);}
