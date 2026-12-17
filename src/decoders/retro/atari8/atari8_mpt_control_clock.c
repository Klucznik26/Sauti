#include "atari8_mpt_control_clock.h"
static unsigned indexed(uint16_t address,unsigned index)
{ return (address&255u)+index>255u; }
static unsigned branch(uint16_t play,unsigned after,unsigned target,bool taken)
{ return taken ? 3u+(((uint16_t)(play+after)>>8)!=((uint16_t)(play+target)>>8)) : 2u; }
static unsigned global(uint16_t play,unsigned offset,unsigned ch)
{ return 4u+indexed((uint16_t)(play+offset),ch); }
static unsigned indirect(uint16_t address,unsigned index)
{ return 5u+indexed(address,index); }
static unsigned sample_note_time(const Atari8MptMd2ControlProfile *profile,
    const Atari8MptChannel *voice,uint16_t play,unsigned ch,uint8_t note)
{
    unsigned slot=voice->instrument&15u;
    bool present=slot<profile->bank->count;
    unsigned n=2u+branch(play,0x35b,0x38e,ch!=2u);
    if(ch==2u){
        uint8_t pitch=(uint8_t)(note+voice->transpose);
        n+=4u+4u+indexed(profile->pitch_low_address,pitch)+4u;
        n+=4u+indexed(profile->pitch_high_address,pitch)+4u;
        n+=2u+3u+3u+4u+2u+2u+indirect(profile->bank_address,slot)+3u+2u+2u+2u;
        n+=indirect(profile->bank_address,slot+16u)+4u+3u+branch(play,0x387,0x38d,present);
        if(!present)n+=8u;
    }else{
        n+=4u+2u+2u+indirect(profile->bank_address,slot)+3u+2u+2u+2u;
        n+=indirect(profile->bank_address,slot+16u)+3u+branch(play,0x3a2,0x3b1,!present);
        if(present)n+=indirect(profile->bank_address,slot+16u)+2u+3u+3u+2u+3u+2u+branch(play,0x3b1,0x3b3,true);
        else n+=2u;
        n+=4u+4u+2u+4u; /* Patches, LDA #$18, STA D207. */
    }
    return n+6u;
}
static unsigned md1_sample_time(const Atari8MptMd1ControlProfile *profile,
    uint16_t play,uint8_t note)
{
    unsigned slot=(note-1u)&15u;bool present=slot<profile->bank->count;
    unsigned n=2u+2u+indirect(profile->bank_address,slot)+3u+2u+2u+2u+
        indirect(profile->bank_address,slot+16u)+3u+2u+3u+branch(play,0x2d8,0x2da,present);
    if(!present)n+=2u;
    return n+4u+2u+3u+5u+5u+2u+2u+4u+4u+6u;
}
/* Note setup is part of NEWDZW, not the later per-call instrument tick. */
static Atari8MptResult note_time(const Atari8Mpt *m,Atari8MptChannel *voice,
    uint16_t play,unsigned ch,uint8_t note,uint8_t *owner,unsigned *cycles,
    const Atari8MptMd2ControlProfile *md2,unsigned origin,uint32_t *drum_write,
    const Atari8MptMd1ControlProfile *md1,uint8_t *live)
{
    unsigned n=4u+4u+2u+global(play,0x8d2,ch)+5u+4u+branch(play,0x2b2,0x2f4,!md2&&!md1);
    if(md2){
        n+=2u+branch(play,0x2b6,0x2f0,true)+2u+branch(play,0x2f4,0x357,ch>=2u);
        if(ch>=2u){
            n+=sample_note_time(md2,voice,play,ch,note);
            if(ch==3u)*drum_write=origin+*cycles+n-6u;
            *cycles+=n;return ATARI8_MPT_OK;
        }
    }
    if(md1){
        n+=2u+branch(play,0x2b6,0x2f0,false)+global(play,0x8e2,ch)+2u+
            branch(play,0x2bd,0x2f4,voice->instrument!=31u);
        if(voice->instrument==31u){
            n+=4u+2u+2u+md1_sample_time(md1,play,note);
            *owner=(uint8_t)ch;*live&=(uint8_t)~(1u<<ch);*cycles+=n;return ATARI8_MPT_OK;
        }
    }
    n+=global(play,0x8d6,ch)+3u+global(play,0x8da,ch)+3u+3u;
    Atari8MptSpan span={0};
    if(md1?(*live&(1u<<ch))!=0:voice->instrument_selected)span=m->instruments[voice->instrument];
    n+=branch(play,0x302,0x34c,!span.data);
    if(!span.data)n+=6u;
    else{
        size_t available=atari8_mpt_instrument_available(m,voice->instrument);
        if(available<=34u)return ATARI8_MPT_BAD_FORMAT;
        n+=2u+indirect(span.address,32)+2u+5u;
        n+=indirect(span.address,32)+2u+4u+5u+2u;
        n+=indirect(span.address,33)+4u+3u+2u+5u+4u+2u+5u+2u;
        n+=indirect(span.address,34)+5u+5u;
        n+=2u+4u+5u+5u+5u; /* four variable clears (one zp,X) */
        n+=global(play,0x8ce,ch)+5u+6u;
        uint8_t pitch=(uint8_t)(note+voice->transpose);
        unsigned bank=((unsigned)span.data[33]<<2)&192u;
        n+=2u+global(play,0x8ca,ch)+2u+4u+indexed((uint16_t)(m->load_address+192u),(pitch&63u)|bank)+6u;
        n+=5u+4u+branch(play,0x34c,0x34d,ch==*owner);
        if(ch==*owner){n+=2u+4u+2u+4u+6u;*owner=255;}
        else n+=6u;
    }
    *cycles+=n;return ATARI8_MPT_OK;
}
static Atari8MptResult row_time(const Atari8Mpt *m,const Atari8MptChannel *before,
    uint16_t play,unsigned ch,uint8_t *owner,unsigned *cycles,
    const Atari8MptMd2ControlProfile *md2,uint32_t *drum_write,
    const Atari8MptMd1ControlProfile *md1,uint8_t *live)
{
    Atari8MptChannel voice=*before;
    Atari8MptSpan pattern=m->patterns[voice.pattern];
    size_t available=m->size-(size_t)(pattern.data-m->data);
    uint8_t cursor=voice.offset;unsigned n=13u;
    for(unsigned count=0;count<256;++count){
        if(cursor>=available)return ATARI8_MPT_BAD_FORMAT;
        unsigned token=pattern.data[cursor];
        n+=2u+indirect(pattern.address,cursor)+2u;cursor++;
        n+=branch(play,0x24b,0x24f,token!=254u);
        if(token==254u){n+=4u+6u;*cycles+=n;return ATARI8_MPT_OK;}
        n+=2u+branch(play,0x253,0x25b,token<224u);
        if(token>=224u){n+=4u+4u+branch(play,0x25b,0x244,true);continue;}
        n+=2u+branch(play,0x25f,0x269,token<208u);
        if(token>=208u){n+=2u+4u+4u+branch(play,0x269,0x244,true);continue;}
        n+=2u+branch(play,0x26d,0x276,token<192u);
        if(token>=192u){n+=2u+2u+5u+branch(play,0x276,0x244,true);continue;}
        n+=2u+branch(play,0x27a,0x281,token<128u);
        if(token>=128u){n+=2u+5u+branch(play,0x281,0x244,true);continue;}
        n+=2u+branch(play,0x285,0x2a0,token<64u);
        if(token>=64u){
            voice.instrument=(uint8_t)(token&31u);voice.instrument_selected=true;
            if(md1){
                *live&=(uint8_t)~(1u<<ch);
                if(m->instruments[voice.instrument].data)*live|=(uint8_t)(1u<<ch);
            }
            unsigned y=voice.instrument*2u;
            n+=2u+4u+2u+5u+2u+2u;
            n+=4u+indexed(m->load_address,y)+5u+2u;
            n+=4u+indexed(m->load_address,y+1u)+5u+3u+13u;
            continue;
        }
        Atari8MptResult r=note_time(m,&voice,play,ch,(uint8_t)token,owner,&n,md2,*cycles,drum_write,md1,live);
        if(r!=ATARI8_MPT_OK)return r;
        *cycles+=n;return ATARI8_MPT_OK;
    }
    return ATARI8_MPT_LIMIT;
}
static Atari8MptResult control_time(const Atari8MptSequence *s,uint16_t play,
    uint8_t *owner,unsigned *cycles,bool *stop_entry,
    const Atari8MptMd2ControlProfile *md2,uint32_t *drum_write,
    const Atari8MptMd1ControlProfile *md1,uint8_t *live)
{
    const Atari8Mpt *m=s->module;unsigned n=4u+branch(play,5,6,true)+20u;
    uint8_t timer=(uint8_t)(s->timer-1u);
    bool order=s->row>=m->pattern_rows;
    n+=branch(play,0x16,0x66,!order);
    if(order){
        n+=6u+branch(play,0x1b,0x1e,!timer);
        if(timer){n+=3u;goto done;}
        n+=6u;unsigned position=s->next_position;
        for(unsigned ch=0;ch<4;++ch){
            Atari8MptSpan track=m->tracks[ch];
            n+=2u+5u+5u+global(play,0x8b0,ch)+3u+global(play,0x8b4,ch)+3u+4u;
            for(unsigned jumps=0;;++jumps){
                if(jumps>=128u)return ATARI8_MPT_LIMIT;
                size_t offset=position*2u;
                if(offset+1u>=m->track_length[ch])return ATARI8_MPT_BAD_FORMAT;
                bool padded=m->padded_tracks&&offset>=track.size;
                if(!padded && (!track.data||offset+1u>=track.size))return ATARI8_MPT_BAD_FORMAT;
                unsigned token=padded?255u:track.data[offset],argument=padded?255u:track.data[offset+1u];
                n+=indirect(track.address,(unsigned)offset)+2u+2u+branch(play,0x3f,0x46,token==255u);
                if(token==255u){
                    n+=indirect(track.address,(unsigned)offset+1u)+branch(play,0x4a,0x43,argument>=128u);
                    if(argument>=128u){n+=3u;*stop_entry=true;goto done;}
                    n+=2u+2u+4u+3u;position=argument;continue;
                }
                n+=2u+branch(play,0x43,0x52,token!=254u);
                if(token==254u){n+=3u;*stop_entry=true;goto done;}
                n+=5u+indirect(track.address,(unsigned)offset+1u)+5u;break;
            }
            n+=2u+2u+branch(play,0x5f,0x23,ch!=3u);
        }
        n+=2u+4u+3u;goto done;
    }
    n+=6u+branch(play,0x6b,0xc2,!(timer&128u));
    if(!(timer&128u))goto done;
    n+=10u;
    for(int channel=3;channel>=0;--channel){
        unsigned ch=(unsigned)channel;const Atari8MptChannel *voice=&s->channels[ch];
        uint8_t skip=(uint8_t)(voice->skip-1u);
        n+=7u+branch(play,0x78,0xbc,!(skip&128u));
        if(skip&128u){
            unsigned pattern=voice->pattern,y=pattern*2u;
            n+=global(play,0x8e6,ch)+2u+2u;
            n+=4u+indexed((uint16_t)(m->load_address+64u),y)+3u+2u;
            n+=4u+indexed((uint16_t)(m->load_address+64u),y+1u)+3u+3u;
            bool present=m->patterns[pattern].data!=NULL;
            n+=branch(play,0x8c,0xbc,!present);
            if(present){
                n+=global(play,0x8ea,ch)+4u+6u;
                Atari8MptResult r=row_time(m,voice,play,ch,owner,&n,md2,drum_write,md1,live);
                if(r!=ATARI8_MPT_OK)return r;
                n+=4u+2u+2u+5u+global(play,0x8ee,ch)+5u+2u;
                n+=branch(play,0xa7,0xbc,ch!=2u);
                if(ch==2u)n+=global(play,0x8c2,ch)+24u;
            }
        }
        n+=2u+branch(play,0xbf,0x73,ch!=0);
    }
    n+=6u;
done:
    *cycles=n;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_mode0_control_clock_step(Atari8MptSequence *sequence,
    Atari8MptControlClock *clock,uint16_t play,Atari8MptControlTime *out)
{
    if(!sequence||!clock||!out||!sequence->module ||
        (clock->sample_owner>=4u&&clock->sample_owner!=255u)||clock->volume_level>15u)return ATARI8_MPT_BAD_FORMAT;
    if(sequence->module->variant!=ATARI8_MPT_MPT && sequence->module->variant!=ATARI8_MPT_MPD &&
        sequence->module->variant!=ATARI8_MPT_MD1 && sequence->module->variant!=ATARI8_MPT_MD2)
        return ATARI8_MPT_UNSUPPORTED;
    Atari8MptSequence next=*sequence;Atari8MptControlClock timing=*clock;Atari8MptControlTime result={0};
    Atari8MptResult r=atari8_mpt_sequence_step(&next,&result.control);
    if(r==ATARI8_MPT_EOF){*sequence=next;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    unsigned cycles=0;
    r=control_time(sequence,play,&timing.sample_owner,&cycles,&result.stop_entry,NULL,NULL,NULL,NULL);
    if(r!=ATARI8_MPT_OK)return r;
    if(result.stop_entry!=result.control.stopped)return ATARI8_MPT_BAD_FORMAT;
    result.cycles=cycles;
    if(result.control.stopped)timing.sample_owner=0;
    else if(result.control.flags[2])timing.volume_level=result.control.channels[2].attenuation^15u;
    *sequence=next;*clock=timing;*out=result;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_control_clock_step(Atari8MptSequence *sequence,
    Atari8MptControlClock *clock,uint16_t play,Atari8MptControlTime *out)
{
    if(!sequence||!sequence->module||!clock||!out||
        (clock->sample_owner>=4u&&clock->sample_owner!=255u)||clock->volume_level>15u)return ATARI8_MPT_BAD_FORMAT;
    if(sequence->module->variant!=ATARI8_MPT_MPT && sequence->module->variant!=ATARI8_MPT_MPD)
        return ATARI8_MPT_UNSUPPORTED;
    return atari8_mpt_mode0_control_clock_step(sequence,clock,play,out);
}
Atari8MptResult atari8_mpt_md2_control_clock_step(Atari8MptSequence *sequence,
    uint16_t play,const Atari8MptMd2ControlProfile *profile,Atari8MptMd2ControlTime *out)
{
    if(!sequence||!sequence->module||!profile||!profile->bank||!out)return ATARI8_MPT_BAD_FORMAT;
    if(sequence->module->variant!=ATARI8_MPT_MD2)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBundle checked;Atari8MptResult r=atari8_mpt_bind(sequence->module,profile->bank,&checked);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptSequence next=*sequence;Atari8MptMd2ControlTime result={0};
    r=atari8_mpt_sequence_step(&next,&result.prefix.control);
    if(r==ATARI8_MPT_EOF){*sequence=next;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    uint8_t owner=2;unsigned cycles=0;
    r=control_time(sequence,play,&owner,&cycles,&result.prefix.stop_entry,profile,&result.drum_write_cycle,NULL,NULL);
    if(r!=ATARI8_MPT_OK)return r;
    if(result.prefix.stop_entry!=result.prefix.control.stopped)return ATARI8_MPT_BAD_FORMAT;
    result.prefix.cycles=cycles;*sequence=next;*out=result;return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_md1_control_clock_step(Atari8MptSequence *sequence,
    Atari8MptMd1ControlClock *clock,uint16_t play,
    const Atari8MptMd1ControlProfile *profile,Atari8MptControlTime *out)
{
    if(!sequence||!sequence->module||!clock||!profile||!profile->bank||!out||
        (clock->sample_owner>=4u&&clock->sample_owner!=255u)||clock->live_instruments>15u)
        return ATARI8_MPT_BAD_FORMAT;
    if(sequence->module->variant!=ATARI8_MPT_MD1)return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBundle checked;Atari8MptResult r=atari8_mpt_bind(sequence->module,profile->bank,&checked);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptSequence next=*sequence;Atari8MptMd1ControlClock timing=*clock;Atari8MptControlTime result={0};
    r=atari8_mpt_sequence_step(&next,&result.control);
    if(r==ATARI8_MPT_EOF){*sequence=next;return r;}
    if(r!=ATARI8_MPT_OK)return r;
    unsigned cycles=0;
    r=control_time(sequence,play,&timing.sample_owner,&cycles,&result.stop_entry,NULL,NULL,profile,&timing.live_instruments);
    if(r!=ATARI8_MPT_OK)return r;
    if(result.stop_entry!=result.control.stopped)return ATARI8_MPT_BAD_FORMAT;
    if(result.control.stopped)timing=(Atari8MptMd1ControlClock){0};
    result.cycles=cycles;*sequence=next;*clock=timing;*out=result;return ATARI8_MPT_OK;
}
