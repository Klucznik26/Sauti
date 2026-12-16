#include "atari8_mpt_md2_player.h"
#include <string.h>
Atari8MptResult atari8_mpt_md2_player_open(Atari8MptMd2Player *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Player next={0};
    Atari8MptResult r=atari8_mpt_md2_control_open(&next.control,module,bank,position,limit);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_instrument_open(&next.instrument,module);
    if (r!=ATARI8_MPT_OK) return r;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_player_from_mode0(Atari8MptMd2Player *s,
    const Atari8MptEngine *source,const Atari8MptControlClock *clock,
    const Atari8MptBank *bank,uint16_t idle_address,
    const Atari8MptMd2Tables *tables,Atari8MptWrite *write)
{
    if(!s||!source||!clock||!write||!source->sequence.module||
       source->sequence.module!=source->instrument.module||clock->volume_level>15u||
       (clock->sample_owner!=0u&&clock->sample_owner!=255u))return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Player next={0};
    Atari8MptResult r=atari8_mpt_md2_sampler_open(&next.control.sampler,source->sequence.module,bank);
    if(r!=ATARI8_MPT_OK)return r;
    if(!tables||!tables->dac||tables->dac_size<256u)return ATARI8_MPT_UNSUPPORTED;
    next.control.sequence=source->sequence;next.instrument=source->instrument;
    next.control.volume_level=clock->volume_level;
    memcpy(next.control.volume,tables->dac+(unsigned)clock->volume_level*16u,16);
    next.control.volume_ready=true;
    Atari8MptWrite init;
    r=atari8_mpt_md2_player_init_sampler(&next,idle_address,tables,&init);
    if(r!=ATARI8_MPT_OK)return r;
    *s=next;*write=init;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_player_step(Atari8MptMd2Player *s,
    const Atari8MptMd2Tables *tables,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptMd2PlayerFrame *out)
{
    if (!s || !out || !s->control.sequence.module ||
        s->control.sequence.module!=s->instrument.module) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Player next=*s; Atari8MptMd2PlayerFrame frame={0};
    Atari8MptResult r=atari8_mpt_md2_control_step(&next.control,tables,&frame.samples);
    if (r==ATARI8_MPT_EOF) { s->control.sequence=next.control.sequence; return r; }
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_instrument_tick_md2(&next.instrument,&frame.samples.music,random,bass,&frame.registers);
    if (r!=ATARI8_MPT_OK) return r;
    if (frame.samples.music.stopped) {
        for (unsigned i=0;i<9;++i)
            frame.writes[frame.write_count++]=(Atari8MptWrite){(uint16_t)(0xd208u-i),0};
    } else {
        if (frame.samples.drum_triggered)
            frame.writes[frame.write_count++]=(Atari8MptWrite){0xd207,0x18};
        frame.writes[frame.write_count++]=(Atari8MptWrite){0xd20f,3};
        for (unsigned ch=0;ch<4;++ch)
            frame.writes[frame.write_count++]=(Atari8MptWrite){(uint16_t)(0xd200u+ch*2u),frame.registers.audf[ch]};
        for (unsigned ch=0;ch<2;++ch)
            frame.writes[frame.write_count++]=(Atari8MptWrite){(uint16_t)(0xd201u+ch*2u),frame.registers.audc[ch]};
        frame.writes[frame.write_count++]=(Atari8MptWrite){0xd208,frame.registers.audctl};
    }
    *s=next; *out=frame; return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_md2_player_init_sampler(Atari8MptMd2Player *s,
    uint16_t idle_address,const Atari8MptMd2Tables *tables,Atari8MptWrite *write)
{
    if (!s || !write || !s->control.sequence.module ||
        s->control.sequence.module!=s->instrument.module ||
        s->control.sequence.module!=s->control.sampler.melody.module ||
        s->control.sequence.module!=s->control.sampler.drum.module ||
        !s->control.sampler.melody.bank ||
        s->control.sampler.melody.bank!=s->control.sampler.drum.bank)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Player next=*s;
    if (!next.control.volume_ready) {
        if (!tables || !tables->dac || tables->dac_size<256) return ATARI8_MPT_UNSUPPORTED;
        memcpy(next.control.volume,tables->dac,16);
        next.control.volume_level=0; next.control.volume_ready=true;
    }
    /* INIC8 preserves fraction, end page, drum cursor/pages and VOLSMP.
     * It changes the melodic pointer/increment and disables drum stores. */
    next.control.sampler.melody.address=idle_address;
    next.control.sampler.melody.step=0;
    next.control.sampler.melody.triggered=true;
    next.control.sampler.drum.enabled=false;
    *s=next; *write=(Atari8MptWrite){0xd207,0x18}; return ATARI8_MPT_OK;
}
