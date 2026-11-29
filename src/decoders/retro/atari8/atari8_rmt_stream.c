#include "atari8_rmt_stream.h"
#include <stdlib.h>
#include <string.h>

#define RMT_CHECKPOINT_COUNT 16u
#define RMT_CHECKPOINT_SECONDS 10u

struct Atari8RmtStream {
    uint8_t *source;
    size_t size, start_line;
    uint32_t rate;
    bool ntsc;
    Atari8RmtPlayer player;
    Atari8RmtPlayer *checkpoints[RMT_CHECKPOINT_COUNT];
    uint64_t last_seek_replayed;
};

/* Player snapshots contain only value state and pointers into source, which
 * remains immutable and owned by this stream for their entire lifetime. */
static void remember(Atari8RmtStream *stream)
{
    uint64_t spacing=(uint64_t)stream->rate*RMT_CHECKPOINT_SECONDS;
    uint64_t position=stream->player.frames;
    if (!position || position%spacing) return;
    size_t slot=(size_t)((position/spacing-1u)%RMT_CHECKPOINT_COUNT);
    if (!stream->checkpoints[slot]) {
        stream->checkpoints[slot]=malloc(sizeof(*stream->checkpoints[slot]));
        if (!stream->checkpoints[slot]) return;
    }
    *stream->checkpoints[slot]=stream->player;
}

Atari8RmtResult atari8_rmt_stream_open(Atari8RmtStream **out,
    const uint8_t *data, size_t size, size_t start_line, uint32_t rate, bool ntsc)
{
    Atari8RmtResult result;
    Atari8RmtStream *stream;
    if (!out) return ATARI8_RMT_BAD_FORMAT;
    *out=NULL;
    if (!data || !size || size>8u*1024u*1024u) return ATARI8_RMT_BAD_FORMAT;
    stream=calloc(1,sizeof(*stream));
    if (!stream) return ATARI8_RMT_RUNTIME;
    stream->source=malloc(size);
    if (!stream->source) { free(stream); return ATARI8_RMT_RUNTIME; }
    memcpy(stream->source,data,size);
    stream->size=size; stream->start_line=start_line; stream->rate=rate; stream->ntsc=ntsc;
    result=atari8_rmt_player_open(&stream->player,stream->source,size,start_line,rate,ntsc);
    if (result!=ATARI8_RMT_OK) { atari8_rmt_stream_close(stream); return result; }
    *out=stream;
    return ATARI8_RMT_OK;
}

void atari8_rmt_stream_close(Atari8RmtStream *stream)
{
    if (stream) {
        for (unsigned i=0;i<RMT_CHECKPOINT_COUNT;++i) free(stream->checkpoints[i]);
        free(stream->source); free(stream);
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

uint64_t atari8_rmt_stream_last_seek_replayed(const Atari8RmtStream *stream)
{
    return stream ? stream->last_seek_replayed : 0;
}

Atari8RmtResult atari8_rmt_stream_seek(Atari8RmtStream *stream, uint64_t position)
{
    Atari8RmtPlayer next;
    Atari8RmtResult result;
    int16_t frame[2];
    const Atari8RmtPlayer *best=NULL;
    uint64_t start;
    if (!stream) return ATARI8_RMT_BAD_FORMAT;
    if (position>=stream->player.frames) best=&stream->player;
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
    }
    start=next.frames;
    while (next.frames<position) {
        result=atari8_rmt_player_next(&next,frame);
        if (result!=ATARI8_RMT_OK) return result;
    }
    stream->player=next;
    stream->last_seek_replayed=position-start;
    remember(stream);
    return ATARI8_RMT_OK;
}
