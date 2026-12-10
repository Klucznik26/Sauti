#include "atari8_mpt_md2_sampler.h"
Atari8MptResult atari8_mpt_md2_sampler_open(Atari8MptMd2Sampler *s,
    const Atari8Mpt *module,const Atari8MptBank *bank)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next={0};
    Atari8MptResult r=atari8_mpt_md2_melody_open(&next.melody,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_md2_drum_open(&next.drum,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    *s=next; return ATARI8_MPT_OK;
}
static Atari8MptResult sampler_step(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out,
    const Atari8MptMd2PairTiming *timing,uint16_t durations[2])
{
    if (!s || !volume || !out || s->melody.module!=s->drum.module || s->melody.bank!=s->drum.bank)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s; Atari8MptMd2SamplerFrame frame={0};
    Atari8MptResult r=atari8_mpt_md2_drum_next(&next.drum,&frame.drum);
    if (r!=ATARI8_MPT_OK) return r;
    if (frame.drum.write_upper) frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.upper};
    r=timing ? atari8_mpt_md2_melody_next_timed(&next.melody,volume,external_bytes,
        timing->melody_address,timing->volume_address,&frame.melody[0],&durations[0])
        : atari8_mpt_md2_melody_next(&next.melody,volume,external_bytes,&frame.melody[0]);
    if (r!=ATARI8_MPT_OK) return r;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody[0].value};
    if (frame.drum.write_lower) frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.lower};
    const uint8_t *second=external_bytes ? external_bytes+1 : NULL;
    r=timing ? atari8_mpt_md2_melody_next_timed(&next.melody,volume,second,
        timing->melody_address,timing->volume_address,&frame.melody[1],&durations[1])
        : atari8_mpt_md2_melody_next(&next.melody,volume,second,&frame.melody[1]);
    if (r!=ATARI8_MPT_OK) return r;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody[1].value};
    *s=next; *out=frame; return ATARI8_MPT_OK;
}

Atari8MptResult atari8_mpt_md2_sampler_next(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out)
{ return sampler_step(s,volume,external_bytes,out,NULL,NULL); }

static unsigned page_cross(uint16_t code,unsigned after,unsigned target)
{ return ((uint16_t)(code+after)>>8)!=((uint16_t)(code+target)>>8); }
static bool advance(uint64_t *cycle,unsigned amount)
{
    if (*cycle>UINT64_MAX-amount) return false;
    *cycle+=amount;return true;
}
static unsigned vcount(uint64_t cycle,bool ntsc)
{ return (unsigned)((cycle/114u%(ntsc ? 262u : 312u))/2u); }
/* CPX samples VCOUNT on its last bus cycle; each equal test loops via BEQ.
 * Bound is independent of song duration (one VCOUNT step is 228 cycles). */
static bool wait_vcount(uint64_t *cycle,unsigned held,bool ntsc,unsigned crossing)
{
    for (unsigned i=0;i<64u;i++) {
        if (!advance(cycle,4u)) return false;
        if (vcount(*cycle,ntsc)!=held) return advance(cycle,2u);
        if (!advance(cycle,3u+crossing)) return false;
    }
    return false;
}
Atari8MptResult atari8_mpt_md2_sampler_next_timed(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2TimedPair *out)
{
    if (!s || !timing || !out) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s;Atari8MptMd2TimedPair frame={0};uint16_t durations[2];
    Atari8MptResult r=sampler_step(&next,volume,external_bytes,&frame.pair,timing,durations);
    if (r!=ATARI8_MPT_OK) return r;
    uint64_t cycle=timing->entry_cycle;uint16_t code=timing->pair_address;unsigned index=0,held;
    if (!advance(&cycle,4u)) return ATARI8_MPT_LIMIT;
    held=vcount(cycle,timing->ntsc);
    if (!advance(&cycle,19u)) return ATARI8_MPT_LIMIT;
    if (frame.pair.drum.write_upper) frame.cycles[index++]=cycle;
    if (!advance(&cycle,6u+durations[0]) ||
        !wait_vcount(&cycle,held,timing->ntsc,page_cross(code,22u,17u)) ||
        !advance(&cycle,4u)) return ATARI8_MPT_LIMIT;
    frame.cycles[index++]=cycle;
    if (!advance(&cycle,4u)) return ATARI8_MPT_LIMIT;
    held=vcount(cycle,timing->ntsc);
    unsigned prefix;
    if (s->drum.address%256u!=255u) prefix=13u+page_cross(code,34u,50u);
    else if (s->drum.pages!=1u) prefix=25u+page_cross(code,40u,50u);
    else prefix=36u;
    if (!advance(&cycle,prefix+6u)) return ATARI8_MPT_LIMIT;
    if (frame.pair.drum.write_lower) frame.cycles[index++]=cycle;
    if (!advance(&cycle,6u+durations[1]) ||
        !wait_vcount(&cycle,held,timing->ntsc,page_cross(code,63u,58u)) ||
        !advance(&cycle,4u)) return ATARI8_MPT_LIMIT;
    frame.cycles[index++]=cycle;
    if (!advance(&cycle,timing->repeat ? 7u+page_cross(code,71u,0u) : 12u)) return ATARI8_MPT_LIMIT;
    frame.next_cycle=cycle;
    *s=next;*out=frame;return ATARI8_MPT_OK;
}
