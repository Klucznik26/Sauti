/* Wideband Single-bit Data. Interleaved channel bytes, oldest bit first
 * in the MSB. Header layout cross-checked against FFmpeg wsddec.c. */
#include "sauti_decoder_wsd.h"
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

/* Eight output periods of Blackman-windowed sinc. Tabulate each byte's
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

static void *open_wsd(const uint8_t *p, size_t n, SautiPcmInfo *info) {
    if (!info || !probe(p,n)) return NULL;
    size_t offset = p[8] < 16 ? 2048u : be32(p+24);
    unsigned ch = p[44] & 15;
    uint32_t rate = be32(p+36);
    if (ch > 2 || offset >= n || (n-offset)%ch) return NULL;
    unsigned hz = rate % 88200 == 0 ? 88200 : 96000;
    if (rate % hz || rate < hz*32 || rate > hz*256) return NULL;
    size_t step = rate / hz / 8;
    if ((step & (step-1)) || (n-offset)/ch < step) return NULL;
    size_t taps = step*8;
    Wsd *s = malloc(sizeof *s + taps * sizeof s->weights[0]);
    if (!s) return NULL;
    s->audio = p + offset;
    s->bytes_per_channel = (n-offset)/ch;
    s->channels = ch;
    s->step = step;
    s->taps = taps;
    s->pos = 0;
    filter_init(s);
    info->channels = ch;
    info->sample_rate = hz;
    info->total_frames = s->bytes_per_channel / step;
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
