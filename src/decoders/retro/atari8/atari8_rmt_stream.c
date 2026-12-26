#include "atari8_rmt_stream.h"
#include <stdlib.h>
#include <string.h>

#define RMT_CHECKPOINT_COUNT 16u
#define RMT_CHECKPOINT_SECONDS 10u

struct Atari8RmtStream {
    Atari8RmtAllocator allocator;
    uint8_t *source;
    size_t size, start_line;
    uint32_t rate;
    bool ntsc;
    Atari8RmtPlayer player;
    Atari8RmtTuning tuning;
    bool has_tuning, skctl_init, init_frame;
    Atari8RmtWriteTiming timed_writes;
    uint16_t fastplay;
    Atari8RmtPlayer *checkpoints[RMT_CHECKPOINT_COUNT];
    uint64_t last_seek_replayed,seek_limit;
    uint64_t length;
    bool limited;
    bool control_limited;
    uint32_t control_loops;
    uint64_t control_max_ticks;
    Atari8RmtControlCycle control_cycle;
};

static Atari8RmtResult set_tick_limit(Atari8RmtStream *stream,
    uint64_t intro_ticks, uint64_t loop_ticks, uint32_t loop_count);

static void *default_alloc(void *user, size_t size) { (void)user; return malloc(size); }
static void default_free(void *user, void *ptr) { (void)user; free(ptr); }

/* Player snapshots contain only value state and pointers into source, which
 * remains immutable and owned by this stream for their entire lifetime. */
static void remember_player(Atari8RmtStream *stream, const Atari8RmtPlayer *player)
{
    uint64_t spacing=(uint64_t)stream->rate*RMT_CHECKPOINT_SECONDS;
    uint64_t position=player->frames;
    if (!position || position%spacing) return;
    size_t slot=(size_t)((position/spacing-1u)%RMT_CHECKPOINT_COUNT);
    if (!stream->checkpoints[slot]) {
        stream->checkpoints[slot]=stream->allocator.alloc(stream->allocator.user,sizeof(*stream->checkpoints[slot]));
        if (!stream->checkpoints[slot]) return;
    }
    *stream->checkpoints[slot]=*player;
}

static void remember(Atari8RmtStream *stream) { remember_player(stream,&stream->player); }

Atari8RmtResult atari8_rmt_stream_open(Atari8RmtStream **out,
    const uint8_t *data, size_t size, size_t start_line, uint32_t rate, bool ntsc)
{
    const Atari8RmtAllocator allocator={NULL,default_alloc,default_free};
    return atari8_rmt_stream_open_alloc(out,data,size,start_line,rate,ntsc,&allocator);
}

Atari8RmtResult atari8_rmt_stream_open_alloc(Atari8RmtStream **out,
    const uint8_t *data, size_t size, size_t start_line, uint32_t rate, bool ntsc,
    const Atari8RmtAllocator *allocator)
{
    Atari8RmtResult result;
    Atari8RmtStream *stream;
    if (!out) return ATARI8_RMT_BAD_FORMAT;
    *out=NULL;
    if (!data || !size || size>8u*1024u*1024u || !allocator || !allocator->alloc || !allocator->free)
        return ATARI8_RMT_BAD_FORMAT;
    size_t retained=size;
    if (size>=14u && data[13]==2u) {
        Atari8RmtV2Inspection inspection;
        Atari8RmtInfo info;
        /* Validate the complete original input before discarding anything:
         * a late PLR/TUN or malformed segment cannot become playable merely
         * because its bytes would otherwise be ignored by the replay path. */
        result=atari8_rmt_v2_inspect(data,size,&inspection);
        if (result!=ATARI8_RMT_OK) return result;
        result=atari8_rmt_parse(data,size,&info);
        if (result!=ATARI8_RMT_OK) return result;
        if (inspection.has_metadata)
            retained=(size_t)(inspection.extensions-data);
    }
    stream=allocator->alloc(allocator->user,sizeof(*stream));
    if (!stream) return ATARI8_RMT_RUNTIME;
    memset(stream,0,sizeof(*stream));
    stream->allocator=*allocator; stream->seek_limit=UINT64_MAX;
    stream->source=allocator->alloc(allocator->user,retained);
    if (!stream->source) { allocator->free(allocator->user,stream); return ATARI8_RMT_RUNTIME; }
    memcpy(stream->source,data,retained);
    stream->size=retained; stream->start_line=start_line; stream->rate=rate; stream->ntsc=ntsc;
    result=atari8_rmt_player_open(&stream->player,stream->source,retained,start_line,rate,ntsc);
    if (result!=ATARI8_RMT_OK) { atari8_rmt_stream_close(stream); return result; }
    *out=stream;
    return ATARI8_RMT_OK;
}

void atari8_rmt_stream_close(Atari8RmtStream *stream)
{
    if (stream) {
        Atari8RmtAllocator allocator=stream->allocator;
        for (unsigned i=0;i<RMT_CHECKPOINT_COUNT;++i)
            if (stream->checkpoints[i]) allocator.free(allocator.user,stream->checkpoints[i]);
        allocator.free(allocator.user,stream->source);
        allocator.free(allocator.user,stream);
    }
}

Atari8RmtResult atari8_rmt_stream_read(Atari8RmtStream *stream,
    int16_t (*output)[2], size_t capacity, size_t *produced)
{
    if (!produced) return ATARI8_RMT_BAD_FORMAT;
    *produced=0;
    if (!stream || (capacity && !output)) return ATARI8_RMT_BAD_FORMAT;
    while (*produced<capacity) {
        Atari8RmtResult result;
        if (stream->limited && stream->player.frames>=stream->length) return ATARI8_RMT_EOF;
        if (stream->player.frames==UINT64_MAX) return ATARI8_RMT_RUNTIME;
        result=atari8_rmt_player_next(&stream->player,output[*produced]);
        if (result!=ATARI8_RMT_OK) return result;
        ++*produced;
        remember(stream);
    }
    return ATARI8_RMT_OK;
}

uint64_t atari8_rmt_stream_tell(const Atari8RmtStream *stream)
{
    return stream ? stream->player.frames : 0;
}

const Atari8RmtInfo *atari8_rmt_stream_info(const Atari8RmtStream *stream)
{
    return stream ? &stream->player.song.info : NULL;
}

static void discard_checkpoints(Atari8RmtStream *stream)
{
    for (unsigned i=0;i<RMT_CHECKPOINT_COUNT;++i) {
        if (stream->checkpoints[i]) {
            stream->allocator.free(stream->allocator.user,stream->checkpoints[i]);
            stream->checkpoints[i]=NULL;
        }
    }
}

/* A repeatable divider startup using only POKEY register writes. These
 * clocks precede playback and do not advance the tracker or PCM phase. */
static void hold_skctl(Atari8Core *core)
{
    for (unsigned chip=0;chip<atari8_core_channels(core);++chip)
        atari8_core_write(core,(uint16_t)(0xd20fu+16u*chip),0);
    atari8_core_step(core,64);
    for (unsigned chip=0;chip<atari8_core_channels(core);++chip)
        atari8_core_write(core,(uint16_t)(0xd20fu+16u*chip),3);
}

static void apply_startup(const Atari8RmtStream *stream,Atari8Core *core)
{
    if (stream->skctl_init) hold_skctl(core);
    /* INIT occupies one video frame, independent of the PLAY interval.
     * PCM, tick counters and fractional scheduler phase stay at zero. */
    if (stream->init_frame) atari8_core_step(core,(stream->ntsc ? 262u : 312u)*114u);
}

Atari8RmtResult atari8_rmt_stream_set_startup(Atari8RmtStream *stream,bool skctl,bool frame)
{
    if (!stream || stream->player.frames || stream->player.remaining_cycles ||
        stream->player.register_only) return ATARI8_RMT_BAD_FORMAT;
    if (stream->skctl_init==skctl && stream->init_frame==frame) return ATARI8_RMT_OK;
    Atari8Core *core=&stream->player.core;
    atari8_core_reset(core,stream->ntsc,stream->player.song.info.channels==8u);
    stream->skctl_init=skctl;
    stream->init_frame=frame;
    apply_startup(stream,core);
    discard_checkpoints(stream);
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_stream_set_skctl_init(Atari8RmtStream *stream,bool enabled)
{
    return atari8_rmt_stream_set_startup(stream,enabled,stream && stream->init_frame);
}

Atari8RmtResult atari8_rmt_stream_set_tuning(Atari8RmtStream *stream,
                                               const Atari8RmtTuning *tuning)
{
    if (!stream || stream->player.frames || stream->player.remaining_cycles ||
        !stream->player.interval_cycles || stream->player.register_only ||
        !atari8_rmt_tuning_valid(tuning)) return ATARI8_RMT_BAD_FORMAT;
    if (stream->control_limited) {
        Atari8RmtPlayer initial;
        Atari8RmtControlCycle cycle;
        Atari8RmtResult r=atari8_rmt_player_open(&initial,stream->source,stream->size,
                                                  stream->start_line,stream->rate,stream->ntsc);
        if (r!=ATARI8_RMT_OK) return r;
        if (stream->fastplay && (r=atari8_rmt_player_set_fastplay(&initial,stream->fastplay))!=ATARI8_RMT_OK) return r;
        r=atari8_rmt_player_set_tuning(&initial,tuning);
        if (r!=ATARI8_RMT_OK) return r;
        r=atari8_rmt_player_control_cycle(&initial,stream->control_max_ticks,&cycle);
        if (r!=ATARI8_RMT_OK) return r;
        r=set_tick_limit(stream,cycle.intro_ticks,cycle.loop_ticks,stream->control_loops);
        if (r!=ATARI8_RMT_OK) return r;
        stream->control_cycle=cycle;
    }
    discard_checkpoints(stream);
    if (tuning) stream->tuning=*tuning;
    else memset(&stream->tuning,0,sizeof(stream->tuning));
    stream->has_tuning=tuning!=NULL;
    return atari8_rmt_player_set_tuning(&stream->player,stream->has_tuning ? &stream->tuning : NULL);
}

Atari8RmtResult atari8_rmt_stream_set_fastplay(Atari8RmtStream *stream, uint16_t scanlines)
{
    Atari8RmtResult r;
    if (!stream || stream->limited) return ATARI8_RMT_BAD_FORMAT;
    r=atari8_rmt_player_set_fastplay(&stream->player,scanlines);
    if (r!=ATARI8_RMT_OK) return r;
    discard_checkpoints(stream);
    stream->fastplay=scanlines;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_stream_set_timed_writes(Atari8RmtStream *stream, bool enabled)
{
    return atari8_rmt_stream_set_write_timing(stream,enabled ? RMT_WRITES_STAGGERED : RMT_WRITES_SIMULTANEOUS);
}

Atari8RmtResult atari8_rmt_stream_set_write_timing(Atari8RmtStream *stream, Atari8RmtWriteTiming timing)
{
    Atari8RmtResult result;
    if (!stream || stream->player.frames) return ATARI8_RMT_BAD_FORMAT;
    result=atari8_rmt_player_set_write_timing(&stream->player,timing);
    if (result!=ATARI8_RMT_OK) return result;
    discard_checkpoints(stream);
    stream->timed_writes=timing;
    return ATARI8_RMT_OK;
}

static Atari8RmtResult set_tick_limit(Atari8RmtStream *stream,
    uint64_t intro_ticks, uint64_t loop_ticks, uint32_t loop_count)
{
    uint64_t ticks,cycles,whole,remainder,frames;
    if (loop_count && loop_ticks>(UINT64_MAX-intro_ticks)/loop_count)
        return ATARI8_RMT_LIMIT;
    ticks=intro_ticks+loop_ticks*loop_count;
    if (ticks>UINT64_MAX/stream->player.interval_base) return ATARI8_RMT_LIMIT;
    cycles=ticks*stream->player.interval_base;
    uint64_t extra=(ticks/stream->player.interval_divisor)*stream->player.interval_remainder+
        (ticks%stream->player.interval_divisor)*stream->player.interval_remainder/stream->player.interval_divisor;
    if (cycles>UINT64_MAX-extra) return ATARI8_RMT_LIMIT;
    cycles+=extra;
    whole=cycles/stream->player.pcm.clock_units;
    remainder=cycles%stream->player.pcm.clock_units;
    if (whole>UINT64_MAX/stream->player.pcm.cycle_units) return ATARI8_RMT_LIMIT;
    frames=whole*stream->player.pcm.cycle_units;
    remainder=(remainder*stream->player.pcm.cycle_units)/stream->player.pcm.clock_units;
    if (frames>UINT64_MAX-remainder) return ATARI8_RMT_LIMIT;
    frames+=remainder;
    if (stream->player.frames>frames) return ATARI8_RMT_BAD_FORMAT;
    stream->length=frames;
    stream->limited=true;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_stream_set_cycle_limit(Atari8RmtStream *stream,
    uint32_t loop_count, uint64_t max_rows)
{
    Atari8RmtCycle cycle;
    Atari8RmtResult result;
    if (!stream) return ATARI8_RMT_BAD_FORMAT;
    result=atari8_rmt_analyze_cycle(&stream->player.song.info,stream->start_line,max_rows,&cycle);
    if (result!=ATARI8_RMT_OK) return result;
    result=set_tick_limit(stream,cycle.intro_ticks,cycle.loop_ticks,loop_count);
    if (result==ATARI8_RMT_OK) stream->control_limited=false;
    return result;
}

bool atari8_rmt_stream_try_reported_limit(Atari8RmtStream *stream)
{
    if (!stream || stream->ntsc || stream->fastplay || stream->player.frames ||
        !stream->limited || stream->control_limited) return false;
    const Atari8RmtInfo *info=&stream->player.song.info;
    Atari8RmtSongTime end;
    if (info->version!=1u || info->metadata_fastplay ||
        atari8_rmt_song_time(info,stream->start_line,&end)!=ATARI8_RMT_OK ||
        end.loops || !end.duration_ms ||
        (uint64_t)end.duration_ms*stream->rate/1000u>=stream->length) return false;

    /* The time tag rounds down to milliseconds. Recover the video-frame
     * boundary before testing individual PLAY calls, including both chips.
     * Sustained envelopes can remain audible after their reported end. */
    const uint64_t denominator=312u*114u*1000u;
    uint64_t video=((uint64_t)end.duration_ms*1773447u+denominator-1)/denominator;
    uint64_t start=video*info->engine_speed;
    uint64_t stop=start+100u*info->engine_speed;
    if (stop>120000u) return false; /* Bound work on the open path. */
    Atari8RmtPlayer check=stream->player;
    check.timed_writes=RMT_WRITES_SIMULTANEOUS;
    for (uint64_t tick=0;tick<stop;++tick) {
        if (atari8_rmt_player_register_tick(&check)!=ATARI8_RMT_OK) return false;
        if (tick<start) continue;
        for (unsigned ch=0;ch<info->channels;++ch)
            if (check.core.pokey[ch/4u].audc[ch%4u]&15u) return false;
    }
    return atari8_rmt_stream_set_duration(stream,end.duration_ms)==ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_stream_set_control_cycle_limit(Atari8RmtStream *stream,
    uint32_t loop_count, uint64_t max_ticks)
{
    Atari8RmtPlayer initial;
    Atari8RmtControlCycle cycle;
    Atari8RmtResult result;
    if (!stream) return ATARI8_RMT_BAD_FORMAT;
    result=atari8_rmt_player_open(&initial,stream->source,stream->size,
                                  stream->start_line,stream->rate,stream->ntsc);
    if (result!=ATARI8_RMT_OK) return result;
    if (stream->fastplay && (result=atari8_rmt_player_set_fastplay(&initial,stream->fastplay))!=ATARI8_RMT_OK) return result;
    if (stream->has_tuning) {
        result=atari8_rmt_player_set_tuning(&initial,&stream->tuning);
        if (result!=ATARI8_RMT_OK) return result;
    }
    result=atari8_rmt_player_control_cycle(&initial,max_ticks,&cycle);
    if (result!=ATARI8_RMT_OK) return result;
    result=set_tick_limit(stream,cycle.intro_ticks,cycle.loop_ticks,loop_count);
    if (result==ATARI8_RMT_OK) {
        stream->control_limited=true;
        stream->control_loops=loop_count;
        stream->control_max_ticks=max_ticks;
        stream->control_cycle=cycle;
    }
    return result;
}

void atari8_rmt_stream_clear_limit(Atari8RmtStream *stream)
{
    if (stream) { stream->limited=false; stream->control_limited=false; }
}

bool atari8_rmt_stream_length(const Atari8RmtStream *stream, uint64_t *frames)
{
    if (!stream || !frames || !stream->limited) return false;
    *frames=stream->length;
    return true;
}

bool atari8_rmt_stream_control_cycle(const Atari8RmtStream *stream, Atari8RmtControlCycle *cycle)
{
    if (!stream || !cycle || !stream->control_limited) return false;
    *cycle=stream->control_cycle;
    return true;
}

Atari8RmtResult atari8_rmt_stream_set_duration(Atari8RmtStream *stream, uint32_t milliseconds)
{
    if (!stream) return ATARI8_RMT_BAD_FORMAT;
    uint64_t frames=(uint64_t)milliseconds*stream->rate/1000u;
    if (stream->player.frames>frames) return ATARI8_RMT_BAD_FORMAT;
    stream->length=frames;
    stream->limited=true;
    stream->control_limited=false;
    return ATARI8_RMT_OK;
}

void atari8_rmt_stream_set_seek_limit(Atari8RmtStream *stream,uint64_t max_frames)
{
    if (stream) stream->seek_limit=max_frames;
}

uint64_t atari8_rmt_stream_last_seek_replayed(const Atari8RmtStream *stream)
{
    return stream ? stream->last_seek_replayed : 0;
}

Atari8RmtResult atari8_rmt_stream_seek(Atari8RmtStream *stream, uint64_t position)
{
    return atari8_rmt_stream_seek_interruptible(stream,position,NULL,NULL);
}

Atari8RmtResult atari8_rmt_stream_seek_interruptible(Atari8RmtStream *stream,
    uint64_t position, int (*cancel)(void *), void *user)
{
    Atari8RmtPlayer next;
    Atari8RmtResult result;
    int16_t frame[2];
    const Atari8RmtPlayer *best=NULL;
    uint64_t start, spacing, until_checkpoint;
    if (!stream) return ATARI8_RMT_BAD_FORMAT;
    if (stream->limited && position>stream->length) return ATARI8_RMT_BAD_FORMAT;
    if (position>stream->seek_limit) return ATARI8_RMT_LIMIT;
    /* Zero PCM frames does not imply a pristine player: short intervals
     * may have advanced ticks/chips before a later tick failed. */
    if (position>0 && position>=stream->player.frames) best=&stream->player;
    for (unsigned i=0;i<RMT_CHECKPOINT_COUNT;++i) {
        const Atari8RmtPlayer *candidate=stream->checkpoints[i];
        if (candidate && candidate->frames<=position &&
            (!best || candidate->frames>best->frames)) best=candidate;
    }
    if (best) next=*best;
    else {
        result=atari8_rmt_player_open(&next,stream->source,stream->size,
                                      stream->start_line,stream->rate,stream->ntsc);
        if (result!=ATARI8_RMT_OK) return result;
        if (stream->fastplay && (result=atari8_rmt_player_set_fastplay(&next,stream->fastplay))!=ATARI8_RMT_OK) return result;
        apply_startup(stream,&next.core);
        if (stream->timed_writes) {
            result=atari8_rmt_player_set_write_timing(&next,stream->timed_writes);
            if (result!=ATARI8_RMT_OK) return result;
        }
        if (stream->has_tuning) {
            result=atari8_rmt_player_set_tuning(&next,&stream->tuning);
            if (result!=ATARI8_RMT_OK) return result;
        }
    }
    start=next.frames;
    spacing=(uint64_t)stream->rate*RMT_CHECKPOINT_SECONDS;
    until_checkpoint=spacing-next.frames%spacing;
    while (next.frames<position) {
        if (cancel && !((next.frames-start)%1024u) && cancel(user))
            return ATARI8_RMT_LIMIT;
        result=atari8_rmt_player_next(&next,frame);
        if (result!=ATARI8_RMT_OK) return result;
        if (!--until_checkpoint) {
            remember_player(stream,&next);
            until_checkpoint=spacing;
        }
    }
    stream->player=next;
    stream->last_seek_replayed=position-start;
    remember(stream);
    return ATARI8_RMT_OK;
}
