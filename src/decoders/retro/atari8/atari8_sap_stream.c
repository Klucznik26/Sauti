#include "atari8_sap_stream.h"
#include <stdlib.h>
#include <string.h>

#define R_CHECKPOINT_COUNT 32u
#define R_CHECKPOINT_SECONDS 10u
#define MODE_CACHE_SLOTS 16u
#define MODE_CACHE_MAX_FILE (1024u*1024u)

typedef struct {
    uint8_t *data;
    size_t size;
    int song;
    uint32_t rate,max_ms;
    bool restart;
    unsigned timing_flags;
} ModeEntry;

struct Atari8SapModeCache {
    ModeEntry entries[MODE_CACHE_SLOTS];
    unsigned next;
};

Atari8SapModeCache *atari8_sap_mode_cache_create(void)
{
    return calloc(1,sizeof(Atari8SapModeCache));
}

void atari8_sap_mode_cache_close(Atari8SapModeCache *cache)
{
    if (cache) {
        for (unsigned i=0;i<MODE_CACHE_SLOTS;++i)
            free(cache->entries[i].data);
        free(cache);
    }
}

struct Atari8SapStream {
    Atari8SapAllocator allocator;
    Atari8SapStreamInfo info;
    Atari8SapbStream *exec;
    Atari8Sapr reg;
    uint8_t *source; /* R only; executable backend owns its input */
    bool repeat;
    uint64_t seek_limit;
    Atari8Sapr *r_checkpoints[R_CHECKPOINT_COUNT];
    uint64_t r_last_seek_replayed;
};

bool atari8_sap_stream_song_time(const Atari8SapStream *s,unsigned song,Atari8SapTime *time)
{
    if (!s || !time || song>=s->info.songs) return false;
    if (s->exec) *time=atari8_sapb_stream_info(s->exec)->time[song];
    else *time=s->info.time;
    return true;
}

static Atari8SapbResult map_r(Atari8SaprResult r)
{
    switch(r) {
    case ATARI8_SAPR_OK: return ATARI8_SAPB_OK;
    case ATARI8_SAPR_EOF: return ATARI8_SAPB_EOF;
    case ATARI8_SAPR_BAD_FORMAT: return ATARI8_SAPB_BAD_FORMAT;
    default: return ATARI8_SAPB_UNSUPPORTED;
    }
}

Atari8SapbResult atari8_sap_stream_open_model_alloc(Atari8SapStream **out,
    const uint8_t *data, size_t size, int song, uint32_t rate,
    bool declared_eof, bool frame_restart, unsigned timing_flags,
    const Atari8SapAllocator *allocator)
{
    if (!out) return ATARI8_SAPB_BAD_FORMAT;
    *out=NULL;
    if (!allocator || !allocator->alloc || !allocator->realloc || !allocator->free) return ATARI8_SAPB_BAD_FORMAT;
    if (!data || !size || size>64u*1024u*1024u)
        return ATARI8_SAPB_BAD_FORMAT;
    if (timing_flags&~(ATARI8_TIMING_SERVICE_STACK|ATARI8_STREAM_FIND_MAIN_LOOP)) return ATARI8_SAPB_UNSUPPORTED;
    Atari8SaprInfo ri;
    Atari8SaprResult rr=atari8_sapr_parse(data,size,&ri);
    Atari8SapStream *s=allocator->alloc(allocator->user,sizeof(*s));
    if (!s) return ATARI8_SAPB_NO_MEMORY;
    memset(s,0,sizeof(*s)); s->allocator=*allocator;
    Atari8SapbResult r;
    if (rr==ATARI8_SAPR_OK) {
        if (song < -1 || song > 0) r=ATARI8_SAPB_BAD_FORMAT;
        else if (frame_restart || timing_flags) r=ATARI8_SAPB_UNSUPPORTED;
        else {
            s->source=allocator->alloc(allocator->user,size);
            if (!s->source) r=ATARI8_SAPB_NO_MEMORY;
            else {
                memcpy(s->source,data,size);
                r=map_r(atari8_sapr_open(&s->reg,s->source,size,rate));
                if (r==ATARI8_SAPB_OK) {
                    s->info.type='R';
                    s->info.channels=ri.stereo ? 2u : 1u;
                    s->info.songs=1;
                    s->info.time=ri.time;
                    s->info.metadata=ri.metadata;
                }
            }
        }
    } else {
        r=atari8_sapb_stream_open_model_alloc(&s->exec,data,size,song,rate,declared_eof,frame_restart,timing_flags,allocator);
        if (r==ATARI8_SAPB_OK) {
            const Atari8SapbInfo *i=atari8_sapb_stream_info(s->exec);
            s->info.type=i->type;
            s->info.frame_restart=atari8_sapb_stream_frame_restart(s->exec);
            s->info.channels=i->stereo ? 2u : 1u;
            s->info.songs=i->songs;
            s->info.default_song=i->default_song;
            s->info.selected_song=song<0 ? i->default_song : (unsigned)song;
            s->info.time=i->time[s->info.selected_song];
            s->info.metadata=i->metadata;
        }
    }
    if (r!=ATARI8_SAPB_OK) {
        atari8_sap_stream_close(s);
        return r;
    }
    s->info.rate=rate;
    s->info.stack_service=(timing_flags&ATARI8_TIMING_SERVICE_STACK)!=0;
    s->seek_limit=(uint64_t)rate*ATARI8_SAP_STREAM_DEFAULT_SEEK_SECONDS;
    *out=s;
    return ATARI8_SAPB_OK;
}

Atari8SapbResult atari8_sap_stream_open_alloc(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,const Atari8SapAllocator *allocator)
{
    return atari8_sap_stream_open_model_alloc(out,data,size,song,rate,
        declared_eof,frame_restart,0,allocator);
}

static void *default_alloc(void *user,size_t size) { (void)user; return malloc(size); }
static void *default_realloc(void *user,void *ptr,size_t size) { (void)user; return realloc(ptr,size); }
static void default_free(void *user,void *ptr) { (void)user; free(ptr); }

Atari8SapbResult atari8_sap_stream_open(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,bool declared_eof,bool frame_restart)
{
    const Atari8SapAllocator a={NULL,default_alloc,default_realloc,default_free};
    return atari8_sap_stream_open_alloc(out,data,size,song,rate,declared_eof,frame_restart,&a);
}

Atari8SapbResult atari8_sap_stream_open_model(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    bool declared_eof,bool frame_restart,unsigned timing_flags)
{
    const Atari8SapAllocator a={NULL,default_alloc,default_realloc,default_free};
    return atari8_sap_stream_open_model_alloc(out,data,size,song,rate,
        declared_eof,frame_restart,timing_flags,&a);
}

Atari8SapbResult atari8_sap_stream_open_auto_alloc(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    uint32_t max_ms,bool *frame_restart,const Atari8SapAllocator *allocator)
{
    if (!out) return ATARI8_SAPB_BAD_FORMAT;
    *out=NULL;
    if (!frame_restart) return ATARI8_SAPB_BAD_FORMAT;
    *frame_restart=false;
    if (!data || !size || size>64u*1024u*1024u)
        return ATARI8_SAPB_BAD_FORMAT;
    if (!allocator || !allocator->alloc || !allocator->realloc || !allocator->free) return ATARI8_SAPB_BAD_FORMAT;
    Atari8SaprInfo ri;
    bool mode=false;
    unsigned flags=0;
    if (atari8_sapr_parse(data,size,&ri)!=ATARI8_SAPR_OK) {
        Atari8SapbResult r=atari8_sapb_select_model_alloc(data,size,song,rate,max_ms,&mode,&flags,allocator);
        if (r!=ATARI8_SAPB_OK) return r;
    }
    Atari8SapbResult r=atari8_sap_stream_open_model_alloc(out,data,size,song,rate,true,mode,flags,allocator);
    if (r==ATARI8_SAPB_OK) *frame_restart=mode;
    return r;
}

Atari8SapbResult atari8_sap_stream_open_auto(Atari8SapStream **out,
    const uint8_t *data,size_t size,int song,uint32_t rate,
    uint32_t max_ms,bool *frame_restart)
{
    const Atari8SapAllocator a={NULL,default_alloc,default_realloc,default_free};
    return atari8_sap_stream_open_auto_alloc(out,data,size,song,rate,max_ms,frame_restart,&a);
}

Atari8SapbResult atari8_sap_stream_open_cached(Atari8SapStream **out,
    Atari8SapModeCache *cache,const uint8_t *data,size_t size,int song,
    uint32_t rate,uint32_t max_ms,bool *frame_restart,bool *cache_hit)
{
    if (cache_hit) *cache_hit=false;
    if (!out) return ATARI8_SAPB_BAD_FORMAT;
    *out=NULL;
    if (!frame_restart) return ATARI8_SAPB_BAD_FORMAT;
    *frame_restart=false;
    if (!data || !size || size>64u*1024u*1024u)
        return ATARI8_SAPB_BAD_FORMAT;
    Atari8SaprInfo ri;
    if (!cache || size>MODE_CACHE_MAX_FILE ||
        atari8_sapr_parse(data,size,&ri)==ATARI8_SAPR_OK)
        return atari8_sap_stream_open_auto(out,data,size,song,rate,max_ms,frame_restart);
    for (unsigned i=0;i<MODE_CACHE_SLOTS;++i) {
        const ModeEntry *e=&cache->entries[i];
        if (e->data && e->size==size && e->song==song &&
            e->rate==rate && e->max_ms==max_ms && !memcmp(e->data,data,size)) {
            Atari8SapbResult r=atari8_sap_stream_open_model(out,data,size,song,rate,true,e->restart,e->timing_flags);
            if (r==ATARI8_SAPB_OK) {
                *frame_restart=e->restart;
                if (cache_hit) *cache_hit=true;
            }
            return r;
        }
    }
    Atari8SapbResult r=atari8_sap_stream_open_auto(out,data,size,song,rate,max_ms,frame_restart);
    if (r!=ATARI8_SAPB_OK) return r;
    /* Copy exact source bytes: no path, timestamp or hash collisions.
     * Cache allocation failure never makes successful playback fail. */
    uint8_t *copy=malloc(size);
    if (copy) {
        memcpy(copy,data,size);
        ModeEntry *e=&cache->entries[cache->next];
        free(e->data);
        *e=(ModeEntry){copy,size,song,rate,max_ms,*frame_restart,
            atari8_sap_stream_info(*out)->stack_service?ATARI8_TIMING_SERVICE_STACK:0};
        cache->next=(cache->next+1u)%MODE_CACHE_SLOTS;
    }
    return r;
}

void atari8_sap_stream_close(Atari8SapStream *s)
{
    if (s) {
        atari8_sapb_stream_close(s->exec);
        Atari8SapAllocator a=s->allocator;
        for (unsigned i=0;i<R_CHECKPOINT_COUNT;++i)
            if (s->r_checkpoints[i]) a.free(a.user,s->r_checkpoints[i]);
        if (s->source) a.free(a.user,s->source);
        a.free(a.user,s);
    }
}

const Atari8SapStreamInfo *atari8_sap_stream_info(const Atari8SapStream *s)
{
    return s ? &s->info : NULL;
}

bool atari8_sap_stream_length(const Atari8SapStream *s,uint64_t *frames)
{
    if (!s || !frames) return false;
    if (s->exec) return atari8_sapb_stream_length(s->exec,frames);
    *frames=atari8_sapr_length(&s->reg);
    return true;
}

uint64_t atari8_sap_stream_tell(const Atari8SapStream *s)
{
    if (!s) return 0;
    return s->exec ? atari8_sapb_stream_tell(s->exec) : atari8_sapr_tell(&s->reg);
}

void atari8_sap_stream_set_seek_limit(Atari8SapStream *s,uint64_t max_frames)
{
    if (s) s->seek_limit=max_frames;
}

/* The register-stream core and PCM integrator are value types.
 * The payload pointer borrows the immutable input owned by this stream.
 * Cache entries never outlive that input. */
static void remember_r(Atari8SapStream *s,const Atari8Sapr *state)
{
    uint64_t spacing=(uint64_t)s->info.rate*R_CHECKPOINT_SECONDS;
    if (!state->position || state->position%spacing ||
        state->terminal!=ATARI8_SAPR_OK) return;
    size_t slot=(size_t)((state->position/spacing-1u)%R_CHECKPOINT_COUNT);
    Atari8Sapr *c=s->r_checkpoints[slot];
    if (c && c->position==state->position) return;
    if (!c) {
        c=s->allocator.alloc(s->allocator.user,sizeof(*c));
        if (!c) return; /* optional acceleration */
        s->r_checkpoints[slot]=c;
    }
    *c=*state;
}

static Atari8SapbResult seek_r(Atari8SapStream *s,uint64_t position)
{
    Atari8Sapr next=s->reg;
    const Atari8Sapr *best=NULL;
    if (position>0) {
        if (next.position<=position && next.terminal==ATARI8_SAPR_OK)
            best=&s->reg;
        for (unsigned i=0;i<R_CHECKPOINT_COUNT;++i) {
            const Atari8Sapr *c=s->r_checkpoints[i];
            if (c && c->position<=position && (!best || c->position>best->position))
                best=c;
        }
    }
    if (best) next=*best;
    else {
        Atari8SaprResult r=atari8_sapr_seek(&next,0);
        if (r!=ATARI8_SAPR_OK) return map_r(r);
    }
    uint64_t replayed=position-next.position;
    uint64_t spacing=(uint64_t)s->info.rate*R_CHECKPOINT_SECONDS;
    while (next.position<position) {
        uint64_t step=spacing-next.position%spacing;
        uint64_t remaining=position-next.position;
        uint64_t target=next.position+(step<remaining?step:remaining);
        Atari8SaprResult r=atari8_sapr_seek(&next,target);
        if (r!=ATARI8_SAPR_OK) return map_r(r);
        remember_r(s,&next);
    }
    /* Preserve the low-level EOF validation even at an exact target. */
    Atari8SaprResult r=atari8_sapr_seek(&next,position);
    if (r!=ATARI8_SAPR_OK) return map_r(r);
    s->reg=next;
    s->r_last_seek_replayed=replayed;
    return ATARI8_SAPB_OK;
}

uint64_t atari8_sap_stream_last_seek_replayed(const Atari8SapStream *s)
{
    if (!s) return 0;
    return s->exec ? atari8_sapb_stream_last_seek_replayed(s->exec)
                   : s->r_last_seek_replayed;
}

Atari8SapbResult atari8_sap_stream_seek(Atari8SapStream *s,uint64_t position)
{
    if (!s) return ATARI8_SAPB_BAD_FORMAT;
    uint64_t length;
    if (atari8_sap_stream_length(s,&length) && position>length)
        return ATARI8_SAPB_BAD_FORMAT;
    if (position>s->seek_limit) return ATARI8_SAPB_LIMIT;
    return s->exec ? atari8_sapb_stream_seek(s->exec,position)
        : seek_r(s,position);
}

Atari8SapbResult atari8_sap_stream_reset(Atari8SapStream *s)
{
    return atari8_sap_stream_seek(s,0);
}

bool atari8_sap_stream_set_repeat(Atari8SapStream *s,bool repeat)
{
    if (!s) return false;
    uint64_t length;
    if (repeat && (!atari8_sap_stream_length(s,&length) || !length))
        return false;
    s->repeat=repeat;
    return true;
}

static Atari8SapbResult read_once(Atari8SapStream *s,
    int16_t (*out)[2],size_t capacity,size_t *produced)
{
    if (s->exec) return atari8_sapb_stream_read(s->exec,out,capacity,produced);
    *produced=0;
    while (*produced<capacity) {
        Atari8SaprResult r=atari8_sapr_next(&s->reg,out[*produced]);
        if (r!=ATARI8_SAPR_OK) return map_r(r);
        ++*produced;
        remember_r(s,&s->reg);
    }
    return ATARI8_SAPB_OK;
}

Atari8SapbResult atari8_sap_stream_read(Atari8SapStream *s,
    int16_t (*out)[2],size_t capacity,size_t *produced)
{
    if (!produced) return ATARI8_SAPB_BAD_FORMAT;
    *produced=0;
    if (!s || (!out && capacity) || capacity>SIZE_MAX/sizeof(*out))
        return ATARI8_SAPB_BAD_FORMAT;
    if (capacity>ATARI8_SAP_STREAM_MAX_READ_FRAMES) return ATARI8_SAPB_LIMIT;
    bool just_reset=false;
    unsigned restarts=0;
    while (*produced<capacity) {
        size_t got;
        Atari8SapbResult r=read_once(s,out+*produced,capacity-*produced,&got);
        *produced+=got;
        if (r!=ATARI8_SAPB_EOF || !s->repeat) return r;
        if (!got && just_reset) return ATARI8_SAPB_RUNTIME;
        if (restarts>=ATARI8_SAP_STREAM_MAX_RESTARTS) return ATARI8_SAPB_LIMIT;
        ++restarts;
        r=atari8_sap_stream_reset(s);
        if (r!=ATARI8_SAPB_OK) return r;
        just_reset=true;
    }
    return ATARI8_SAPB_OK;
}
