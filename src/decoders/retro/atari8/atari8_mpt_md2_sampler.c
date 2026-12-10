#include "atari8_mpt_md2_sampler.h"
#include "atari8_antic.h"
#include "atari8_cpu_clock.h"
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
Atari8MptResult atari8_mpt_md2_sampler_next(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out)
{
    if (!s || !volume || !out || s->melody.module!=s->drum.module || s->melody.bank!=s->drum.bank)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s; Atari8MptMd2SamplerFrame frame={0};
    Atari8MptResult r=atari8_mpt_md2_drum_next(&next.drum,&frame.drum);
    if (r!=ATARI8_MPT_OK) return r;
    if (frame.drum.write_upper) frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.upper};
    r=atari8_mpt_md2_melody_next(&next.melody,volume,external_bytes,&frame.melody[0]);
    if (r!=ATARI8_MPT_OK) return r;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody[0].value};
    if (frame.drum.write_lower) frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.lower};
    const uint8_t *second=external_bytes ? external_bytes+1 : NULL;
    r=atari8_mpt_md2_melody_next(&next.melody,volume,second,&frame.melody[1]);
    if (r!=ATARI8_MPT_OK) return r;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody[1].value};
    *s=next; *out=frame; return ATARI8_MPT_OK;
}


static unsigned page_cross(uint16_t code,unsigned after,unsigned target)
{ return ((uint16_t)(code+after)>>8)!=((uint16_t)(code+target)>>8); }
static bool advance(uint64_t *cycle,unsigned cpu,bool refresh)
{
    uint64_t amount=refresh?sauti_atari8_cpu_clocks((uint32_t)(*cycle%114u),cpu):cpu;
    if (*cycle>UINT64_MAX-amount) return false;
    *cycle+=amount;return true;
}
static unsigned vcount(uint64_t cycle,bool ntsc)
{ return atari8_antic_vcount(cycle-1u,ntsc); }
/* CPX samples VCOUNT on its last bus cycle; each equal test loops via BEQ.
 * Bound is independent of song duration (one VCOUNT step is 228 cycles). */
static bool wait_vcount(uint64_t *cycle,unsigned held,bool ntsc,unsigned crossing,bool refresh)
{
    for (unsigned i=0;i<64u;i++) {
        if (!advance(cycle,4u,refresh)) return false;
        if (vcount(*cycle,ntsc)!=held) return advance(cycle,2u,refresh);
        if (!advance(cycle,3u+crossing,refresh)) return false;
    }
    return false;
}
Atari8MptResult atari8_mpt_md2_sampler_begin(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t *external_byte,
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2PairBoundary *boundary,
    Atari8MptMd2TimedHalf *out)
{
    if (!s || !volume || !timing || !boundary || !out ||
        s->melody.module!=s->drum.module || s->melody.bank!=s->drum.bank) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s;Atari8MptMd2TimedHalf frame={0};
    Atari8MptMd2Drum preview=s->drum;Atari8MptMd2DrumFrame drum;
    Atari8MptResult r=atari8_mpt_md2_drum_next(&preview,&drum);
    if (r!=ATARI8_MPT_OK) return r;
    frame.drum.sample_address=drum.sample_address;frame.drum.write_upper=drum.write_upper;
    frame.drum.upper=drum.upper;
    uint16_t duration;
    r=atari8_mpt_md2_melody_next_timed(&next.melody,volume,external_byte,
        timing->melody_address,timing->volume_address,&frame.melody,&duration);
    if (r!=ATARI8_MPT_OK) return r;
    uint64_t cycle=timing->entry_cycle;
    if (!advance(&cycle,4u,timing->refresh)) return ATARI8_MPT_LIMIT;
    unsigned held=vcount(cycle,timing->ntsc);
    if (!advance(&cycle,19u,timing->refresh)) return ATARI8_MPT_LIMIT;
    if (drum.write_upper) {
        frame.cycles[frame.write_count]=cycle;
        frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,drum.upper};
    }
    if (!advance(&cycle,6u+duration,timing->refresh) ||
        !wait_vcount(&cycle,held,timing->ntsc,page_cross(timing->pair_address,22u,17u),timing->refresh) ||
        !advance(&cycle,4u,timing->refresh)) return ATARI8_MPT_LIMIT;
    frame.cycles[frame.write_count]=cycle;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody.value};
    frame.next_cycle=cycle;
    Atari8MptMd2PairBoundary saved={s->melody.module,s->melody.bank,cycle,
        timing->pair_address,timing->melody_address,timing->ntsc,true,timing->refresh};
    *s=next;*boundary=saved;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_sampler_resume(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t *external_byte,
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2PairBoundary *boundary,
    Atari8MptMd2TimedHalf *out)
{
    if (!s || !volume || !timing || !boundary || !out || !boundary->pending ||
        s->melody.module!=boundary->module || s->drum.module!=boundary->module ||
        s->melody.bank!=boundary->bank || s->drum.bank!=boundary->bank ||
        timing->entry_cycle<boundary->cycle || timing->pair_address!=boundary->pair_address ||
        timing->melody_address!=boundary->melody_address || timing->ntsc!=boundary->ntsc || timing->refresh!=boundary->refresh)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s;Atari8MptMd2TimedHalf frame={0};
    Atari8MptResult r=atari8_mpt_md2_drum_next(&next.drum,&frame.drum);
    if (r!=ATARI8_MPT_OK) return r;
    uint16_t duration;
    r=atari8_mpt_md2_melody_next_timed(&next.melody,volume,external_byte,
        timing->melody_address,timing->volume_address,&frame.melody,&duration);
    if (r!=ATARI8_MPT_OK) return r;
    uint64_t cycle=timing->entry_cycle;uint16_t code=timing->pair_address;
    if (!advance(&cycle,4u,timing->refresh)) return ATARI8_MPT_LIMIT;
    unsigned held=vcount(cycle,timing->ntsc),prefix;
    if (s->drum.address%256u!=255u) prefix=13u+page_cross(code,34u,50u);
    else if (s->drum.pages!=1u) prefix=25u+page_cross(code,40u,50u);
    else prefix=36u;
    if (!advance(&cycle,prefix+6u,timing->refresh)) return ATARI8_MPT_LIMIT;
    if (frame.drum.write_lower) {
        frame.cycles[frame.write_count]=cycle;
        frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.lower};
    }
    if (!advance(&cycle,6u+duration,timing->refresh) ||
        !wait_vcount(&cycle,held,timing->ntsc,page_cross(code,63u,58u),timing->refresh) ||
        !advance(&cycle,4u,timing->refresh)) return ATARI8_MPT_LIMIT;
    frame.cycles[frame.write_count]=cycle;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody.value};
    if (!advance(&cycle,timing->repeat ? 7u+page_cross(code,71u,0u) : 12u,timing->refresh)) return ATARI8_MPT_LIMIT;
    frame.next_cycle=cycle;
    *s=next;boundary->pending=false;*out=frame;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_sampler_next_timed(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2TimedPair *out)
{
    if (!s || !timing || !out) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s;Atari8MptMd2TimedPair frame={0};
    Atari8MptMd2PairTiming second=*timing;Atari8MptMd2PairBoundary boundary;
    Atari8MptMd2TimedHalf first,last;
    Atari8MptResult r=atari8_mpt_md2_sampler_begin(&next,volume,external_bytes,timing,&boundary,&first);
    if (r!=ATARI8_MPT_OK) return r;
    second.entry_cycle=first.next_cycle;
    r=atari8_mpt_md2_sampler_resume(&next,volume,external_bytes ? external_bytes+1 : NULL,&second,&boundary,&last);
    if (r!=ATARI8_MPT_OK) return r;
    frame.pair.drum=last.drum;frame.pair.melody[0]=first.melody;frame.pair.melody[1]=last.melody;
    const Atari8MptMd2TimedHalf *halves[]={&first,&last};
    for (unsigned half=0;half<2;half++)for(unsigned i=0;i<halves[half]->write_count;i++) {
        unsigned n=frame.pair.write_count++;
        frame.pair.writes[n]=halves[half]->writes[i];frame.cycles[n]=halves[half]->cycles[i];
    }
    frame.next_cycle=last.next_cycle;*s=next;*out=frame;return ATARI8_MPT_OK;
}
