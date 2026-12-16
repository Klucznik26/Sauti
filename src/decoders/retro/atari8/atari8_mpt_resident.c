#include "atari8_mpt_resident.h"
#include <string.h>
static void put(Atari8MptResident *s,unsigned address,uint8_t value){s->bytes[address-0x500u]=value;}
static void word(Atari8MptResident *s,unsigned address,uint16_t value)
{put(s,address,(uint8_t)value);put(s,address+1u,(uint8_t)(value>>8));}
static uint16_t relocated(const Atari8MptResident *s,unsigned address)
{return (uint16_t)(s->address+address-0x500u);}
static Atari8MptResult resident_open(Atari8MptResident *s,
    const uint8_t *cold,size_t size,uint16_t play,const Atari8MptSequence *fresh,bool d15,bool mode0)
{
    if(!s||!cold||!fresh||!fresh->module||play<0x203u||
       size!=ATARI8_MPT_RESIDENT_SIZE||(uint32_t)play-3u+size>0xd000u||
       (fresh->module->variant!=ATARI8_MPT_MD1&&fresh->module->variant!=ATARI8_MPT_MD2)||
       !fresh->module->data||fresh->calls||!fresh->playing)return ATARI8_MPT_BAD_FORMAT;
    bool md1=fresh->module->variant==ATARI8_MPT_MD1;
    uint16_t init=(uint16_t)(play+0x6cau);
    if(cold[0]!=0x4c||cold[1]!=(uint8_t)init||cold[2]!=(uint8_t)(init>>8)||cold[3]!=0xad)
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptResident next;memcpy(next.bytes,cold,size);next.address=(uint16_t)(play-3u);
    const Atari8Mpt *module=fresh->module;
    word(&next,0x794,module->load_address);word(&next,0x79b,module->load_address);
    word(&next,0x581,(uint16_t)(module->load_address+0x40u));word(&next,0x587,(uint16_t)(module->load_address+0x40u));
    word(&next,0x97c,(uint16_t)(module->load_address+0xc0u));word(&next,0xc1f,(uint16_t)(module->load_address+0x1c0u));
    for(unsigned ch=0;ch<4;++ch){put(&next,0xdb3u+ch,(uint8_t)module->tracks[ch].address);put(&next,0xdb7u+ch,(uint8_t)(module->tracks[ch].address>>8));}
    put(&next,0xdbb,module->pattern_rows);put(&next,0xdbc,(uint8_t)(module->tempo-1u));
    memset(next.bytes+0x8bd,0,99);
    put(&next,0x72e,1);put(&next,0xe15,1);put(&next,0xe16,(uint8_t)(fresh->next_position*2u));put(&next,0xe17,module->pattern_rows);
    put(&next,0xe19,mode0?0:md1?0:2);put(&next,0xe1b,mode0?0:md1?1:2);
    put(&next,0x732,mode0?fresh->next_position:(uint8_t)(md1&&d15));put(&next,0x736,0);
    word(&next,0xbe3,relocated(&next,mode0?0xc40:md1?0xcee:0xd08));
    if(md1&&!mode0){
        const uint8_t nops[]={0xea,0xea,0xea},wsync[]={0x8d,0x0a,0xd4};
        memcpy(next.bytes+0x799,d15?nops:wsync,3);memcpy(next.bytes+0x7a6,d15?nops:wsync,3);
    }
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_resident_open(Atari8MptResident *s,
    const uint8_t *cold,size_t size,uint16_t play,const Atari8MptSequence *fresh,bool d15)
{return resident_open(s,cold,size,play,fresh,d15,false);}
Atari8MptResult atari8_mpt_resident_open_mode0(Atari8MptResident *s,
    const uint8_t *cold,size_t size,uint16_t play,const Atari8MptSequence *fresh)
{return resident_open(s,cold,size,play,fresh,false,true);}
Atari8MptResult atari8_mpt_resident_mode0_sampler_init_regs(Atari8MptResident *s,
    unsigned command,uint8_t x,uint8_t y)
{
    if(!s||!s->address||(uint32_t)s->address+ATARI8_MPT_RESIDENT_SIZE>0xd000u||
       s->bytes[0x91b]!=0)return ATARI8_MPT_BAD_FORMAT;
    if(command!=5&&command!=6)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptResident next=*s;
    put(&next,0x732,x);put(&next,0x736,y);
    word(&next,0xbe3,relocated(&next,command==5?0xcee:0xd08));
    if(command==5){
        const uint8_t nops[]={0xea,0xea,0xea},wsync[]={0x8d,0x0a,0xd4};
        memcpy(next.bytes+0x799,(x&1u)?nops:wsync,3);
        memcpy(next.bytes+0x7a6,(x&1u)?nops:wsync,3);
        put(&next,0xe1a,0);put(&next,0xe1b,1);
    }else{
        put(&next,0xe19,2);put(&next,0xe1b,2);
        put(&next,0xd38,0xad);put(&next,0xd61,0xad);
        put(&next,0xd79,0);put(&next,0xd7f,0);
    }
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_resident_mode0_sampler_init(Atari8MptResident *s,
    unsigned command,uint8_t x)
{return atari8_mpt_resident_mode0_sampler_init_regs(s,command,x,0);}
static Atari8MptResult resident_play(Atari8MptResident *s,
    const Atari8MptSequence *before,const Atari8MptInstrument *before_instrument,
    const Atari8MptSequence *after,const Atari8MptInstrument *after_instrument,
    const Atari8MptSequenceFrame *control,const Atari8MptInstrumentFrame *registers,uint8_t live,bool mode0)
{
    if(!s||!before||!after||!before_instrument||!after_instrument||!control||!registers||!before->module||
       before->module!=after->module||before->module!=before_instrument->module||after->module!=after_instrument->module||
       (after->module->variant!=ATARI8_MPT_MD1&&after->module->variant!=ATARI8_MPT_MD2)||
       !after->module->data||!s->address||live>15u||
       (uint32_t)s->address+ATARI8_MPT_RESIDENT_SIZE>0xd000u)return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *module=after->module;
    unsigned channels=mode0||module->variant==ATARI8_MPT_MD1?4u:2u;
    Atari8MptResident next=*s;
    if(control->stopped){memset(next.bytes+0x8bd,0,99);put(&next,0x72e,0);}
    else{
        uint8_t extra=0;
        for(int ch=3;ch>=0;--ch){
            const Atari8MptChannel *voice=&control->channels[ch],*old=&before->channels[ch];
            if(voice->instrument>=32u||voice->pattern>=64u||old->pattern>=64u)return ATARI8_MPT_BAD_FORMAT;
            const Atari8MptFrequency *frequency=&after_instrument->channels[ch];const Atari8MptEnvelope *env=&after_instrument->envelopes[ch];
            uint16_t address=(live&(1u<<ch))?module->instruments[voice->instrument].address:0;
            put(&next,0xdbdu+ch,(uint8_t)(frequency->mode*4u));put(&next,0xdc1u+ch,env->volume);
            put(&next,0xdc5u+ch,voice->attenuation);put(&next,0xdc9u+ch,frequency->frequency);
            put(&next,0xdcdu+ch,frequency->bank);put(&next,0xdd1u+ch,voice->pitch);put(&next,0xdd5u+ch,voice->transpose);
            put(&next,0xdd9u+ch,(uint8_t)address);put(&next,0xdddu+ch,(uint8_t)(address>>8));put(&next,0xde1u+ch,frequency->pitch);
            put(&next,0xde5u+ch,voice->instrument);put(&next,0xde9u+ch,voice->pattern);put(&next,0xdedu+ch,voice->offset);
            put(&next,0xdf1u+ch,voice->spacing);put(&next,0xdf5u+ch,voice->skip);put(&next,0xdf9u+ch,frequency->amount);
            put(&next,0xdfdu+ch,frequency->phase);put(&next,0xe01u+ch,frequency->offset);put(&next,0xe05u+ch,frequency->delay);
            put(&next,0xe09u+ch,env->fade_period);put(&next,0xe0du+ch,env->fade_counter);put(&next,0xe11u+ch,frequency->transpose_phase);
            if(control->row_decoded&&((uint8_t)(old->skip-1u)&128u)&&module->patterns[old->pattern].data){
                put(&next,0xe1f,(uint8_t)(voice->offset-1u));
                /* The shared decoder updates this operand on channel 2
                 * even in MD1, where the paired melody is not running. */
                if(ch==2){
                    if(voice->attenuation>15u)return ATARI8_MPT_BAD_FORMAT;
                    word(&next,0xda1,(uint16_t)(relocated(&next,0xa45)+((voice->attenuation^15u)<<4)));
                }
            }
            if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE)put(&next,0xe1e,voice->note);
        }
        for(int ch=(int)channels-1;ch>=0;--ch){
            const Atari8MptEnvelopeFrame *env=&registers->envelopes[ch];const Atari8MptChannel *voice=&control->channels[ch];
            if(!env->active)continue;
            Atari8MptSpan span=module->instruments[voice->instrument];
            if(!span.data||span.data<module->data||(size_t)(span.data-module->data)>module->size)return ATARI8_MPT_BAD_FORMAT;
            size_t available=module->size-(size_t)(span.data-module->data);
            unsigned offset=(control->flags[ch]&ATARI8_MPT_EVENT_NOTE)?0u:before_instrument->envelopes[ch].offset;
            if(env->advanced){if(offset+1u>=available)return ATARI8_MPT_BAD_FORMAT;put(&next,0xe1e,span.data[offset+1u]);}
            if(env->action){
                static const uint16_t targets[]={0x994,0x991,0x998,0x9a5,0x9ad,0x9b4,0x9c0};
                if(env->action>7u)return ATARI8_MPT_BAD_FORMAT;
                word(&next,0x6cb,relocated(&next,targets[env->action-1u]));
                if(env->action==4u)extra|=ch==0?0x40u:(ch==2?0x20u:0);
                else if(env->action==5u)extra|=0x80u;else if(env->action==6u)extra|=1u;
            }else{
                unsigned delay=before_instrument->channels[ch].delay;
                if(control->flags[ch]&ATARI8_MPT_EVENT_NOTE){if(available<34u)return ATARI8_MPT_BAD_FORMAT;delay=(span.data[33]<<2)&63u;}
                if(!delay)put(&next,0x71e,(uint8_t)(after_instrument->channels[ch].mode*4u));
            }
        }
        put(&next,0xdbc,after->tempo);put(&next,0xe15,after->timer);
        put(&next,0xe16,(uint8_t)(after->next_position*2u));put(&next,0xe17,after->row);
        put(&next,0xe1c,extra);put(&next,0xe1d,after_instrument->call_phase);
    }
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_resident_play(Atari8MptResident *s,
    const Atari8MptSequence *before,const Atari8MptInstrument *before_instrument,
    const Atari8MptSequence *after,const Atari8MptInstrument *after_instrument,
    const Atari8MptSequenceFrame *control,const Atari8MptInstrumentFrame *registers,uint8_t live)
{return resident_play(s,before,before_instrument,after,after_instrument,control,registers,live,false);}
Atari8MptResult atari8_mpt_resident_mode0_play(Atari8MptResident *s,
    const Atari8MptEngine *before,const Atari8MptEngine *after,
    const Atari8MptEngineFrame *frame,const Atari8MptControlClock *clock)
{
    if(!s||!before||!after||!frame||!clock||s->bytes[0x91b]!=0||
       !after->sequence.module||clock->volume_level>15u||
       (clock->sample_owner!=0&&clock->sample_owner!=255))return ATARI8_MPT_BAD_FORMAT;
    uint8_t live=0;
    for(unsigned ch=0;ch<4;++ch){
        const Atari8MptChannel *voice=&after->sequence.channels[ch];
        if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
        if(voice->instrument_selected&&after->sequence.module->instruments[voice->instrument].data)live|=(uint8_t)(1u<<ch);
    }
    Atari8MptResident next=*s;
    Atari8MptResult r=resident_play(&next,&before->sequence,&before->instrument,
        &after->sequence,&after->instrument,&frame->control,&frame->registers,live,true);
    if(r!=ATARI8_MPT_OK)return r;
    put(&next,0xe19,clock->sample_owner);
    *s=next;return ATARI8_MPT_OK;
}
bool atari8_mpt_resident_read(const Atari8MptResident *s,uint16_t address,uint8_t *value)
{
    if(!s||!value||!s->address||(uint32_t)s->address+ATARI8_MPT_RESIDENT_SIZE>0xd000u||
       address<s->address||(size_t)(address-s->address)>=ATARI8_MPT_RESIDENT_SIZE)return false;
    *value=s->bytes[address-s->address];return true;
}
bool atari8_mpt_wrapper_read(uint16_t play,uint16_t wrapper,uint16_t address,uint8_t *value)
{
    if(!value||wrapper>65521u||address<wrapper||(unsigned)(address-wrapper)>=15u)return false;
    const uint8_t code[]={0x08,0x48,0x8a,0x48,0x98,0x48,0x20,(uint8_t)play,(uint8_t)(play>>8),0x68,0xa8,0x68,0xaa,0x68,0x40};
    *value=code[address-wrapper];return true;
}
