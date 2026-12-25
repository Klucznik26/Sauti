/* Native FLAC memory reader. Only the current frame is expanded. */
#include "sauti_decoder_flac.h"
#include "flac/frame.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    SautiFlacFormat fmt;
    const uint8_t *data;
    size_t size, first, offset;
    uint64_t position;
    unsigned index, count;
    int64_t planes[];
} MemoryFlac;

static int flac_probe(const uint8_t *p, size_t n) {
    return p && n >= 4 && !memcmp(p,"fLaC",4);
}

static void *flac_open(const uint8_t *p, size_t n, SautiPcmInfo *info) {
    if (!info || !flac_probe(p,n) || n < 42 || (p[4]&127) || p[5] || p[6] || p[7] != 34)
        return NULL;
    unsigned min = p[8]*256u+p[9], max = p[10]*256u+p[11];
    unsigned rate = p[18]*4096u+p[19]*16u+(p[20]>>4);
    unsigned channels = ((p[20]>>1)&7)+1, depth = (p[20]&1)*16+(p[21]>>4)+1;
    uint64_t total = p[21]&15;
    for (unsigned i = 22; i < 26; i++) total = total*256+p[i];
    if (min < 16 || max < min || !rate || rate > 1048575 || depth < 4 || channels > 2)
        return NULL;
    size_t off = 42;
    int last = p[4]&128;
    while (!last) {
        if (n-off < 4 || !(p[off]&127) || (p[off]&127) == 127) return NULL;
        last = p[off]&128;
        unsigned length = p[off+1]*65536u+p[off+2]*256u+p[off+3];
        off += 4;
        if (length > n-off) return NULL;
        off += length;
    }
    if (n-off < 2 || p[off] != 255 || (p[off+1]&254) != 248) return NULL;
    MemoryFlac *s = calloc(1,sizeof *s + max*channels*sizeof(int64_t));
    if (!s) return NULL;
    s->data = p;
    s->size = n;
    s->first = s->offset = off;
    s->fmt = (SautiFlacFormat){rate,channels,depth,max,total};
    info->channels = channels;
    info->sample_rate = rate;
    info->total_frames = total;
    return s;
}

static int next_frame(MemoryFlac *s) {
    SautiFlacFrame frame;
    if (s->offset == s->size || (s->fmt.total && s->position >= s->fmt.total)) return 0;
    if (sauti_flac_frame(s->data+s->offset,s->size-s->offset,&s->fmt,s->planes,&frame))
        return 0;
    if (s->fmt.total && frame.count > s->fmt.total-s->position) return 0;
    s->offset += frame.bytes;
    s->index = 0;
    s->count = frame.count;
    return 1;
}

static size_t flac_read(void *ctx, float *out, size_t frames) {
    MemoryFlac *s = ctx;
    size_t done = 0;
    if (!s || !out) return 0;
    float scale = 1.0f / (UINT32_C(1) << (s->fmt.depth-1));
    while (done < frames) {
        if (s->index == s->count && !next_frame(s)) break;
        unsigned n = s->count-s->index;
        if (n > frames-done) n = (unsigned)(frames-done);
        for (unsigned i = 0; i < n; i++)
            for (unsigned c = 0; c < s->fmt.channels; c++)
                *out++ = (float)s->planes[c*s->fmt.max_block+s->index+i]*scale;
        s->position += n;
        s->index += n;
        done += n;
    }
    return done;
}

static int flac_seek(void *ctx, uint64_t frame) {
    MemoryFlac *s = ctx;
    if (!s || (s->fmt.total && frame > s->fmt.total)) return 0;
    if (frame < s->position) {
        s->offset = s->first;
        s->index = s->count = 0;
        s->position = 0;
    }
    while (s->position < frame) {
        if (s->index == s->count && !next_frame(s)) return 0;
        unsigned n = s->count-s->index;
        if (n > frame-s->position) n = (unsigned)(frame-s->position);
        s->index += n;
        s->position += n;
    }
    return 1;
}

const SautiDecoderOps sauti_decoder_flac_ops = {
    "flac",flac_probe,flac_open,flac_read,flac_seek,free
};
