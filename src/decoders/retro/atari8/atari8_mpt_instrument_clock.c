#include "atari8_mpt_instrument_clock.h"
#include "atari8_mpt_kernels.h"
/* Addresses below name original MPT 2.4 instructions/data at PLAY=$0503.
 * Only address arithmetic is used; no guest code is stored or executed. */
static uint16_t relocated(uint16_t play,unsigned address)
{ return (uint16_t)(play+address-0x503u); }
static unsigned indexed(uint16_t address,unsigned index)
{ return (address&255u)+index>255u; }
static unsigned g(uint16_t play,unsigned address,unsigned ch)
{ return 4u+indexed(relocated(play,address),ch); }
static unsigned b(uint16_t play,unsigned after,unsigned target,bool taken)
{ return taken?3u+((relocated(play,after)>>8)!=(relocated(play,target)>>8)):2u; }
static unsigned ind(uint16_t address,unsigned y)
{ return 5u+indexed(address,y); }
static unsigned lookup(const Atari8Mpt *m,uint16_t play,unsigned ch,
    const Atari8MptFrequency *s,uint8_t pitch,bool mask)
{
    unsigned index=(mask?(pitch&63u):pitch)|s->bank;
    return 6u+(mask?2u:0u)+g(play,0xdcd,ch)+2u+4u+
        indexed((uint16_t)(m->load_address+192u),index)+6u;
}
static unsigned modulation(const Atari8Mpt *m,uint16_t play,unsigned ch,
    const Atari8MptFrequency *s,uint8_t pitch,uint8_t call)
{
    unsigned n=0,mode=s->mode;
    const unsigned tail=5u+2u+g(play,0xdfd,ch)+g(play,0xdf9,ch)+5u+3u; /* T3 */
    const unsigned t1=2u+5u+g(play,0xdc9,ch)+5u+3u;
    if(mode==0){
        n=4u+2u+4u+b(play,0x8cb,0x8dd,!(call&2u));
        if(!(call&2u))return n+2u+5u+3u;
        n+=b(play,0x8cd,0x8e5,(call&4u)!=0);
        if(!(call&4u))return n+g(play,0xdf9,ch)+t1;
        mode=1;
    }
    switch(mode){
    case 1:return n+g(play,0xdc9,ch)+2u+g(play,0xdf9,ch)+5u+2u+2u+g(play,0xdf9,ch)+5u+3u;
    case 2:return g(play,0xdfd,ch)+2u+5u+g(play,0xdc9,ch)+tail;
    case 3:case 5:{
        uint8_t p=(uint8_t)(mode==3?pitch-s->phase:pitch+s->phase);
        return g(play,0xde1,ch)+2u+g(play,0xdfd,ch)+(mode==5?3u:0u)+5u+
            lookup(m,play,ch,s,p,true)+3u+tail;
    }
    case 4:return 2u+2u+g(play,0xdfd,ch)+5u+g(play,0xdc9,ch)+2u+g(play,0xdfd,ch)+3u+tail;
    default:{ /* T5 triangle shared by modes 6/7. */
        uint8_t phase=(uint8_t)(s->phase+((s->amount&128u)?-1:1));
        n=6u+g(play,0xdfd,ch)+g(play,0xdf9,ch)+b(play,0x95d,0x95f,(s->amount&128u)!=0);
        if(!(s->amount&128u))n+=4u;
        n+=2u+2u+5u+g(play,0xdf9,ch)+b(play,0x969,0x971,phase!=s->amount);
        if(phase==s->amount)n+=g(play,0xdf9,ch)+2u+5u;
        n+=g(play,0xdfd,ch)+6u;
        if(mode==6)return n+3u+t1;
        return n+2u+g(play,0xde1,ch)+6u+5u+
            lookup(m,play,ch,s,(uint8_t)(pitch+phase),true)+5u+6u+3u;
    }}
}
static Atari8MptResult instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint16_t play,Atari8MptInstrumentTime *out,bool md1,bool mode0)
{
    if(!before||!before->module||!before->module->data||!before->module->frequency_tables||!control||!out)
        return ATARI8_MPT_BAD_FORMAT;
    const Atari8Mpt *m=before->module;
    bool md2=!mode0&&m->variant==ATARI8_MPT_MD2;
    if(control->stopped||(mode0?
        (m->variant!=ATARI8_MPT_MPT&&m->variant!=ATARI8_MPT_MPD&&
         m->variant!=ATARI8_MPT_MD1&&m->variant!=ATARI8_MPT_MD2):md1?m->variant!=ATARI8_MPT_MD1:
        (m->variant!=ATARI8_MPT_MPT&&m->variant!=ATARI8_MPT_MPD&&!md2)))return ATARI8_MPT_UNSUPPORTED;
    Atari8MptInstrumentTime result={0};
    unsigned n=2u+4u+2u+b(play,0x5ce,0x5d0,md2)+(md2?0u:2u);
    for(int channel=md2?1:3;channel>=0;--channel){
        unsigned ch=(unsigned)channel;const Atari8MptChannel *voice=&control->channels[ch];
        Atari8MptEnvelope env=before->envelopes[ch];Atari8MptEnvelopeFrame frame;
        if(env.module!=m)return ATARI8_MPT_BAD_FORMAT;
        Atari8MptResult r=atari8_mpt_envelope_tick(&env,voice,control->flags[ch],false,&frame);
        if(r!=ATARI8_MPT_OK)return r;
        n+=4u+2u+b(play,0x5d7,0x5dc,!md2);
        /* MD2 owner remains channel 2 after INIC8; channels 1/0 take
         * CPX KANSMP / untaken BEQ before the shared DZWIEK jump. */
        if(md2)n+=4u+b(play,0x5dc,0x5df,false);
        n+=3u; /* R7: JMP DZWIEK */
        n+=g(play,0xdd9,ch)+3u+g(play,0xddd,ch)+3u+3u+b(play,0x684,0x68c,frame.active);
        if(!frame.active){n+=5u+4u+3u;goto channel_end;}
        Atari8MptSpan span=m->instruments[voice->instrument];const uint8_t *p=span.data;
        size_t available=atari8_mpt_instrument_available(m,voice->instrument);
        if(available<=35u)return ATARI8_MPT_BAD_FORMAT;
        bool note=(control->flags[ch]&ATARI8_MPT_EVENT_NOTE)!=0;
        Atari8MptFrequency s=before->channels[ch];
        if(note)sauti_mpt_note(&s,m->frequency_tables,voice->pitch,(uint16_t)(p[32]|((unsigned)p[33]<<8)));
        if(s.mode>7u||s.transpose_phase>3u||(s.bank&63u))return ATARI8_MPT_BAD_FORMAT;
        unsigned offset=note?0u:before->envelopes[ch].offset;
        n+=4u+2u+b(play,0x692,0x6d4,offset==32u);
        if(offset<32u){
            uint8_t volume=(uint8_t)(p[offset]-voice->attenuation);
            n+=ind(span.address,offset)+2u+g(play,0xdc5,ch)+4u+b(play,0x69d,0x69f,!(volume&16u));
            if(volume&16u)n+=2u;
            n+=5u+2u+ind(span.address,offset+1u)+4u+2u+4u+2u+b(play,0x6af,0x6eb,!frame.action);
            if(frame.action){
                unsigned action=frame.action;
                n+=2u+g(play,0x97e,action)+4u+g(play,0x985,action)+4u+4u+10u+2u+2u+
                    ind(span.address,40u+(p[offset+1u]>>5))+2u+6u;
                switch(action){
                case 1:n+=5u+6u;break;
                case 2:n+=g(play,0xdc9,ch)+5u+6u;break;
                case 3:n+=g(play,0xdd1,ch)+5u+lookup(m,play,ch,&s,(uint8_t)(voice->pitch+frame.parameter),true)+5u+6u;break;
                case 4:n+=5u+g(play,0x98d,ch)+b(play,0x9ad,0x9b9,true)+4u+4u+6u;break;
                case 5:n+=5u+2u+b(play,0x9b4,0x9b9,true)+4u+4u+6u;break;
                case 6:n+=5u+2u+4u+4u+6u;break;
                case 7:n+=4u;result.random_cycle[ch]=n;n+=5u+6u;break;
                }
                n+=2u+4u+3u;goto channel_end; /* D2 -> R9, no filter */
            }
        }else{
            unsigned period=note?p[34]:before->envelopes[ch].fade_period;
            n+=g(play,0xe09,ch)+b(play,0x6d9,0x6eb,!period);
            if(period){
                bool zero=before->envelopes[ch].fade_counter==1u;
                n+=7u+b(play,0x6de,0x6eb,!zero);
                if(zero){
                    bool quiet=!(before->envelopes[ch].volume&15u);
                    n+=5u+g(play,0xdc1,ch)+2u+b(play,0x6e8,0x6eb,quiet);
                    if(!quiet)n+=7u;
                }
            }
        }
        unsigned index=36u+s.transpose_phase;
        if(index>=available)return ATARI8_MPT_BAD_FORMAT;
        uint8_t pitch=(uint8_t)(voice->pitch+p[index]);
        n+=2u+ind(span.address,35u)+4u+g(play,0xe11,ch)+2u+2u+2u+2u+5u+2u+
            ind(span.address,index)+g(play,0xdd1,ch)+5u+lookup(m,play,ch,&s,pitch,false)+5u+g(play,0xe05,ch)+
            b(play,0x711,0x717,!s.delay);
        if(s.delay)n+=7u+3u;
        else n+=g(play,0xdbd,ch)+4u+b(play,0x71f,0x71f+s.mode*4u,true)+3u+
            modulation(m,play,ch,&s,pitch,(uint8_t)(before->call_phase+1u));
        sauti_mpt_transpose(&s,m->frequency_tables,voice->pitch,p[index],(uint8_t)(before->call_phase+1u));
        bool filter=(frame.audctl&(ch==0?4u:(ch==1?2u:0u)))!=0;
        n+=4u+g(play,0x672,ch)+b(play,0x5e6,0x5f8,!filter);
        if(filter){
            if(available<=40u)return ATARI8_MPT_BAD_FORMAT;
            n+=2u+ind(span.address,40u)+2u+g(play,0xde1,ch)+
                lookup(m,play,ch,&s,(uint8_t)(s.pitch+p[40]),true)+2u+g(play,0xe01,ch)+5u;
        }
channel_end:
        n+=2u+b(play,0x5fb,0x5d0,ch!=0);
    }
    result.first_write_cycle=n+2u+4u;*out=result;return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint16_t play,Atari8MptInstrumentTime *out)
{return instrument_clock(before,control,play,out,false,false);}

Atari8MptResult atari8_mpt_md1_instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint8_t live,uint16_t play,Atari8MptInstrumentTime *out)
{
    if(!control||live>15u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequenceFrame physical=*control;
    for(unsigned ch=0;ch<4;++ch)physical.channels[ch].instrument_selected=(live&(1u<<ch))!=0;
    return instrument_clock(before,&physical,play,out,true,false);
}

Atari8MptResult atari8_mpt_mode0_instrument_clock(const Atari8MptInstrument *before,
    const Atari8MptSequenceFrame *control,uint16_t play,Atari8MptInstrumentTime *out)
{return instrument_clock(before,control,play,out,false,true);}
