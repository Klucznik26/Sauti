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
