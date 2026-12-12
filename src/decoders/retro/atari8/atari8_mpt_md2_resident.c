#include "atari8_mpt_md2_resident.h"
#include <string.h>
static void put(Atari8MptMd2Resident *s,unsigned address,uint8_t value){s->bytes[address-0x500u]=value;}
static void word(Atari8MptMd2Resident *s,unsigned address,uint16_t value)
{put(s,address,(uint8_t)value);put(s,address+1u,(uint8_t)(value>>8));}
static uint16_t relocated(const Atari8MptMd2Resident *s,unsigned address)
{return (uint16_t)(s->address+address-0x500u);}
Atari8MptResult atari8_mpt_md2_resident_open(Atari8MptMd2Resident *s,
    const uint8_t *cold,size_t size,uint16_t play,const Atari8MptMd2Player *fresh)
{
    if(!s||!cold||!fresh||!fresh->control.sequence.module||play<0x203u||
       size!=ATARI8_MPT_MD2_RESIDENT_SIZE||(uint32_t)play-3u+size>0xd000u||
       fresh->control.sequence.module!=fresh->instrument.module||
       fresh->control.sequence.module->variant!=ATARI8_MPT_MD2||
       !fresh->control.sequence.module->data||fresh->control.sequence.calls||
       !fresh->control.sequence.playing)return ATARI8_MPT_BAD_FORMAT;
    uint16_t init=(uint16_t)(play+0x6cau);
    if(cold[0]!=0x4c||cold[1]!=(uint8_t)init||cold[2]!=(uint8_t)(init>>8)||cold[3]!=0xad)
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd2Resident next;memcpy(next.bytes,cold,size);next.address=(uint16_t)(play-3u);
    const Atari8Mpt *module=fresh->control.sequence.module;
    word(&next,0x794,module->load_address);word(&next,0x79b,module->load_address);
    word(&next,0x581,(uint16_t)(module->load_address+0x40u));word(&next,0x587,(uint16_t)(module->load_address+0x40u));
    word(&next,0x97c,(uint16_t)(module->load_address+0xc0u));word(&next,0xc1f,(uint16_t)(module->load_address+0x1c0u));
    for(unsigned ch=0;ch<4;++ch){put(&next,0xdb3u+ch,(uint8_t)module->tracks[ch].address);put(&next,0xdb7u+ch,(uint8_t)(module->tracks[ch].address>>8));}
    put(&next,0xdbb,module->pattern_rows);put(&next,0xdbc,(uint8_t)(module->tempo-1u));
    memset(next.bytes+0x8bd,0,99);
    put(&next,0x72e,1);put(&next,0xe15,1);put(&next,0xe16,(uint8_t)(fresh->control.sequence.next_position*2u));put(&next,0xe17,module->pattern_rows);
    put(&next,0xe19,2);put(&next,0xe1b,2);put(&next,0x732,0);put(&next,0x736,0);
    word(&next,0xbe3,relocated(&next,0xd08));
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_resident_play(Atari8MptMd2Resident *s,
    const Atari8MptMd2Player *before,const Atari8MptMd2Player *after,const Atari8MptMd2PlayerFrame *frame)
{
    if(!s||!before||!after||!frame||!before->control.sequence.module||
       before->control.sequence.module!=after->control.sequence.module||
       after->control.sequence.module!=after->instrument.module||
       after->control.sequence.module->variant!=ATARI8_MPT_MD2||
       !after->control.sequence.module->data||!s->address||
       (uint32_t)s->address+ATARI8_MPT_MD2_RESIDENT_SIZE>0xd000u)return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *module=after->control.sequence.module;
    const Atari8MptSequenceFrame *control=&frame->samples.music;
    Atari8MptMd2Resident next=*s;
    if(control->stopped){memset(next.bytes+0x8bd,0,99);put(&next,0x72e,0);}
    else{
        uint8_t extra=0;
        for(int ch=3;ch>=0;--ch){
            const Atari8MptChannel *voice=&control->channels[ch],*old=&before->control.sequence.channels[ch];
            if(voice->instrument>=32u||voice->pattern>=64u||old->pattern>=64u)return ATARI8_MPT_BAD_FORMAT;
            const Atari8MptFrequency *frequency=&after->instrument.channels[ch];const Atari8MptEnvelope *env=&after->instrument.envelopes[ch];
            uint16_t address=voice->instrument_selected?module->instruments[voice->instrument].address:0;
            put(&next,0xdbdu+ch,(uint8_t)(frequency->mode*4u));put(&next,0xdc1u+ch,env->volume);
            put(&next,0xdc5u+ch,voice->attenuation);put(&next,0xdc9u+ch,frequency->frequency);
            put(&next,0xdcdu+ch,frequency->bank);put(&next,0xdd1u+ch,voice->pitch);put(&next,0xdd5u+ch,voice->transpose);
            put(&next,0xdd9u+ch,(uint8_t)address);put(&next,0xdddu+ch,(uint8_t)(address>>8));put(&next,0xde1u+ch,frequency->pitch);
            put(&next,0xde5u+ch,voice->instrument);put(&next,0xde9u+ch,voice->pattern);put(&next,0xdedu+ch,voice->offset);
            put(&next,0xdf1u+ch,voice->spacing);put(&next,0xdf5u+ch,voice->skip);put(&next,0xdf9u+ch,frequency->amount);
            put(&next,0xdfdu+ch,frequency->phase);put(&next,0xe01u+ch,frequency->offset);put(&next,0xe05u+ch,frequency->delay);
            put(&next,0xe09u+ch,env->fade_period);put(&next,0xe0du+ch,env->fade_counter);put(&next,0xe11u+ch,frequency->transpose_phase);
            if(control->row_decoded&&((uint8_t)(old->skip-1u)&128u)&&module->patterns[old->pattern].data)
                put(&next,0xe1f,(uint8_t)(voice->offset-1u));
            if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE)put(&next,0xe1e,voice->note);
        }
        for(int ch=1;ch>=0;--ch){
            const Atari8MptEnvelopeFrame *env=&frame->registers.envelopes[ch];const Atari8MptChannel *voice=&control->channels[ch];
            if(!env->active)continue;
            Atari8MptSpan span=module->instruments[voice->instrument];
            if(!span.data||span.data<module->data||(size_t)(span.data-module->data)>module->size)return ATARI8_MPT_BAD_FORMAT;
            size_t available=module->size-(size_t)(span.data-module->data);
            unsigned offset=(control->flags[ch]&ATARI8_MPT_EVENT_NOTE)?0u:before->instrument.envelopes[ch].offset;
            if(env->advanced){if(offset+1u>=available)return ATARI8_MPT_BAD_FORMAT;put(&next,0xe1e,span.data[offset+1u]);}
            if(env->action){
                static const uint16_t targets[]={0x994,0x991,0x998,0x9a5,0x9ad,0x9b4,0x9c0};
                if(env->action>7u)return ATARI8_MPT_BAD_FORMAT;
                word(&next,0x6cb,relocated(&next,targets[env->action-1u]));
                if(env->action==4u)extra|=ch==0?0x40u:0;
                else if(env->action==5u)extra|=0x80u;else if(env->action==6u)extra|=1u;
            }else{
                unsigned delay=before->instrument.channels[ch].delay;
                if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE){if(available<34u)return ATARI8_MPT_BAD_FORMAT;delay=(span.data[33]<<2)&63u;}
                if(!delay)put(&next,0x71e,(uint8_t)(after->instrument.channels[ch].mode*4u));
            }
        }
        put(&next,0xdbc,after->control.sequence.tempo);put(&next,0xe15,after->control.sequence.timer);
        put(&next,0xe16,(uint8_t)(after->control.sequence.next_position*2u));put(&next,0xe17,after->control.sequence.row);
        put(&next,0xe1c,extra);put(&next,0xe1d,after->instrument.call_phase);
    }
    *s=next;return ATARI8_MPT_OK;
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
