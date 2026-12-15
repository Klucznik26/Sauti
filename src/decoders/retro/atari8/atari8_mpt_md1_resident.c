#include "atari8_mpt_md1_resident.h"
Atari8MptResult atari8_mpt_md1_resident_open(Atari8MptMd1Resident *s,const uint8_t *cold,
    size_t size,uint16_t play,const Atari8MptMd1Player *fresh)
{
    if(!fresh||!fresh->sequence.module||fresh->sequence.module!=fresh->instrument.module||
       fresh->sequence.module!=fresh->sampler.module||fresh->sequence.module->variant!=ATARI8_MPT_MD1||
       !fresh->sampler.bank||(fresh->sampler.bank->variant!=ATARI8_MPT_D8&&fresh->sampler.bank->variant!=ATARI8_MPT_D15))
        return ATARI8_MPT_BAD_FORMAT;
    return atari8_mpt_resident_open(s,cold,size,play,&fresh->sequence,fresh->sampler.bank->variant==ATARI8_MPT_D15);
}
Atari8MptResult atari8_mpt_md1_resident_play(Atari8MptMd1Resident *s,
    const Atari8MptMd1Player *before,const Atari8MptMd1Player *after,const Atari8MptMd1PlayerFrame *frame)
{
    if(!s||!before||!after||!frame||!after->sequence.module||
       after->sequence.module!=after->sampler.module||after->sequence.module->variant!=ATARI8_MPT_MD1)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Resident next=*s;
    Atari8MptResult r=atari8_mpt_resident_play(&next,&before->sequence,&before->instrument,
        &after->sequence,&after->instrument,&frame->music.control,&frame->music.registers,frame->live_instruments);
    if(r!=ATARI8_MPT_OK)return r;
    next.bytes[0x919]=after->sampler.channel;*s=next;return ATARI8_MPT_OK;
}
bool atari8_mpt_md1_resident_read(const Atari8MptMd1Resident *s,
    const Atari8MptMd1Exec *e,uint16_t address,uint8_t *value)
{
    if(!s||!e||!value||(uint32_t)s->address+0x6cdu!=e->init_address||
       !atari8_mpt_resident_read(s,address,value))return false;
    switch((unsigned)(address-s->address)){
    case 0x918:*value=e->write_offset;break;
    case 0x91a:*value=e->active;break;
    case 0x91b:*value=e->mode;break;
    default:break;
    }
    return true;
}
