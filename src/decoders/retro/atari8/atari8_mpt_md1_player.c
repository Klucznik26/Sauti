#include "atari8_mpt_md1_player.h"
#include <string.h>
Atari8MptResult atari8_mpt_md1_player_open(Atari8MptMd1Player *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Player next={0};
    Atari8MptResult r=atari8_mpt_md1_open(&next.sampler,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_sequence_open(&next.sequence,module,position,limit);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_instrument_open(&next.instrument,module);
    if (r!=ATARI8_MPT_OK) return r;
    next.sampler.channel=0; /* Original INIT clears KANSMP before MD1 starts. */
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_player_from_mode0(Atari8MptMd1Player *s,
    const Atari8MptEngine *source,const Atari8MptControlClock *clock,
    const Atari8MptBank *bank)
{
    if(!s||!source||!clock||!source->sequence.module||
       source->sequence.module!=source->instrument.module||clock->volume_level>15u||
       (clock->sample_owner!=0u&&clock->sample_owner!=255u))return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Player next={0};
    Atari8MptResult r=atari8_mpt_md1_open(&next.sampler,source->sequence.module,bank);
    if(r!=ATARI8_MPT_OK)return r;
    next.sequence=source->sequence;next.instrument=source->instrument;
    next.sampler.channel=clock->sample_owner;
    for(unsigned ch=0;ch<4;++ch){
        const Atari8MptChannel *voice=&source->sequence.channels[ch];
        if(voice->instrument>=32u)return ATARI8_MPT_BAD_FORMAT;
        next.instrument_live[ch]=voice->instrument_selected&&
            source->sequence.module->instruments[voice->instrument].data!=NULL;
    }
    *s=next;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_player_step(Atari8MptMd1Player *s,
    const uint8_t random[4],const Atari8MptBassTable *bass,Atari8MptMd1PlayerFrame *out)
{
    if (!s || !out || !s->sequence.module || s->sequence.module!=s->sampler.module ||
        s->sequence.module!=s->instrument.module) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Player next=*s; Atari8MptMd1PlayerFrame frame={0};
    Atari8MptResult r=atari8_mpt_sequence_step(&next.sequence,&frame.music.control);
    if (r==ATARI8_MPT_EOF) { s->sequence=next.sequence; return r; }
    if (r!=ATARI8_MPT_OK) return r;
    if (frame.music.control.stopped) {
        memset(next.instrument_live,0,sizeof next.instrument_live);
        next.sampler.active=false; next.sampler.channel=0;
    } else for (int ch=3;ch>=0;--ch) {
        const Atari8MptChannel *voice=&frame.music.control.channels[ch];
        uint8_t flags=frame.music.control.flags[ch];
        if (flags&ATARI8_MPT_EVENT_INSTRUMENT)
            next.instrument_live[ch]=s->sequence.module->instruments[voice->instrument].data!=NULL;
        if (!(flags&ATARI8_MPT_EVENT_NOTE)) continue;
        if (voice->instrument==31) {
            r=atari8_mpt_md1_trigger(&next.sampler,voice->note,(unsigned)ch);
            if (r!=ATARI8_MPT_OK) return r;
            next.instrument_live[ch]=false; frame.triggered|=(uint8_t)(1u<<ch);
        } else if (next.instrument_live[ch] && next.sampler.channel==ch) {
            next.sampler.active=false; next.sampler.channel=255;
            frame.cancelled|=(uint8_t)(1u<<ch);
        }
    }
    Atari8MptSequenceFrame pokey=frame.music.control;
    for (unsigned ch=0;ch<4;++ch) {
        pokey.channels[ch].instrument_selected=next.instrument_live[ch];
        if (next.instrument_live[ch]) frame.live_instruments|=(uint8_t)(1u<<ch);
    }
    r=atari8_mpt_instrument_tick(&next.instrument,&pokey,random,bass,&frame.music.registers);
    if (r!=ATARI8_MPT_OK) return r;
    Atari8MptEngineFrame *music=&frame.music;
    music->bass_pitch=next.instrument.channels[1].pitch;
    if (pokey.stopped) {
        for (unsigned i=0;i<9;++i) music->writes[music->write_count++]=(Atari8MptWrite){(uint16_t)(0xd208u-i),0};
    } else {
        if (next.sampler.channel<4) frame.suppressed_audc=(uint8_t)(1u<<next.sampler.channel);
        music->writes[music->write_count++]=(Atari8MptWrite){0xd20f,3};
        for (unsigned ch=0;ch<4;++ch)
            music->writes[music->write_count++]=(Atari8MptWrite){(uint16_t)(0xd200u+ch*2u),music->registers.audf[ch]};
        for (unsigned ch=0;ch<4;++ch) if (!(frame.suppressed_audc&(1u<<ch)))
            music->writes[music->write_count++]=(Atari8MptWrite){(uint16_t)(0xd201u+ch*2u),music->registers.audc[ch]};
        music->writes[music->write_count++]=(Atari8MptWrite){0xd208,music->registers.audctl};
    }
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_player_next_sample(Atari8MptMd1Player *s,Atari8MptMd1Frame *out)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    return atari8_mpt_md1_next(&s->sampler,out);
}
static unsigned cross(uint16_t play,unsigned after,unsigned target)
{return ((uint16_t)(play+after)>>8)!=((uint16_t)(play+target)>>8);}
static bool timed_write(const Atari8MptEngineFrame *frame,Atari8MptMd1WriteTime *time,
    unsigned *count,unsigned cycle,uint16_t address)
{
    if(*count>=frame->write_count||frame->writes[*count].address!=address)return false;
    time->offsets[(*count)++]=(uint16_t)cycle;return true;
}
Atari8MptResult atari8_mpt_md1_player_write_time(const Atari8MptMd1PlayerFrame *frame,
    uint16_t play,uint16_t bass_low,uint16_t bass_high,Atari8MptMd1WriteTime *out)
{
    if(!frame||!out)return ATARI8_MPT_BAD_FORMAT;
    const Atari8MptEngineFrame *music=&frame->music;unsigned mask=frame->suppressed_audc;
    Atari8MptMd1WriteTime time={0};unsigned count=0,n;
    if(music->control.stopped){
        if(mask||music->write_count!=9)return ATARI8_MPT_BAD_FORMAT;
        time.stop_first_cycle=(uint16_t)(1004u+98u*cross(play,0x734,0x72e));
        unsigned spacing=10u+cross(play,0x73c,0x736);
        for(unsigned i=0;i<9;++i){
            if(music->writes[i].value||!timed_write(music,&time,&count,i*spacing,(uint16_t)(0xd208u-i)))return ATARI8_MPT_BAD_FORMAT;
        }
        time.return_offset=(uint16_t)(8u*spacing+10u);
    }else{
        if(mask>8u||(mask&&(mask&(mask-1u)))||music->write_count!=10u-(mask!=0))return ATARI8_MPT_BAD_FORMAT;
        if(!timed_write(music,&time,&count,0,0xd20f))return ATARI8_MPT_BAD_FORMAT;
        unsigned first=16u+cross(play,0x103,0x112);
        if(music->registers.envelopes[1].audctl&0x10u){
            unsigned pitch=music->bass_pitch;
            first=35u+((bass_low&255u)+pitch>255u)+((bass_high&255u)+pitch>255u);
        }
        for(unsigned ch=0;ch<4;++ch)
            if(!timed_write(music,&time,&count,first+8u*ch,(uint16_t)(0xd200u+2u*ch)))return ATARI8_MPT_BAD_FORMAT;
        n=first+24u+4u+2u+4u+2u+2u+4u; /* LDA volume, LDX, LDY, CPY, BNE, LDX owner */
        if(mask&1u)n+=3u+cross(play,0x13b,0x13e);
        else{n+=2u+4u;if(!timed_write(music,&time,&count,n,0xd201))return ATARI8_MPT_BAD_FORMAT;}
        n+=4u+2u; /* LDA volume+1, CPX #1 */
        if(mask&2u)n+=3u+cross(play,0x145,0x148);
        else{n+=2u+4u;if(!timed_write(music,&time,&count,n,0xd203))return ATARI8_MPT_BAD_FORMAT;}
        n+=2u+2u+4u+2u; /* CPY #2, untaken BEQ, LDA volume+2, CPX #2 */
        if(mask&4u)n+=3u+cross(play,0x153,0x156);
        else{n+=2u+4u;if(!timed_write(music,&time,&count,n,0xd205))return ATARI8_MPT_BAD_FORMAT;}
        n+=4u+2u; /* LDA volume+3, CPX #3 */
        if(mask&8u)n+=3u+cross(play,0x15d,0x160);
        else{n+=2u+4u;if(!timed_write(music,&time,&count,n,0xd207))return ATARI8_MPT_BAD_FORMAT;}
        n+=20u;
        if(!timed_write(music,&time,&count,n,0xd208)||count!=music->write_count)return ATARI8_MPT_BAD_FORMAT;
        time.return_offset=(uint16_t)(n+6u);
    }
    *out=time;return ATARI8_MPT_OK;
}
