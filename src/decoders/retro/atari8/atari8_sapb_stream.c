#include "atari8_sapb_stream.h"
#include <stdlib.h>
#include <string.h>

/* A standard B/C block can include a full PLAYER watchdog, alignment
 * to FASTPLAY, then an idle IRQ under a separate watchdog. Each watchdog
 * is bounded by the larger of two seconds and one period. At both clocks
 * the longest legal period exceeds two seconds. Round up at PAL, the
 * slower clock, to include a partial PCM frame carried into this block. */
#define MAX_BUFFER_FRAMES ((3ull * 32767u * 114u * 192000u + 1773446u) / 1773447u)
#define CHECKPOINT_SECONDS 10u
#define CHECKPOINT_COUNT 32u
#define CHECKPOINT_MAX_UNREAD 65536u

typedef struct StreamState {
    struct StreamState *candidate; /* owned only during one producer call */
    Atari8SapAllocator allocator;
    Atari8Sapb decoder;
    int16_t (*buffer)[2];
    size_t capacity, begin, end;
    uint64_t position;
    Atari8SapbResult terminal;
    bool buffer_failed,buffer_oom;
} StreamState;

struct Atari8SapbStream {
    Atari8SapAllocator allocator;
    uint8_t *source;
    size_t size;
    int song;
    uint32_t rate;
    unsigned timing_flags;
    bool declared_eof, frame_restart;
    StreamState *state;
    StreamState *checkpoints[CHECKPOINT_COUNT];
    uint64_t last_seek_replayed, max_interval_frames;
};

static void free_state(StreamState *s);

static void capture(void *context, const int16_t frame[2])
{
    StreamState *s=context;
    if (s->buffer_failed) return;
    if (s->end==s->capacity) {
        size_t cap=s->capacity ? s->capacity*2u : 1024u;
        if (cap>MAX_BUFFER_FRAMES) cap=MAX_BUFFER_FRAMES;
        if (cap<=s->capacity) {
            s->buffer_failed=true;
            return;
        }
        void *p=s->allocator.realloc(s->allocator.user,s->buffer,cap*sizeof(*s->buffer));
        if (!p && s->candidate) {
            /* The speculative checkpoint must yield to required PCM.
             * A failed realloc leaves the existing prefix intact. */
            free_state(s->candidate);
            s->candidate=NULL;
            p=s->allocator.realloc(s->allocator.user,s->buffer,cap*sizeof(*s->buffer));
        }
        if (!p) {
            s->buffer_failed=s->buffer_oom=true;
            return;
        }
        s->buffer=p;
        s->capacity=cap;
    }
    s->buffer[s->end][0]=frame[0];
    s->buffer[s->end][1]=frame[1];
    ++s->end;
}

static void free_state(StreamState *s)
{
    if (s) {
        Atari8SapAllocator a=s->allocator;
        if (s->buffer) a.free(a.user,s->buffer);
        a.free(a.user,s);
    }
}

/* Private checkpoint of the owned machine, including PCM integrator
 * and unread frames. The only self-pointers in this decoder are the
 * CPU bus context and our capture sink context. Rebind both before
 * the copy is used. No external observers are installed by this API. */
static Atari8SapbResult clone_state(const StreamState *src, StreamState **out)
{
    *out=NULL;
    StreamState *s=src->allocator.alloc(src->allocator.user,sizeof(*s));
    if (!s) return ATARI8_SAPB_NO_MEMORY;
    *s=*src;
    s->candidate=NULL;
    s->buffer=NULL;
    s->capacity=s->begin=s->end=0;
    s->decoder.machine.cpu.bus=&s->decoder.machine;
    s->decoder.machine.sink_context=s;
    size_t unread=src->end-src->begin;
    if (unread) {
        s->buffer=s->allocator.alloc(s->allocator.user,unread*sizeof(*s->buffer));
        if (!s->buffer) {
            free_state(s);
            return ATARI8_SAPB_NO_MEMORY;
        }
        memcpy(s->buffer,src->buffer+src->begin,unread*sizeof(*s->buffer));
        s->capacity=s->end=unread;
    }
    *out=s;
    return ATARI8_SAPB_OK;
}

/* Prefer healthy states at exact ten-second PCM boundaries.
 * Each slot is a bounded, optional acceleration; allocation failure
 * must not affect playback or invalidate a previous checkpoint. */
static void remember(Atari8SapbStream *owner,const StreamState *s)
{
    uint64_t spacing=(uint64_t)owner->rate*CHECKPOINT_SECONDS;
    /* The producer can reach TIME before the consumer drains the last
     * interval. Its unread tail is a valid checkpoint, including EOF. */
    bool final_tail=s->terminal==ATARI8_SAPB_EOF && s->begin<s->end;
    if (!s->position || s->position%spacing ||
        (s->terminal!=ATARI8_SAPB_OK && !final_tail) || s->buffer_failed ||
        s->end-s->begin>CHECKPOINT_MAX_UNREAD) return;
    size_t slot=(size_t)((s->position/spacing-1u)%CHECKPOINT_COUNT);
    StreamState *old=owner->checkpoints[slot];
    if (old && old->position==s->position) return;
    StreamState *copy;
    if (clone_state(s,&copy)!=ATARI8_SAPB_OK) return;
    free_state(old);
    owner->checkpoints[slot]=copy;
}

static Atari8SapbResult new_state(const Atari8SapbStream *owner, StreamState **out)
{
    *out=NULL;
    StreamState *s=owner->allocator.alloc(owner->allocator.user,sizeof(*s));
    if (!s) return ATARI8_SAPB_NO_MEMORY;
    memset(s,0,sizeof(*s)); s->allocator=owner->allocator;
    Atari8SapbResult r=atari8_sapb_open_model(&s->decoder,owner->source,
        owner->size,owner->song,owner->rate,capture,s,owner->frame_restart,owner->timing_flags|ATARI8_TIMING_STIMER);
    if (r!=ATARI8_SAPB_OK) {
        free_state(s);
        return r;
    }
    if (owner->declared_eof)
        (void)atari8_sapb_enable_declared_eof(&s->decoder);
    *out=s;
    return ATARI8_SAPB_OK;
}

/* Probe only a prefix on disposable state. A finite PLAYER can also
 * lose tempo by regularly occupying three or more FASTPLAY periods.
 * As in auto mode, a single delay is insufficient evidence. */
static Atari8SapbResult find_main_loop(const Atari8SapbStream *owner, bool *found)
{
    StreamState *trial;
    Atari8SapbResult r=clone_state(owner->state,&trial);
    if (r!=ATARI8_SAPB_OK) return r;
    Atari8Sapb *d=&trial->decoder;
    d->machine.sink=NULL;
    d->machine.count_only=true;
    *found=false;
    unsigned long_calls=0;
    bool on_time=false;
    uint64_t origin=d->machine.master_cycles;
    uint64_t window=3u*d->machine.pcm.clock_hz/5u;
    for (unsigned call=0;call<24;++call) {
        /* Always test the first call for a non-returning PLAYER. Later
         * calls matter only if the earliest possible qualifying deadline
         * fits. Each long call consumes at least three grid periods.
         * Use deadlines rather than elapsed ticks (IRQ overshoot). */
        if (call) {
            unsigned needed=long_calls ? 1u : 2u;
            if (needed+!on_time>24u-call) break;
            uint64_t earliest=d->next_deadline-origin+
                (3u*needed+!on_time)*d->info.interval;
            if (earliest>window) break;
            if (d->machine.limit_output &&
                earliest*d->machine.pcm.rate/d->machine.pcm.clock_hz>=d->machine.output_limit)
                break;
        }
        uint64_t before=d->missed_intervals;
        r=atari8_sapb_interval(d);
        if (r!=ATARI8_SAPB_OK) {
            *found=!call && r==ATARI8_SAPB_RUNTIME && !d->idle_irq_timeout &&
                d->machine.status==ATARI8_MACHINE_BUDGET;
            break;
        }
        uint64_t elapsed=d->machine.master_cycles-origin;
        if (elapsed>window) break;
        if (d->missed_intervals==before) on_time=true;
        if (d->missed_intervals-before<2u || ++long_calls<2u || !on_time) continue;

        /* Restart has its own INIT timing. Check it from scratch through
         * the same deadlines, including calls skipped by standard. */
        uint64_t periods=d->intervals+d->missed_intervals;
        r=atari8_sapb_open_model(d,owner->source,owner->size,owner->song,owner->rate,
                                 NULL,NULL,true,ATARI8_TIMING_STIMER);
        if (r!=ATARI8_SAPB_OK) break;
        d->machine.count_only=true;
        while (d->intervals<periods && r==ATARI8_SAPB_OK && !d->missed_intervals)
            r=atari8_sapb_interval(d);
        *found=r==ATARI8_SAPB_OK && !d->missed_intervals;
        break;
    }
    free_state(trial);
    return ATARI8_SAPB_OK;
}

bool atari8_sapb_stream_frame_restart(const Atari8SapbStream *s)
{
    return s && s->frame_restart;
}

Atari8SapbResult atari8_sapb_stream_open_model_alloc(Atari8SapbStream **out,
    const uint8_t *data, size_t size, int song, uint32_t rate,
    bool declared_eof, bool frame_restart, unsigned timing_flags, const Atari8SapAllocator *allocator)
{
    if (!out) return ATARI8_SAPB_BAD_FORMAT;
    *out=NULL;
    bool find_loop=(timing_flags&ATARI8_STREAM_FIND_MAIN_LOOP)!=0;
    timing_flags&=~ATARI8_STREAM_FIND_MAIN_LOOP;
    if (timing_flags&~ATARI8_TIMING_SERVICE_STACK) return ATARI8_SAPB_UNSUPPORTED;
    if (find_loop && (frame_restart || timing_flags)) return ATARI8_SAPB_UNSUPPORTED;
    if (!allocator || !allocator->alloc || !allocator->realloc || !allocator->free) return ATARI8_SAPB_BAD_FORMAT;
    if (!data || !size || size>8u*1024u*1024u)
        return ATARI8_SAPB_BAD_FORMAT;
    Atari8SapbStream *s=allocator->alloc(allocator->user,sizeof(*s));
    if (!s) return ATARI8_SAPB_NO_MEMORY;
    memset(s,0,sizeof(*s)); s->allocator=*allocator;
    s->source=allocator->alloc(allocator->user,size);
    if (!s->source) {
        allocator->free(allocator->user,s);
        return ATARI8_SAPB_NO_MEMORY;
    }
    memcpy(s->source,data,size);
    s->size=size;
    s->song=song;
    s->rate=rate;
    s->declared_eof=declared_eof;
    s->frame_restart=frame_restart;
    s->timing_flags=timing_flags;
    Atari8SapbResult r=new_state(s,&s->state);
    if (r==ATARI8_SAPB_OK && find_loop && s->state->decoder.info.type=='B') {
        r=find_main_loop(s,&s->frame_restart);
        if (r==ATARI8_SAPB_OK && s->frame_restart) {
            free_state(s->state);
            r=new_state(s,&s->state);
        }
    }
    if (r!=ATARI8_SAPB_OK) {
        atari8_sapb_stream_close(s);
        return r;
    }
    /* B/C may spend eight periods in PLAYER, round up to the next
     * grid point and spend another eight in a final idle IRQ. D can
     * also skip periods. Use the same conservative bound for all modes,
     * rounded up for a fractional PCM phase. */
    const Atari8Sapb *decoder=&s->state->decoder;
    uint64_t clock=decoder->machine.pcm.clock_hz;
    s->max_interval_frames=((uint64_t)decoder->info.interval*17u*rate+clock-1u)/clock;
    *out=s;
    return ATARI8_SAPB_OK;
}

Atari8SapbResult atari8_sapb_stream_open_alloc(Atari8SapbStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,const Atari8SapAllocator *allocator)
{
    return atari8_sapb_stream_open_model_alloc(out,data,size,song,rate,
        declared_eof,frame_restart,0,allocator);
}

static void *default_alloc(void *user,size_t size) { (void)user; return malloc(size); }
static void *default_realloc(void *user,void *ptr,size_t size) { (void)user; return realloc(ptr,size); }
static void default_free(void *user,void *ptr) { (void)user; free(ptr); }

Atari8SapbResult atari8_sapb_stream_open(Atari8SapbStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,bool declared_eof,bool frame_restart)
{
    const Atari8SapAllocator a={NULL,default_alloc,default_realloc,default_free};
    return atari8_sapb_stream_open_alloc(out,data,size,song,rate,declared_eof,frame_restart,&a);
}

Atari8SapbResult atari8_sapb_stream_open_model(Atari8SapbStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,unsigned timing_flags)
{
    const Atari8SapAllocator a={NULL,default_alloc,default_realloc,default_free};
    return atari8_sapb_stream_open_model_alloc(out,data,size,song,rate,
        declared_eof,frame_restart,timing_flags,&a);
}

void atari8_sapb_stream_close(Atari8SapbStream *s)
{
    if (s) {
        free_state(s->state);
        for (unsigned i=0;i<CHECKPOINT_COUNT;++i)
            free_state(s->checkpoints[i]);
        Atari8SapAllocator a=s->allocator;
        if (s->source) a.free(a.user,s->source);
        a.free(a.user,s);
    }
}

/* NULL output here means discard, used only by private seek replay. */
static Atari8SapbResult consume(Atari8SapbStream *owner,StreamState *s,
    int16_t (*out)[2],
    size_t capacity, size_t *produced)
{
    *produced=0;
    unsigned empty=0;
    const uint64_t spacing=(uint64_t)owner->rate*CHECKPOINT_SECONDS;
    while (*produced<capacity) {
        if (s->begin==s->end) {
            if (s->terminal!=ATARI8_SAPB_OK) return s->terminal;
            /* Keep a candidate only while the producer can overshoot
             * the next checkpoint by more than the unread audio cap.
             * Never evict a good snapshot on a prediction or a fault. */
            size_t slot=0;
            uint64_t gap=spacing-s->position%spacing;
            if (s->position && owner->max_interval_frames>gap+CHECKPOINT_MAX_UNREAD &&
                gap<=UINT64_MAX-s->position) {
                uint64_t target=s->position+gap;
                slot=(size_t)((target/spacing-1u)%CHECKPOINT_COUNT);
                const StreamState *old=owner->checkpoints[slot];
                if (!old || old->position<s->position || old->position>target)
                    (void)clone_state(s,&s->candidate);
            }
            s->begin=s->end=0;
            s->terminal=atari8_sapb_interval(&s->decoder);
            StreamState *candidate=s->candidate;
            s->candidate=NULL;
            if (candidate) {
                if (!s->buffer_failed && s->end>gap+CHECKPOINT_MAX_UNREAD &&
                    (s->terminal==ATARI8_SAPB_OK || s->terminal==ATARI8_SAPB_EOF)) {
                    free_state(owner->checkpoints[slot]);
                    owner->checkpoints[slot]=candidate;
                } else free_state(candidate);
            }
            if (s->buffer_failed) s->terminal=s->buffer_oom ? ATARI8_SAPB_NO_MEMORY : ATARI8_SAPB_RUNTIME;
            if (!s->end && s->terminal==ATARI8_SAPB_OK) {
                /* FASTPLAY can produce less than one PCM frame per
                 * interval, but must eventually make progress. */
                if (++empty>=1024u) {
                    s->terminal=ATARI8_SAPB_RUNTIME;
                    return s->terminal;
                }
                continue;
            }
            empty=0;
            if (!s->end) return s->terminal;
        }
        size_t n=s->end-s->begin;
        if (n>capacity-*produced) n=capacity-*produced;
        uint64_t until=spacing-s->position%spacing;
        if (n>until) n=(size_t)until;
        if ((uint64_t)n>UINT64_MAX-s->position) {
            s->terminal=ATARI8_SAPB_RUNTIME;
            return s->terminal;
        }
        if (out) memcpy(out+*produced,s->buffer+s->begin,n*sizeof(*out));
        s->begin+=n;
        s->position+=n;
        *produced+=n;
        if (s->position%spacing==0) remember(owner,s);
    }
    return ATARI8_SAPB_OK;
}

Atari8SapbResult atari8_sapb_stream_read(Atari8SapbStream *s,
    int16_t (*out)[2], size_t capacity, size_t *produced)
{
    if (!produced) return ATARI8_SAPB_BAD_FORMAT;
    *produced=0;
    if (!s || (!out && capacity) || capacity>SIZE_MAX/sizeof(*out))
        return ATARI8_SAPB_BAD_FORMAT;
    return consume(s,s->state,out,capacity,produced);
}

uint64_t atari8_sapb_stream_tell(const Atari8SapbStream *s)
{
    return s ? s->state->position : 0;
}

bool atari8_sapb_stream_length(const Atari8SapbStream *s, uint64_t *frames)
{
    if (!s || !frames || !s->state->decoder.machine.limit_output) return false;
    *frames=s->state->decoder.machine.output_limit;
    return true;
}

const Atari8SapbInfo *atari8_sapb_stream_info(const Atari8SapbStream *s)
{
    return s ? &s->state->decoder.info : NULL;
}

Atari8SapbResult atari8_sapb_stream_seek(Atari8SapbStream *s, uint64_t position)
{
    if (!s) return ATARI8_SAPB_BAD_FORMAT;
    uint64_t length;
    if (atari8_sapb_stream_length(s,&length) && position>length)
        return ATARI8_SAPB_BAD_FORMAT;
    StreamState *next;
    /* Choose the newest healthy state not beyond the target.
     * Reset always opens a fresh machine. Cached states are immutable. */
    const StreamState *best=NULL;
    if (position>0) {
        if (s->state->position<=position &&
            (s->state->terminal==ATARI8_SAPB_OK || s->state->terminal==ATARI8_SAPB_EOF))
            best=s->state;
        for (unsigned i=0;i<CHECKPOINT_COUNT;++i) {
            const StreamState *c=s->checkpoints[i];
            if (c && c->position<=position && (!best || c->position>best->position))
                best=c;
        }
    }
    Atari8SapbResult r=best ? clone_state(best,&next) : new_state(s,&next);
    if (r!=ATARI8_SAPB_OK) return r;
    uint64_t replayed=position-next->position;
    while (next->position<position) {
        uint64_t remaining=position-next->position;
        size_t n=remaining>65536u ? 65536u : (size_t)remaining;
        size_t got;
        r=consume(s,next,NULL,n,&got);
        if (r!=ATARI8_SAPB_OK) {
            free_state(next);
            return r;
        }
    }
    /* A fault reached during the last partially consumed interval
     * must not be hidden by a full discard. */
    if (next->terminal!=ATARI8_SAPB_OK && next->terminal!=ATARI8_SAPB_EOF) {
        r=next->terminal;
        free_state(next);
        return r;
    }
    free_state(s->state);
    s->state=next;
    s->last_seek_replayed=replayed;
    return ATARI8_SAPB_OK;
}

uint64_t atari8_sapb_stream_last_seek_replayed(const Atari8SapbStream *s)
{
    return s ? s->last_seek_replayed : 0;
}
