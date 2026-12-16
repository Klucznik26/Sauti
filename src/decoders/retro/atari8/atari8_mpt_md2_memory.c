#include "atari8_mpt_md2_memory.h"
#include <string.h>
Atari8MptResult atari8_mpt_md2_zero_page_open(Atari8MptMd2ZeroPage *s,
    const uint8_t initial[256],uint16_t bank_header)
{
    return atari8_mpt_zero_page_open_mode0(s,initial,bank_header);
}

Atari8MptResult atari8_mpt_md2_zero_page_play(Atari8MptMd2ZeroPage *s,
    const Atari8MptMd2Player *p,const Atari8MptMd2PlayerFrame *frame)
{
    if(!s||!p||!frame||!p->control.sequence.module||
       p->control.sequence.module!=p->instrument.module||
       p->control.sequence.module->variant!=ATARI8_MPT_MD2)
        return ATARI8_MPT_BAD_FORMAT;
    uint8_t live=0;
    for(unsigned ch=0;ch<4;++ch)if(frame->samples.music.channels[ch].instrument_selected)live|=(uint8_t)(1u<<ch);
    return atari8_mpt_zero_page_play_state(s,p->control.sequence.module,&p->instrument,
        &frame->samples.music,&frame->registers,live,2);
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
