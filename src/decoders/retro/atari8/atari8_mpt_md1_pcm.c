#include "atari8_mpt_md1_pcm.h"
static Atari8MptResult queue(Atari8MptMd1Pcm *s)
{
    Atari8MptResult r=atari8_mpt_md1_clock_next(&s->clock,&s->stream,&s->pending);
    if (r==ATARI8_MPT_EOF) { s->has_pending=false; return ATARI8_MPT_OK; }
    if (r!=ATARI8_MPT_OK) return r;
    s->has_pending=true; return ATARI8_MPT_OK;
}
static Atari8MptResult tick(Atari8MptMd1Pcm *s,int16_t out[2],bool *ready)
{
    uint8_t levels[2]; atari8_core_levels(&s->core,levels);
    *ready=atari8_pcm_feed(&s->pcm,levels,out);
    atari8_core_step(&s->core,1); ++s->cycle;
    if (s->has_pending && s->cycle==s->pending.cycle) {
        if (!atari8_core_write(&s->core,s->pending.write.address,s->pending.write.value))
            return ATARI8_MPT_UNSUPPORTED;
        return queue(s);
    }
    return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_pcm_open_timed(Atari8MptMd1Pcm *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,uint8_t note,unsigned channel,
    uint32_t rate,bool ntsc,bool dc_block,bool refresh)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Pcm next={0};
    Atari8MptResult r=atari8_mpt_md1_open(&next.stream,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_md1_trigger(&next.stream,note,channel);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_md1_clock_open_timed(&next.clock,&next.stream,0,refresh);
    if (r!=ATARI8_MPT_OK) return r;
    atari8_core_reset(&next.core,ntsc,false);
    bool ok=ntsc ? atari8_pcm_init_ntsc_exact(&next.pcm,rate,1,dc_block)
        : atari8_pcm_init(&next.pcm,next.core.pokey[0].clock_hz,rate,1,dc_block);
    if (!ok) return ATARI8_MPT_UNSUPPORTED;
    atari8_pcm_set_band_limited(&next.pcm,dc_block);
    next.note=note; next.channel=(uint8_t)channel; next.ntsc=ntsc; next.dc_block=dc_block;
    next.end_cycle=next.clock.finish_cycle;
    next.length=next.end_cycle*next.pcm.cycle_units/next.pcm.clock_units;
    r=queue(&next); if (r!=ATARI8_MPT_OK) return r;
    if (!next.length) while (next.cycle<next.end_cycle) {
        int16_t ignored[2]; bool ready;
        r=tick(&next,ignored,&ready); if (r!=ATARI8_MPT_OK) return r;
        if (ready) return ATARI8_MPT_BAD_FORMAT;
    }
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_pcm_open(Atari8MptMd1Pcm *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,uint8_t note,unsigned channel,
    uint32_t rate,bool ntsc,bool dc_block)
{ return atari8_mpt_md1_pcm_open_timed(s,module,bank,note,channel,rate,ntsc,dc_block,false); }
Atari8MptResult atari8_mpt_md1_pcm_next(Atari8MptMd1Pcm *s,int16_t out[2])
{
    if (!s || !out || !s->stream.module || !s->stream.bank) return ATARI8_MPT_BAD_FORMAT;
    if (s->position==s->length) return ATARI8_MPT_EOF;
    Atari8MptMd1Pcm next=*s; int16_t frame[2]={0,0}; bool got=false;
    while (next.cycle<next.end_cycle) {
        int16_t current[2]; bool ready;
        Atari8MptResult r=tick(&next,current,&ready);
        if (r!=ATARI8_MPT_OK) return r;
        if (ready) {
            if (got) return ATARI8_MPT_BAD_FORMAT;
            frame[0]=current[0]; frame[1]=current[1]; got=true; ++next.position;
            if (next.position<next.length) break;
        }
    }
    if (!got) return ATARI8_MPT_BAD_FORMAT;
    *s=next; out[0]=frame[0]; out[1]=frame[1]; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_pcm_seek(Atari8MptMd1Pcm *s,uint64_t position)
{
    if (!s || !s->stream.module || !s->stream.bank || position>s->length) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Pcm next;
    Atari8MptResult r=atari8_mpt_md1_pcm_open_timed(&next,s->stream.module,s->stream.bank,
        s->note,s->channel,s->pcm.rate,s->ntsc,s->dc_block,s->clock.refresh);
    if (r!=ATARI8_MPT_OK) return r;
    int16_t ignored[2];
    while (next.position<position) {
        r=atari8_mpt_md1_pcm_next(&next,ignored); if (r!=ATARI8_MPT_OK) return r;
    }
    *s=next; return ATARI8_MPT_OK;
}
