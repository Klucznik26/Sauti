#include "atari8_mpt_md2_stack.h"
#include "atari8_mpt_kernels.h"
#include <string.h>
static void push(Atari8MptMd2Stack *s,uint8_t byte){s->bytes[s->sp--]=byte;}
static void word(Atari8MptMd2Stack *s,uint16_t value){push(s,(uint8_t)(value>>8));push(s,(uint8_t)value);}
static uint16_t peek(const Atari8MptMd2Stack *s)
{return (uint16_t)(s->bytes[(uint8_t)(s->sp+1u)]|((unsigned)s->bytes[(uint8_t)(s->sp+2u)]<<8));}
static void residue(Atari8MptMd2Stack *s,unsigned depth,uint16_t address)
{
    uint8_t sp=s->sp;s->sp=(uint8_t)(sp-depth);word(s,address);s->sp=sp;
}
static uint16_t relocated(uint16_t play,unsigned address){return (uint16_t)(play+address-0x503u);}
Atari8MptResult atari8_mpt_md2_stack_open(Atari8MptMd2Stack *s,const uint8_t initial[256],uint8_t sp)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Stack next={{0},sp};if(initial)memcpy(next.bytes,initial,256);
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stack_enter(Atari8MptMd2Stack *s,uint16_t return_pc)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    word(s,(uint16_t)(return_pc-1u));return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stack_init_call(Atari8MptMd2Stack *s,
    unsigned command,uint16_t init,uint16_t return_pc)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    if(command!=0&&command!=2&&command!=3)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd2Stack next=*s;word(&next,(uint16_t)(return_pc-1u));
    if(command==2)residue(&next,0,(uint16_t)(init+0x75u));
    next.sp=s->sp;*s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_stack_step(Atari8MptMd2Stack *s,
    const Atari8MptMd2Exec *entry,const Atari8MptMd2ExecFrame *frame)
{
    if(!s||!entry||!frame||frame->pc!=entry->pc||frame->begin_cycle!=entry->cycle||
       frame->end_cycle<=frame->begin_cycle)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Stack next=*s;
    unsigned offset=(uint16_t)(entry->pc-(entry->in_melody?entry->melody_address:entry->pair_address));
    if(!entry->in_melody&&(offset==14u||offset==55u))word(&next,(uint16_t)(entry->pc+2u));
    else if((entry->in_melody&&(offset==29u||offset==48u))||(!entry->in_melody&&offset==71u)){
        uint16_t expected=entry->in_melody?entry->return_pc:0xffffu;
        if((uint16_t)(peek(&next)+1u)!=expected)return ATARI8_MPT_BAD_FORMAT;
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
    if(entry->in_melody&&(uint16_t)(peek(s)+1u)!=entry->return_pc)return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *module=before->control.sequence.module;
    const Atari8MptSequenceFrame *control=&frame->samples.music;
    Atari8MptMd2Stack next=*s;
    /* Host PC frame, PHP/PHA/TXA/PHA/TYA/PHA, then wrapper JSR. */
    word(&next,entry->pc);push(&next,(uint8_t)(entry->flags|0x30u));
    push(&next,entry->a);push(&next,entry->x);push(&next,entry->y);word(&next,(uint16_t)(wrapper+8u));
    if(!control->stopped){
        if(control->row_decoded)for(int ch=3;ch>=0;--ch){
            const Atari8MptChannel *old=&before->control.sequence.channels[ch],*voice=&control->channels[ch];
            if(old->pattern>=64u||voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            if(((uint8_t)(old->skip-1u)&128u)&&module->patterns[old->pattern].data){
                residue(&next,0,relocated(play,0x597));
                if(ch<2&&(control->flags[ch]&ATARI8_MPT_EVENT_NOTE)&&voice->instrument_selected&&
                   module->instruments[voice->instrument].data)residue(&next,2,relocated(play,0x846));
            }
        }
        for(int ch=1;ch>=0;--ch){
            const Atari8MptChannel *voice=&control->channels[ch];
            const Atari8MptEnvelopeFrame *env=&frame->registers.envelopes[ch];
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
                residue(&next,0,relocated(play,0x6cc));
                if(env->action==3u)residue(&next,2,relocated(play,0x9a0));
            }else{
                residue(&next,0,relocated(play,0x708));
                if(frequency.mode>7u)return ATARI8_MPT_BAD_FORMAT;
                if(!frequency.delay)switch(frequency.mode){
                case 3:case 5:residue(&next,0,relocated(play,0x921));break;
                case 6:residue(&next,0,relocated(play,0x944));break;
                case 7:residue(&next,0,relocated(play,0x951));residue(&next,2,relocated(play,0x9a0));break;
                default:break;
                }
                if(env->audctl&(ch==0?4u:2u))residue(&next,0,relocated(play,0x5f0));
            }
        }
    }
    next.sp=s->sp;*s=next;return ATARI8_MPT_OK;
}
bool atari8_mpt_md2_stack_read(const Atari8MptMd2Stack *s,uint16_t address,uint8_t *out)
{
    if(!s||!out||(address&0xff00u)!=0x100u)return false;
    *out=s->bytes[address&255u];return true;
}
