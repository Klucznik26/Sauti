#include "atari8_mpt_md1_clock.h"
static bool same_stream(const Atari8MptMd1 *a,const Atari8MptMd1 *b)
{
    return a->module==b->module && a->bank==b->bank && a->position==b->position &&
        a->sample==b->sample && a->channel==b->channel && a->low==b->low && a->active==b->active;
}
static Atari8MptResult initialize(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,bool continuing,bool fresh)
{
    if (!s || !stream || !stream->module || !stream->bank) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptVariant variant=stream->bank->variant;
    if (variant!=ATARI8_MPT_D8 && variant!=ATARI8_MPT_D15) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd1Clock next={0}; next.expected=*stream;
    next.period=variant==ATARI8_MPT_D8 ? 228 : 114;
    if (!stream->active) {
        if (entry>UINT64_MAX-13u) return ATARI8_MPT_LIMIT;
        next.next_cycle=entry; next.finish_cycle=entry+13u;
    } else {
        if (stream->low || (!continuing && stream->position)) return ATARI8_MPT_UNSUPPORTED;
        if (stream->channel>=4 || stream->sample>=16 || stream->sample>=stream->bank->count)
            return ATARI8_MPT_BAD_FORMAT;
        Atari8MptSpan span=stream->bank->samples[stream->sample];
        if (!span.data || !span.size || (span.size&255u) || (span.address&255u) ||
            span.size>65536u-span.address || stream->position>=span.size) return ATARI8_MPT_BAD_FORMAT;
        /* A continuing J7 entry skips LDY #0 / INC CZYSMP, but takes BNE. */
        uint64_t prefix=(variant==ATARI8_MPT_D8 ? 41u : 47u)-(stream->position && !fresh ? 7u : 0u);
        if (entry>UINT64_MAX-prefix) return ATARI8_MPT_LIMIT;
        uint64_t sync=entry+prefix,wait=114u-sync%114u;
        uint64_t tail=variant==ATARI8_MPT_D8 ? 119u : 5u;
        if (sync>UINT64_MAX-wait-tail) return ATARI8_MPT_LIMIT;
        next.next_cycle=sync+wait+tail;
        next.remaining=(span.size-stream->position)*2u;
        uint64_t duration=(next.remaining-1u)*next.period+27u;
        if (next.next_cycle>UINT64_MAX-duration) return ATARI8_MPT_LIMIT;
        next.finish_cycle=next.next_cycle+duration;
    }
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_open(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry)
{ return initialize(s,stream,entry,false,true); }
Atari8MptResult atari8_mpt_md1_clock_next(Atari8MptMd1Clock *s,
    Atari8MptMd1 *stream,Atari8MptMd1TimedFrame *out)
{
    if (!s || !stream || !out) return ATARI8_MPT_BAD_FORMAT;
    if (!same_stream(stream,&s->expected)) return ATARI8_MPT_BAD_FORMAT;
    if (!s->remaining) return ATARI8_MPT_EOF;
    Atari8MptMd1Clock next=*s; Atari8MptMd1 sample=*stream; Atari8MptMd1TimedFrame frame={0};
    bool tail=next.tail_pending,fresh=tail && next.tail_fresh;
    if (tail) { frame.write=next.tail_write; sample=next.tail_stream; next.tail_pending=false; }
    else {
        Atari8MptResult r=atari8_mpt_md1_next(&sample,&frame.write);
        if (r!=ATARI8_MPT_OK) return r;
    }
    frame.cycle=next.next_cycle; --next.remaining; next.expected=sample;
    next.half_valid=!tail && sample.low;
    next.half_cycle=next.half_valid ? frame.cycle : 0;
    next.fresh_entry=fresh;
    next.boundary_valid=!sample.low && sample.active;
    bool page=tail ? next.tail_y==255 : !(sample.position&255u);
    next.boundary_cycle=next.boundary_valid ? frame.cycle+(page ? 18u : 5u) : 0;
    if (next.remaining) next.next_cycle+=next.period;
    *s=next; *stream=sample; *out=frame; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{
    if (!s || !stream || !cycle || !same_stream(stream,&s->expected)) return ATARI8_MPT_BAD_FORMAT;
    if (!s->remaining) return ATARI8_MPT_EOF;
    if (!s->boundary_valid) return ATARI8_MPT_UNSUPPORTED;
    *cycle=s->boundary_cycle; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_resume(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry)
{
    if (!s || !stream) return ATARI8_MPT_BAD_FORMAT;
    if (!s->boundary_valid || entry<s->boundary_cycle) return ATARI8_MPT_UNSUPPORTED;
    bool fresh=s->fresh_entry && same_stream(stream,&s->expected);
    return initialize(s,stream,entry,true,fresh);
}
Atari8MptResult atari8_mpt_md1_clock_half_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{
    if (!s || !stream || !cycle || !same_stream(stream,&s->expected)) return ATARI8_MPT_BAD_FORMAT;
    if (!s->remaining) return ATARI8_MPT_EOF;
    if (!s->half_valid) return ATARI8_MPT_UNSUPPORTED;
    *cycle=s->half_cycle; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_loaded_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{
    uint64_t boundary;
    if (!cycle) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptResult r=atari8_mpt_md1_clock_half_boundary(s,stream,&boundary);
    if (r!=ATARI8_MPT_OK) return r;
    if (boundary>UINT64_MAX-5u) return ATARI8_MPT_LIMIT;
    *cycle=boundary+5u; return ATARI8_MPT_OK;
}
static Atari8MptResult resume_half(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change,
    const uint8_t *unmapped,bool loaded)
{
    if (!s || !stream || !stream->bank || !stream->module) return ATARI8_MPT_BAD_FORMAT;
    if (!s->half_valid || entry<s->half_cycle) return ATARI8_MPT_UNSUPPORTED;
    if (loaded && (entry-s->half_cycle<5u)) return ATARI8_MPT_UNSUPPORTED;
    const Atari8MptMd1 *old=&s->expected;
    if (stream->bank!=old->bank || stream->module!=old->module || old->channel>=4 ||
        old->sample>=old->bank->count || old->sample>=16) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSpan previous=old->bank->samples[old->sample];
    if (!previous.data || old->position>=previous.size) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Clock next={0}; next.expected=*stream; next.period=s->period;
    next.tail_stream=*stream; next.tail_y=(uint8_t)old->position; uint8_t packed;
    bool direct_end=false;
    if (change==ATARI8_MD1_HALF_KEEP) {
        if (!same_stream(stream,old)) return ATARI8_MPT_BAD_FORMAT;
        packed=previous.data[old->position];
        ++next.tail_stream.position; next.tail_stream.low=false;
        next.tail_stream.active=next.tail_stream.position<previous.size;
        direct_end=!next.tail_stream.active;
    } else if (change==ATARI8_MD1_HALF_CANCEL) {
        if (stream->active) return ATARI8_MPT_BAD_FORMAT;
        packed=previous.data[old->position];
        next.tail_stream.sample=old->sample; next.tail_stream.position=old->position+1;
        next.tail_stream.low=false;
        direct_end=next.tail_stream.position==previous.size;
    } else if (change==ATARI8_MD1_HALF_TRIGGER) {
        if (stream->position || stream->low || stream->channel>=4 || stream->sample>=16)
            return ATARI8_MPT_BAD_FORMAT;
        if (stream->sample>=stream->bank->count) {
            if (stream->active) return ATARI8_MPT_BAD_FORMAT;
            if (!loaded && !unmapped) return ATARI8_MPT_UNSUPPORTED;
            packed=loaded ? previous.data[old->position] : *unmapped;
        } else {
            Atari8MptSpan span=stream->bank->samples[stream->sample];
            if (!stream->active || !span.data || !span.size || (span.size&255u) ||
                (span.address&255u) || span.size>65536u-span.address) return ATARI8_MPT_BAD_FORMAT;
            packed=loaded ? previous.data[old->position] : span.data[next.tail_y];
            next.tail_stream.position=next.tail_y==255 ? 256u : 0;
            next.tail_stream.active=next.tail_stream.position<span.size;
            direct_end=!next.tail_stream.active;
        }
        next.tail_fresh=next.tail_stream.active;
    } else return ATARI8_MPT_BAD_FORMAT;
    uint64_t prefix=(next.period==228 ? 11u : 17u)-(loaded ? 5u : 0u);
    if (entry>UINT64_MAX-prefix) return ATARI8_MPT_LIMIT;
    uint64_t sync=entry+prefix,wait=114u-sync%114u,tail=next.period==228 ? 119u : 5u;
    if (sync>UINT64_MAX-wait-tail) return ATARI8_MPT_LIMIT;
    next.next_cycle=sync+wait+tail; next.remaining=1;
    uint64_t duration;
    if (next.tail_stream.active) {
        size_t size=stream->bank->samples[next.tail_stream.sample].size;
        next.remaining+=(size-next.tail_stream.position)*2u;
        duration=(next.remaining-1u)*next.period+27u;
    } else duration=direct_end ? 27u : (next.tail_y==255 ? 31u : 18u);
    if (next.next_cycle>UINT64_MAX-duration) return ATARI8_MPT_LIMIT;
    next.finish_cycle=next.next_cycle+duration; next.tail_pending=true;
    next.tail_write=(Atari8MptMd1Frame){(uint16_t)(0xd201u+old->channel*2u),
        (uint8_t)(packed|0x10u),(uint8_t)(packed&15u),!next.tail_stream.active};
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_resume_half(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change,const uint8_t *unmapped)
{ return resume_half(s,stream,entry,change,unmapped,false); }
Atari8MptResult atari8_mpt_md1_clock_resume_loaded(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change)
{ return resume_half(s,stream,entry,change,NULL,true); }
