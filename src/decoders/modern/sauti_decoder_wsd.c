/* Wideband Single-bit Data. Interleaved channel bytes, oldest bit first
 * in the MSB. Header layout cross-checked against FFmpeg wsddec.c. */
#include "sauti_decoder_wsd.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *audio;
    size_t bytes_per_channel, pos, step, taps;
    unsigned channels;
    float weights[][256];
} Wsd;

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
}

static int probe(const uint8_t *p, size_t n) {
    if (!p || n < 45 || memcmp(p, "1bit", 4)) return 0;
    unsigned ch = p[44] & 15;
    return ch && be32(p+36) && (p[8] < 16 ||
        (be32(p+20) >= 128 && be32(p+24) >= 128));
}

enum { WSD_HALF = 12 };

/* Twenty-four output periods of Blackman-windowed sinc. Tabulate each byte's
 * contribution so seeking needs no filter warmup or mutable history. */
static void filter_init(Wsd *s) {
    const double pi = 3.141592653589793;
    double sum = 0;
    for (size_t j = 0; j < s->taps; j++) {
        double coeff[8];
        for (unsigned b = 0; b < 8; b++) {
            double x = j*8 + b + 0.5 - s->taps*4;
            double phase = pi*x/(s->taps*4);
            double window = 0.42 + 0.5*cos(phase) + 0.08*cos(2*phase);
            coeff[b] = window*sin(0.75*pi*x/(8*s->step))/(pi*x);
            sum += coeff[b];
        }
        for (unsigned v = 0; v < 256; v++) {
            double value = 0;
            for (unsigned b = 0; b < 8; b++)
                value += (v & (128u >> b)) ? coeff[b] : -coeff[b];
            s->weights[j][v] = (float)value;
        }
    }
    for (size_t j = 0; j < s->taps; j++)
        for (unsigned v = 0; v < 256; v++) s->weights[j][v] /= sum;
}

static Wsd *make_filter(const uint8_t *p, SautiPcmInfo *info, const maktabasauti_host_t *h) {
    unsigned ch = p[44] & 15;
    uint32_t rate = be32(p+36);
    if (ch > 2) return NULL;
    unsigned hz = rate % 88200 == 0 ? 88200 : 96000;
    if (rate % hz || rate < hz*32 || rate > hz*256) return NULL;
    size_t step = rate / hz / 8;
    if ((step & (step-1))) return NULL;
    size_t taps = step*2*WSD_HALF;
    size_t size = sizeof(Wsd) + taps * sizeof(float[256]);
    Wsd *s = h ? h->alloc(h->user, size) : malloc(size);
    if (!s) return NULL;
    s->channels = ch;
    s->step = step;
    s->taps = taps;
    s->pos = 0;
    filter_init(s);
    info->channels = ch;
    info->sample_rate = hz;
    return s;
}

static void *open_wsd(const uint8_t *p, size_t n, SautiPcmInfo *info) {
    if (!info || !probe(p,n)) return NULL;
    size_t offset = p[8] < 16 ? 2048u : be32(p+24);
    unsigned ch = p[44] & 15;
    if (offset >= n || (n-offset)%ch) return NULL;
    Wsd *s = make_filter(p, info, NULL);
    if (!s || (n-offset)/ch < s->step) { free(s); return NULL; }
    s->audio = p + offset;
    s->bytes_per_channel = (n-offset)/ch;

    info->total_frames = s->bytes_per_channel / s->step;
    return s;
}

static size_t read_wsd(void *state, float *out, size_t frames) {
    Wsd *s = state;
    if (!s || !out) return 0;
    size_t left = s->bytes_per_channel / s->step - s->pos;
    if (frames > left) frames = left;
    for (size_t i = 0; i < frames; i++, s->pos++) {
        size_t center = s->pos*s->step + s->step/2;
        size_t half = s->taps/2;
        size_t first = center < half ? half-center : 0;
        size_t end = s->bytes_per_channel-center;
        if (end > half) end = half;
        double pcm[2] = {0,0};
        for (size_t j = first; j < half+end; j++) {
            const uint8_t *src = s->audio + (center+j-half)*s->channels;
            for (unsigned c = 0; c < s->channels; c++)
                pcm[c] += s->weights[j][src[c]];
        }
        for (unsigned c = 0; c < s->channels; c++) *out++ = (float)pcm[c];
    }
    return frames;
}

static int seek_wsd(void *state, uint64_t frame) {
    Wsd *s = state;
    if (!s || frame > s->bytes_per_channel/s->step) return 0;
    s->pos = (size_t)frame;
    return 1;
}

const SautiDecoderOps sauti_decoder_wsd_ops = {
    "wsd", probe, open_wsd, read_wsd, seek_wsd, free
};

/* Retain both halves of the FIR across buffer boundaries. */
typedef struct {
    const maktabasauti_host_t *h;
    maktabasauti_reader_t *rd;
    Wsd *filter;
    uint64_t base, total, position, skip;
    size_t have, stride;
    int eof, seekable;
    uint8_t buf[8192];
} WsdStream;

static int32_t MAKTABASAUTI_CALL wprobe(const maktabasauti_codec_t *self,
        const uint8_t *p, size_t n, const char *hint) {
    (void)self;
    (void)hint;
    return probe(p,n) ? 95 : 0;
}

static void MAKTABASAUTI_CALL wclose(void *state) {
    WsdStream *w = state;
    w->h->free(w->h->user, w->filter);
    w->h->free(w->h->user, w);
}

static maktabasauti_result_t MAKTABASAUTI_CALL wopen(const maktabasauti_codec_t *self,
        const maktabasauti_host_t *h, maktabasauti_reader_t *rd,
        maktabasauti_stream_info_t *info, void **state) {
    uint8_t header[45];
    size_t used = 0;
    SautiPcmInfo pcm = {0};
    (void)self;
    *state = NULL;
    while (used < sizeof header) {
        int64_t n = h->read(h->user, rd, header+used, sizeof header-used);
        if (n < 0) return (maktabasauti_result_t)n;
        if (!n) return MAKTABASAUTI_E_TRUNCATED;
        used += (size_t)n;
    }
    if (!probe(header,used)) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    WsdStream *w = h->alloc(h->user,sizeof *w);
    if (!w) return MAKTABASAUTI_E_NO_MEMORY;
    memset(w,0,sizeof *w);
    w->h = h;
    w->rd = rd;
    w->filter = make_filter(header,&pcm,h);
    if (!w->filter) {
        h->free(h->user,w);
        return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    }
    w->base = header[8] < 16 ? 2048u : be32(header+24);
    w->skip = w->base-used;
    w->stride = pcm.channels*w->filter->step;
    w->seekable = h->seek && h->input_flags && (h->input_flags(h->user,rd)&MAKTABASAUTI_INPUT_SEEKABLE);
    int64_t length = h->size ? h->size(h->user,rd) : -1;
    w->total = MAKTABASAUTI_UNKNOWN_LENGTH;
    if (length >= 0) {
        if ((uint64_t)length < w->base+w->stride || ((uint64_t)length-w->base)%pcm.channels) {
            wclose(w);
            return MAKTABASAUTI_E_TRUNCATED;
        }
        w->total = ((uint64_t)length-w->base)/w->stride;
    }
    memset(info,0,sizeof *info);
    info->struct_size = sizeof *info;
    info->channels = pcm.channels;
    info->sample_rate = pcm.sample_rate;
    info->channel_mask = pcm.channels == 1 ? MAKTABASAUTI_LAYOUT_MONO : MAKTABASAUTI_LAYOUT_STEREO;
    info->native_format = MAKTABASAUTI_FORMAT_F32;
    info->total_frames = w->total;
    info->flags = w->seekable ? MAKTABASAUTI_STREAM_SEEKABLE : 0;
    strcpy(info->codec_name,"dsd");
    strcpy(info->container_name,"wsd");
    *state = w;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL wread(void *state, void *dst, size_t n, size_t *got) {
    WsdStream *w = state;
    Wsd *s = w->filter;
    *got = 0;
    if (!n) return MAKTABASAUTI_OK;
    if (w->position == w->total) return MAKTABASAUTI_EOF;
    /* Extended headers may contain large metadata areas. Seek directly
     * when possible, keeping sequential discard for forward-only readers. */
    if (w->skip && w->seekable) {
        int64_t result = w->h->seek(w->h->user,w->rd,(int64_t)w->base,0);
        if (result < 0) return (maktabasauti_result_t)result;
        w->skip = 0;
    }
    while (w->skip) {
        size_t want = w->skip < sizeof w->buf ? (size_t)w->skip : sizeof w->buf;
        int64_t k = w->h->read(w->h->user,w->rd,w->buf,want);
        if (k < 0) return (maktabasauti_result_t)k;
        if (!k) return MAKTABASAUTI_E_TRUNCATED;
        w->skip -= (size_t)k;
    }
    if (s->pos > WSD_HALF) {
        size_t drop = (s->pos-WSD_HALF)*w->stride;
        w->have -= drop;
        memmove(w->buf,w->buf+drop,w->have);
        s->pos = WSD_HALF;
    }
    while (!w->eof && w->have < (s->pos+WSD_HALF+1)*w->stride) {
        int64_t k = w->h->read(w->h->user,w->rd,w->buf+w->have,sizeof w->buf-w->have);
        if (k < 0) return (maktabasauti_result_t)k;
        if (!k) w->eof = 1;
        w->have += (size_t)k;
    }
    /* A seek on an input of unknown length may land beyond the last
     * complete frame, even when the host accepts the byte offset. */
    size_t buffered = w->have / w->stride;
    if (buffered < s->pos) return MAKTABASAUTI_E_TRUNCATED;
    size_t available = buffered - s->pos;
    if (!available) {
        if (w->have % w->stride || !w->position || w->total != MAKTABASAUTI_UNKNOWN_LENGTH)
            return MAKTABASAUTI_E_TRUNCATED;
        return MAKTABASAUTI_EOF;
    }
    if (!w->eof) available -= WSD_HALF;
    s->audio = w->buf;
    s->bytes_per_channel = w->have/s->channels;
    *got = read_wsd(s,dst,n < available ? n : available);
    w->position += *got;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL wseek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    WsdStream *w = state;
    uint64_t start = frame > WSD_HALF ? frame-WSD_HALF : 0;
    (void)flags;
    if (!w->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (frame > w->total || start > (INT64_MAX-w->base)/w->stride) return MAKTABASAUTI_E_OUT_OF_RANGE;
    int64_t r = w->h->seek(w->h->user,w->rd,(int64_t)(w->base+start*w->stride),0);
    if (r < 0) return (maktabasauti_result_t)r;
    w->position = frame;
    w->skip = w->have = w->eof = 0;
    w->filter->pos = (size_t)(frame-start);
    if (actual) *actual = frame;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL wreset(void *state) {
    return wseek(state,0,0,NULL);
}

const maktabasauti_codec_t maktabasauti_wsd_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "wsd", "Wideband Single-bit Data", "maktabasauti_wsd",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    wprobe, wopen, wread, wseek, wreset, NULL, NULL, NULL, NULL, wclose, { NULL }, { NULL }
};
