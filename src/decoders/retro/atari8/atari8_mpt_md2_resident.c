#include "atari8_mpt_md2_resident.h"
Atari8MptResult atari8_mpt_md2_resident_open(Atari8MptMd2Resident *s,
    const uint8_t *cold,size_t size,uint16_t play,const Atari8MptMd2Player *fresh)
{
    if(!fresh||!fresh->control.sequence.module||fresh->control.sequence.module!=fresh->instrument.module||
       fresh->control.sequence.module->variant!=ATARI8_MPT_MD2)return ATARI8_MPT_BAD_FORMAT;
    return atari8_mpt_resident_open(s,cold,size,play,&fresh->control.sequence,false);
}
Atari8MptResult atari8_mpt_md2_resident_play(Atari8MptMd2Resident *s,
    const Atari8MptMd2Player *before,const Atari8MptMd2Player *after,const Atari8MptMd2PlayerFrame *frame)
{
    if(!before||!after||!frame||!after->control.sequence.module||
       after->control.sequence.module->variant!=ATARI8_MPT_MD2)return ATARI8_MPT_BAD_FORMAT;
    uint8_t live=0;
    for(unsigned ch=0;ch<4;++ch)if(after->control.sequence.channels[ch].instrument_selected)live|=(uint8_t)(1u<<ch);
    return atari8_mpt_resident_play(s,&before->control.sequence,&before->instrument,
        &after->control.sequence,&after->instrument,&frame->samples.music,&frame->registers,live);
}
bool atari8_mpt_md2_resident_read(const Atari8MptMd2Resident *s,const Atari8MptMd2Exec *e,uint16_t address,uint8_t *value)
{
    if(!s||!e||!value||(uint32_t)s->address+0x82du!=e->pair_address||address<s->address||
       (size_t)(address-s->address)>=ATARI8_MPT_MD2_RESIDENT_SIZE)return false;
    unsigned offset=(unsigned)(address-s->address);
    switch(offset){
    case 0x838:*value=e->upper_write?0x8d:0xad;break;
    case 0x861:*value=e->lower_write?0x8d:0xad;break;
    case 0x879:*value=(uint8_t)e->sampler.melody.step;break;
    case 0x87f:*value=(uint8_t)(e->sampler.melody.step>>8);break;
    case 0x889:*value=e->sampler.melody.end_page;break;
    case 0x8a1:*value=(uint8_t)e->volume_address;break;
    case 0x8a2:*value=(uint8_t)(e->volume_address>>8);break;
    case 0x91b:*value=e->mode;break;
    default:*value=s->bytes[offset];break;
    }
    return true;
}
