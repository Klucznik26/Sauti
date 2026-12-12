#include "atari8_mpt_md2_memory.h"
#include <string.h>
Atari8MptResult atari8_mpt_md2_zero_page_open(Atari8MptMd2ZeroPage *s,
    const uint8_t initial[256],uint16_t bank_header)
{
    if(!s)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2ZeroPage next={0};if(initial)memcpy(next.bytes,initial,256);
    next.bytes[0xfe]=(uint8_t)bank_header;next.bytes[0xff]=(uint8_t)(bank_header>>8);
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_zero_page_play(Atari8MptMd2ZeroPage *s,
    const Atari8MptMd2Player *p,const Atari8MptMd2PlayerFrame *frame)
{
    if(!s||!p||!frame||!p->control.sequence.module||
       p->control.sequence.module!=p->instrument.module||
       p->control.sequence.module->variant!=ATARI8_MPT_MD2)
        return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *module=p->control.sequence.module;
    const Atari8MptSequenceFrame *control=&frame->samples.music;
    Atari8MptMd2ZeroPage next=*s;uint16_t address=0;
    if(control->stopped){
        if(control->stop_channel>=4u)return ATARI8_MPT_BAD_FORMAT;
        address=module->tracks[control->stop_channel].address;
    }else{
        for(int ch=1;ch>=0;--ch){
            const Atari8MptChannel *voice=&control->channels[ch];
            if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
            address=voice->instrument_selected?module->instruments[voice->instrument].address:0;
            if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE){
                next.bytes[0xee]=(uint8_t)address;next.bytes[0xef]=(uint8_t)(address>>8);
            }
            next.bytes[0xf0u+ch]=p->instrument.envelopes[ch].audctl;
            if(frame->registers.envelopes[ch].active)
                next.bytes[0xf4u+ch]=p->instrument.envelopes[ch].offset;
        }
    }
    next.bytes[0xec]=(uint8_t)address;next.bytes[0xed]=(uint8_t)(address>>8);
    *s=next;return ATARI8_MPT_OK;
}
bool atari8_mpt_md2_zero_page_read(const Atari8MptMd2ZeroPage *s,
    const Atari8MptMd2Exec *e,uint16_t address,uint8_t *out)
{
    if(!s||!e||!out||address>=256u)return false;
    switch(address){
    case 0xf8:*out=e->sampler.drum.pages;break;
    case 0xf9:*out=e->sampler.melody.fraction;break;
    case 0xfa:*out=(uint8_t)e->sampler.melody.address;break;
    case 0xfb:*out=(uint8_t)(e->sampler.melody.address>>8);break;
    case 0xfc:*out=(uint8_t)e->sampler.drum.address;break;
    case 0xfd:*out=(uint8_t)(e->sampler.drum.address>>8);break;
    default:*out=s->bytes[address];break;
    }
    return true;
}
