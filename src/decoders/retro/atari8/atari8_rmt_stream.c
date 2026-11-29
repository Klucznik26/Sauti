#include "atari8_rmt_stream.h"
#include <stdlib.h>
#include <string.h>

struct Atari8RmtStream {
    uint8_t *source;
    size_t size, start_line;
    uint32_t rate;
    bool ntsc;
    Atari8RmtPlayer player;
};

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
    if (stream) { free(stream->source); free(stream); }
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

Atari8RmtResult atari8_rmt_stream_seek(Atari8RmtStream *stream, uint64_t position)
{
    Atari8RmtPlayer next;
    Atari8RmtResult result;
    int16_t frame[2];
    if (!stream) return ATARI8_RMT_BAD_FORMAT;
    if (position>=stream->player.frames) next=stream->player;
    else {
        result=atari8_rmt_player_open(&next,stream->source,stream->size,
                                      stream->start_line,stream->rate,stream->ntsc);
        if (result!=ATARI8_RMT_OK) return result;
    }
    while (next.frames<position) {
        result=atari8_rmt_player_next(&next,frame);
        if (result!=ATARI8_RMT_OK) return result;
    }
    stream->player=next;
    return ATARI8_RMT_OK;
}
