#ifndef ATARI8_MPT_STACK_PLAY_H
#define ATARI8_MPT_STACK_PLAY_H
#include "atari8_mpt_stack.h"
#include "atari8_mpt_engine.h"
#include "atari8_mpt_kernels.h"
typedef struct {uint16_t pc;uint8_t a,x,y,flags;} Atari8MptStackContext;
static inline uint16_t atari8_mpt_stack_code_address(uint16_t play,unsigned address)
{return (uint16_t)(play+address-0x503u);}
/* Completed preserving PC/PHP/PHA/TXA/PHA/TYA/PHA/JSR + PLAY + restore/RTI.
 * mode 0/1/2 is actual TYPSMP, not module extension. Explicit entry context
 * and wrapper address; no register guessing, CPU execution or timing.
 * live describes physical normal-instrument pointers after note setup.
 * Inputs/result must be distinct; errors preserve SP and all stack bytes. */
static inline Atari8MptResult atari8_mpt_stack_project_play(Atari8MptStack *s,
    const Atari8MptStackContext *entry,const Atari8MptSequence *before,
    const Atari8MptInstrument *before_instrument,const Atari8MptSequenceFrame *control,
    const Atari8MptInstrumentFrame *registers,uint8_t live,uint16_t play,
    uint16_t wrapper,unsigned mode)
{
    if(!s||!entry||!before||!before_instrument||!control||!registers||!before->module||
       !before->module->data||before->module!=before_instrument->module||
       wrapper>(mode==2?65527u:65521u)||(entry->flags&0x38u)!=0x20u||live>15u||mode>2u)
        return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *module=before->module;
    Atari8MptStack next=*s;
    atari8_mpt_stack_word(&next,entry->pc);atari8_mpt_stack_push(&next,(uint8_t)(entry->flags|0x30u));
    atari8_mpt_stack_push(&next,entry->a);atari8_mpt_stack_push(&next,entry->x);atari8_mpt_stack_push(&next,entry->y);
    atari8_mpt_stack_word(&next,(uint16_t)(wrapper+8u));
    if(!control->stopped){
        if(control->row_decoded)for(int ch=3;ch>=0;--ch){
            const Atari8MptChannel *old=&before->channels[ch],*voice=&control->channels[ch];
            if(old->pattern>=64u||voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            if(((uint8_t)(old->skip-1u)&128u)&&module->patterns[old->pattern].data){
                atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x597));
                if((control->flags[ch]&ATARI8_MPT_EVENT_NOTE)&&(mode==0||(mode==1?voice->instrument!=31u:ch<2))&&
                   (live&(1u<<ch)))
                    atari8_mpt_stack_residue(&next,2,atari8_mpt_stack_code_address(play,0x846));
            }
        }
        for(int ch=mode==2?1:3;ch>=0;--ch){
            const Atari8MptChannel *voice=&control->channels[ch];
            const Atari8MptEnvelopeFrame *env=&registers->envelopes[ch];
            if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            if(!env->active)continue;
            Atari8MptFrequency frequency=before_instrument->channels[ch];
            if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE){
                Atari8MptSpan span=module->instruments[voice->instrument];
                if(!span.data||span.data<module->data||(size_t)(span.data-module->data)>module->size||
                   module->size-(size_t)(span.data-module->data)<34u||!module->frequency_tables)return ATARI8_MPT_BAD_FORMAT;
                sauti_mpt_note(&frequency,module->frequency_tables,voice->pitch,
                    (uint16_t)(span.data[32]|((unsigned)span.data[33]<<8)));
            }
            if(env->action){
                if(env->action>7u)return ATARI8_MPT_BAD_FORMAT;
                atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x6cc));
                if(env->action==3u)atari8_mpt_stack_residue(&next,2,atari8_mpt_stack_code_address(play,0x9a0));
            }else{
                atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x708));
                if(frequency.mode>7u)return ATARI8_MPT_BAD_FORMAT;
                if(!frequency.delay)switch(frequency.mode){
                case 3:case 5:atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x921));break;
                case 6:atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x944));break;
                case 7:atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x951));
                    atari8_mpt_stack_residue(&next,2,atari8_mpt_stack_code_address(play,0x9a0));break;
                default:break;
                }
                if(ch<2&&(env->audctl&(ch==0?4u:2u)))atari8_mpt_stack_residue(&next,0,atari8_mpt_stack_code_address(play,0x5f0));
            }
        }
    }
    next.sp=s->sp;*s=next;return ATARI8_MPT_OK;
}
static inline Atari8MptResult atari8_mpt_stack_mode0_play(Atari8MptStack *s,
    const Atari8MptStackContext *entry,const Atari8MptEngine *before,
    const Atari8MptEngineFrame *frame,uint16_t play,uint16_t wrapper)
{
    if(!before||!frame||!before->sequence.module)return ATARI8_MPT_BAD_FORMAT;
    uint8_t live=0;
    if(!frame->control.stopped)for(unsigned ch=0;ch<4;++ch){
        const Atari8MptChannel *voice=&frame->control.channels[ch];
        if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
        if(voice->instrument_selected&&before->sequence.module->instruments[voice->instrument].data)
            live|=(uint8_t)(1u<<ch);
    }
    return atari8_mpt_stack_project_play(s,entry,&before->sequence,&before->instrument,
        &frame->control,&frame->registers,live,play,wrapper,0);
}
#endif
