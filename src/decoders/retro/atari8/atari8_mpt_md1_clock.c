#include "atari8_mpt_md1_clock.h"
#include "atari8_cpu_clock.h"
static bool same_stream(const Atari8MptMd1 *a,const Atari8MptMd1 *b)
{
    return a->module==b->module && a->bank==b->bank && a->position==b->position &&
        a->sample==b->sample && a->channel==b->channel && a->low==b->low && a->active==b->active;
}
/* NMOS WSYNC bus windows, with optional headless refresh. No display DMA.
 * end is the ending edge of STA WSYNC. A second STA reads three cycles;
 * indexed STA AUDC,X reads four cycles and writes on its fifth cycle. */
static bool sync_window(uint64_t end,uint64_t *start,uint64_t *release)
{
    if (!end || end==UINT64_MAX) return false;
    uint64_t write=end-1u,base=write-write%114u;
    uint64_t delta=105u+(write%114u>=104u?114u:0u);
    if (base>UINT64_MAX-delta) return false;
    *start=end+1u; *release=base+delta; return true;
}
static bool reads_after(uint64_t *cycle,unsigned reads,uint64_t start,uint64_t release,bool refresh)
{
    for (unsigned i=0;i<reads;++i) {
        for (;;) {
            if (*cycle>=start && *cycle<release) *cycle=release;
            uint64_t held=refresh?sauti_atari8_cpu_clocks((uint32_t)(*cycle%114u),1)-1u:0;
            if (!held) break;
            if (*cycle>UINT64_MAX-held) return false;
            *cycle+=held;
            /* Refresh can consume WSYNC's free cycle: recheck RDY before
             * allowing the CPU read, as in the machine bus arbiter. */
        }
        if (*cycle==UINT64_MAX) return false;
        ++*cycle;
    }
    return true;
}
static bool advance(uint64_t *cycle,unsigned cpu,bool refresh)
{
    uint64_t delta=refresh?sauti_atari8_cpu_clocks((uint32_t)(*cycle%114u),cpu):cpu;
    if (*cycle>UINT64_MAX-delta) return false;
    *cycle+=delta; return true;
}
static bool store_after(uint64_t *cycle,unsigned reads,uint64_t start,uint64_t release,bool refresh)
{
    return reads_after(cycle,reads,start,release,refresh)&&advance(cycle,1,refresh);
}
static bool sync_dac(uint64_t end,bool two,uint64_t *dac,bool refresh)
{
    uint64_t start,release;
    if (!sync_window(end,&start,&release)) return false;
    if (two) {
        if (!store_after(&end,3,start,release,refresh) || !sync_window(end,&start,&release)) return false;
    }
    if (!store_after(&end,4,start,release,refresh)) return false;
    *dac=end; return true;
}
static Atari8MptResult initialize(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,bool continuing,bool fresh,bool refresh)
{
    if (!s || !stream || !stream->module || !stream->bank) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptVariant variant=stream->bank->variant;
    if (variant!=ATARI8_MPT_D8 && variant!=ATARI8_MPT_D15) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd1Clock next={0}; next.expected=*stream; next.refresh=refresh;
    next.period=variant==ATARI8_MPT_D8 ? 228 : 114;
    if (!stream->active) {
        uint64_t duration=refresh?sauti_atari8_cpu_clocks((uint32_t)(entry%114u),13):13;
        if (entry>UINT64_MAX-duration) return ATARI8_MPT_LIMIT;
        next.next_cycle=entry; next.finish_cycle=entry+duration;
    } else {
        if (stream->low || (!continuing && stream->position)) return ATARI8_MPT_UNSUPPORTED;
        if (stream->channel>=4 || stream->sample>=16 || stream->sample>=stream->bank->count)
            return ATARI8_MPT_BAD_FORMAT;
        Atari8MptSpan span=stream->bank->samples[stream->sample];
        if (!span.data || !span.size || (span.size&255u) || (span.address&255u) ||
            span.size>65536u-span.address || stream->position>=span.size) return ATARI8_MPT_BAD_FORMAT;
        /* A continuing J7 entry skips LDY #0 / INC CZYSMP, but takes BNE. */
        uint64_t prefix=(variant==ATARI8_MPT_D8 ? 41u : 47u)-(stream->position && !fresh ? 7u : 0u);
        if (refresh) prefix=sauti_atari8_cpu_clocks((uint32_t)(entry%114u),(uint32_t)prefix);
        if (entry>UINT64_MAX-prefix) return ATARI8_MPT_LIMIT;
        if (!sync_dac(entry+prefix,variant==ATARI8_MPT_D8,&next.next_cycle,refresh)) return ATARI8_MPT_LIMIT;
        next.remaining=(span.size-stream->position)*2u;
        /* Refresh may consume D15's one free WSYNC read, moving the first
         * upper DAC edge from h=109 to h=110. Lower writes realign to 109;
         * no whole scanline is lost after the initial burst alignment.
         * The final lower write's 27-cycle RTS tail ends at h=22. */
        uint64_t first_delay=next.refresh?next.next_cycle%114u-109u:0;
        uint64_t duration=(next.remaining-1u)*next.period+27u-first_delay;
        if (next.next_cycle>UINT64_MAX-duration) return ATARI8_MPT_LIMIT;
        next.finish_cycle=next.next_cycle+duration;
    }
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_open(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry)
{ return initialize(s,stream,entry,false,true,false); }
Atari8MptResult atari8_mpt_md1_clock_open_timed(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,bool refresh)
{ return initialize(s,stream,entry,false,true,refresh); }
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
    next.byte_valid=!tail && !sample.low;
    next.byte_cycle=next.byte_valid ? frame.cycle : 0;
    next.half_valid=!tail && sample.low;
    next.half_cycle=next.half_valid ? frame.cycle : 0;
    next.fresh_entry=fresh;
    next.boundary_valid=!sample.low && sample.active;
    bool page=tail ? next.tail_y==255 : !(sample.position&255u);
    next.boundary_cycle=next.boundary_valid?frame.cycle:0;
    if(next.boundary_valid&&!advance(&next.boundary_cycle,page?18u:5u,next.refresh))return ATARI8_MPT_LIMIT;
    if (next.remaining) {
        if(tail) next.next_cycle=next.tail_next_cycle;
        else if (next.refresh) {
            /* Upper -> lower: LDA/ORA, D8 STA or D15 NOP patch, WSYNC.
             * Lower -> upper: INY/page update and continuing J7 prefix.
             * D15 refresh can consume the free read on ordinary byte
             * entries too, so upper writes cannot use a fixed cadence. */
            unsigned prefix=sample.low?(next.period==228?11u:17u):
                ((sample.position&255u)?5u:18u)+(next.period==228?34u:40u);
            uint64_t delta=sauti_atari8_cpu_clocks((uint32_t)(frame.cycle%114u),prefix);
            if (frame.cycle>UINT64_MAX-delta ||
                !sync_dac(frame.cycle+delta,next.period==228,&next.next_cycle,true))
                return ATARI8_MPT_LIMIT;
        } else next.next_cycle=tail?next.tail_next_cycle:next.next_cycle+next.period;
    }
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
    return initialize(s,stream,entry,true,fresh,s->refresh);
}
Atari8MptResult atari8_mpt_md1_clock_half_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{
    if (!s || !stream || !cycle || !same_stream(stream,&s->expected)) return ATARI8_MPT_BAD_FORMAT;
    if (!s->remaining) return ATARI8_MPT_EOF;
    if (!s->half_valid) return ATARI8_MPT_UNSUPPORTED;
    *cycle=s->half_cycle; return ATARI8_MPT_OK;
}
enum { AFTER_PATCH=8, BEFORE_DAC=9 };
static uint64_t checkpoint_offset(const Atari8MptMd1Clock *s,unsigned point)
{
    if (point==AFTER_PATCH) return s->period==228 ? 11u : 13u;
    if (point==BEFORE_DAC) return s->period==228 ? 113u : 17u;
    return point;
}
static Atari8MptResult read_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle,unsigned elapsed)
{
    uint64_t boundary;
    if (!cycle) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptResult r=atari8_mpt_md1_clock_half_boundary(s,stream,&boundary);
    if (r!=ATARI8_MPT_OK) return r;
    uint64_t offset=checkpoint_offset(s,elapsed);
    if (boundary>UINT64_MAX-offset) return ATARI8_MPT_LIMIT;
    *cycle=boundary+offset; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_loaded_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{ return read_boundary(s,stream,cycle,5u); }
Atari8MptResult atari8_mpt_md1_clock_prepared_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{ return read_boundary(s,stream,cycle,7u); }
Atari8MptResult atari8_mpt_md1_clock_play_stall(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,Atari8MptMd1SyncPoint point,uint64_t entry,uint32_t *out)
{
    if(!out||(point!=ATARI8_MD1_SYNC_AFTER_PATCH&&point!=ATARI8_MD1_SYNC_BEFORE_DAC))return ATARI8_MPT_BAD_FORMAT;
    uint64_t cycle;Atari8MptResult r=read_boundary(s,stream,&cycle,
        point==ATARI8_MD1_SYNC_AFTER_PATCH?AFTER_PATCH:BEFORE_DAC);
    if(r!=ATARI8_MPT_OK)return r;
    if(entry<cycle)return ATARI8_MPT_BAD_FORMAT;
    uint32_t stall=0;
    if(point==ATARI8_MD1_SYNC_BEFORE_DAC||s->period==228){
        uint64_t start,release;if(!sync_window(cycle,&start,&release))return ATARI8_MPT_LIMIT;
        if(entry>=release){*out=0;return ATARI8_MPT_OK;}
        uint64_t end=entry,baseline=s->refresh?sauti_atari8_cpu_clocks((uint32_t)(entry%114u),2):2;
        if(!reads_after(&end,2,start,release,s->refresh))return ATARI8_MPT_LIMIT;
        if(end-entry<baseline||end-entry-baseline>114u)return ATARI8_MPT_LIMIT;
        stall=(uint32_t)(end-entry-baseline);
    }
    *out=stall;return ATARI8_MPT_OK;
}
static Atari8MptResult resume_half(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change,
    const uint8_t *unmapped,unsigned elapsed)
{
    if (!s || !stream || !stream->bank || !stream->module) return ATARI8_MPT_BAD_FORMAT;
    if (!s->half_valid || entry<s->half_cycle) return ATARI8_MPT_UNSUPPORTED;
    if (entry-s->half_cycle<checkpoint_offset(s,elapsed)) return ATARI8_MPT_UNSUPPORTED;
    const Atari8MptMd1 *old=&s->expected;
    if (stream->bank!=old->bank || stream->module!=old->module || old->channel>=4 ||
        old->sample>=old->bank->count || old->sample>=16) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSpan previous=old->bank->samples[old->sample];
    if (!previous.data || old->position>=previous.size) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Clock next={0}; next.expected=*stream; next.period=s->period; next.refresh=s->refresh;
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
            if (!elapsed && !unmapped) return ATARI8_MPT_UNSUPPORTED;
            packed=elapsed ? previous.data[old->position] : *unmapped;
        } else {
            Atari8MptSpan span=stream->bank->samples[stream->sample];
            if (!stream->active || !span.data || !span.size || (span.size&255u) ||
                (span.address&255u) || span.size>65536u-span.address) return ATARI8_MPT_BAD_FORMAT;
            packed=elapsed ? previous.data[old->position] : span.data[next.tail_y];
            next.tail_stream.position=next.tail_y==255 ? 256u : 0;
            next.tail_stream.active=next.tail_stream.position<span.size;
            direct_end=!next.tail_stream.active;
        }
        next.tail_fresh=next.tail_stream.active;
    } else return ATARI8_MPT_BAD_FORMAT;
    if (elapsed==AFTER_PATCH || elapsed==BEFORE_DAC) {
        uint64_t cycle=entry,start=0,release=0;
        /* The checkpoint is after the store, before its RDY wait. Music
         * can consume that wait; a short/zero intervention must retain it. */
        if (elapsed==BEFORE_DAC || next.period==228) {
            uint64_t delta=checkpoint_offset(s,elapsed);
            if (s->half_cycle>UINT64_MAX-delta ||
                !sync_window(s->half_cycle+delta,&start,&release)) return ATARI8_MPT_LIMIT;
        }
        if (elapsed==AFTER_PATCH) {
            if (!store_after(&cycle,3,start,release,next.refresh) || !sync_dac(cycle,false,&next.next_cycle,next.refresh)) return ATARI8_MPT_LIMIT;
        } else {
            if (!store_after(&cycle,4,start,release,next.refresh)) return ATARI8_MPT_LIMIT;
            next.next_cycle=cycle;
        }
    } else {
        uint64_t prefix=(next.period==228 ? 11u : 17u)-elapsed;
        uint64_t cycle=entry;
        if (!advance(&cycle,(unsigned)prefix,next.refresh) ||
            !sync_dac(cycle,next.period==228,&next.next_cycle,next.refresh)) return ATARI8_MPT_LIMIT;
    }
    next.remaining=1;
    if (next.tail_stream.active) {
        uint64_t entry_next=next.next_cycle;
        if(!advance(&entry_next,next.tail_y==255?18u:5u,next.refresh))return ATARI8_MPT_LIMIT;
        Atari8MptMd1Clock following;
        Atari8MptResult r=initialize(&following,&next.tail_stream,entry_next,true,next.tail_fresh,next.refresh);
        if (r!=ATARI8_MPT_OK) return r;
        next.remaining+=following.remaining; next.tail_next_cycle=following.next_cycle;
        next.finish_cycle=following.finish_cycle;
    } else {
        unsigned duration=direct_end ? 27u : (next.tail_y==255 ? 31u : 18u);
        next.finish_cycle=next.next_cycle;
        if(!advance(&next.finish_cycle,duration,next.refresh))return ATARI8_MPT_LIMIT;
    }
    next.tail_pending=true;
    next.tail_write=(Atari8MptMd1Frame){(uint16_t)(0xd201u+old->channel*2u),
        (uint8_t)(packed|0x10u),(uint8_t)(packed&15u),!next.tail_stream.active};
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_resume_half(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change,const uint8_t *unmapped)
{ return resume_half(s,stream,entry,change,unmapped,0u); }
Atari8MptResult atari8_mpt_md1_clock_resume_loaded(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change)
{ return resume_half(s,stream,entry,change,NULL,5u); }
Atari8MptResult atari8_mpt_md1_clock_resume_prepared(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change)
{ return resume_half(s,stream,entry,change,NULL,7u); }
Atari8MptResult atari8_mpt_md1_clock_sync_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,Atari8MptMd1SyncPoint point,uint64_t *cycle)
{
    if (point!=ATARI8_MD1_SYNC_AFTER_PATCH && point!=ATARI8_MD1_SYNC_BEFORE_DAC)
        return ATARI8_MPT_BAD_FORMAT;
    return read_boundary(s,stream,cycle,point==ATARI8_MD1_SYNC_AFTER_PATCH ? AFTER_PATCH : BEFORE_DAC);
}
Atari8MptResult atari8_mpt_md1_clock_resume_sync(Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change,Atari8MptMd1SyncPoint point)
{
    if (point!=ATARI8_MD1_SYNC_AFTER_PATCH && point!=ATARI8_MD1_SYNC_BEFORE_DAC)
        return ATARI8_MPT_BAD_FORMAT;
    return resume_half(s,stream,entry,change,NULL,
        point==ATARI8_MD1_SYNC_AFTER_PATCH ? AFTER_PATCH : BEFORE_DAC);
}
Atari8MptResult atari8_mpt_md1_clock_byte_boundary(const Atari8MptMd1Clock *s,
    const Atari8MptMd1 *stream,uint64_t *cycle)
{
    if (!s || !stream || !cycle || !same_stream(stream,&s->expected)) return ATARI8_MPT_BAD_FORMAT;
    if (!s->byte_valid) return s->remaining ? ATARI8_MPT_UNSUPPORTED : ATARI8_MPT_EOF;
    *cycle=s->byte_cycle; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_clock_resume_byte(Atari8MptMd1Clock *s,
    Atari8MptMd1 *stream,uint64_t entry,Atari8MptMd1HalfChange change)
{
    if (!s || !stream || !stream->module || !stream->bank) return ATARI8_MPT_BAD_FORMAT;
    if (!s->byte_valid || entry<s->byte_cycle) return ATARI8_MPT_UNSUPPORTED;
    const Atari8MptMd1 *old=&s->expected;
    if (stream->module!=old->module || stream->bank!=old->bank || old->low ||
        !old->position || old->sample>=16 || old->sample>=old->bank->count || old->channel>=4)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSpan previous=old->bank->samples[old->sample];
    if (!previous.data || old->position>previous.size) return ATARI8_MPT_BAD_FORMAT;
    bool page=!(old->position&255u),direct_end=false,fresh=false;
    Atari8MptMd1 sample=*stream;
    if (change==ATARI8_MD1_HALF_KEEP) {
        if (!same_stream(stream,old)) return ATARI8_MPT_BAD_FORMAT;
        direct_end=!sample.active;
    } else if (change==ATARI8_MD1_HALF_CANCEL) {
        if (sample.active) return ATARI8_MPT_BAD_FORMAT;
        sample.position=old->position; sample.sample=old->sample; sample.low=false;
        direct_end=old->position==previous.size;
    } else if (change==ATARI8_MD1_HALF_TRIGGER) {
        if (sample.position || sample.low || sample.channel>=4 || sample.sample>=16)
            return ATARI8_MPT_BAD_FORMAT;
        if (sample.sample<sample.bank->count) {
            Atari8MptSpan span=sample.bank->samples[sample.sample];
            if (!sample.active || !span.data || !span.size || (span.size&255u) ||
                (span.address&255u) || span.size>65536u-span.address) return ATARI8_MPT_BAD_FORMAT;
            sample.position=page ? 256u : 0;
            sample.active=sample.position<span.size; direct_end=!sample.active;
        } else if (sample.active) return ATARI8_MPT_BAD_FORMAT;
        fresh=sample.active;
    } else return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd1Clock next;
    if (direct_end) {
        next=(Atari8MptMd1Clock){0}; next.expected=sample; next.period=s->period;next.refresh=s->refresh;
        next.next_cycle=entry; next.finish_cycle=entry;
        if(!advance(&next.finish_cycle,27u,next.refresh))return ATARI8_MPT_LIMIT;
    } else {
        uint64_t entry_next=entry;
        if(!advance(&entry_next,page?18u:5u,s->refresh))return ATARI8_MPT_LIMIT;
        Atari8MptResult r=initialize(&next,&sample,entry_next,true,fresh,s->refresh);
        if (r!=ATARI8_MPT_OK) return r;
    }
    *s=next; *stream=sample; return ATARI8_MPT_OK;
}
