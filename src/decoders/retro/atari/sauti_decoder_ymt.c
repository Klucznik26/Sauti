/* MIX1 / YMT1 / YMT2 decoder (see include/sauti_decoder_ymt.h and docs/YM_MIX1_YMT.md).  Portable C only: the hot loops are plain sample-and-hold reads, so there is no NASM kernel.
 * All arithmetic is integer; no floating point except the final scaling of an exact 16-bit integer mix.  Every size taken from the file is checked against the bytes actually present. */
#include "sauti_decoder_ymt.h"
#include <stdlib.h>
#include <string.h>

#define YMT_RATE 44100u
#define YMT_MAX_BLOCKS 1048576u
#define YMT_MAX_VOICES 16u
#define YMT_MAX_RATE 1000u
#define YMT_MAX_DRUMS 1024u
#define YMT_MAX_EVENTS 67108864ull        /* frames * voices */
#define YMT_MAX_FRAMES_OUT (1ull << 30)    /* ~6.7 hours at 44.1 kHz; also bounds the work done when a file is opened */

enum { K_MIX = 1, K_YMT1, K_YMT2 };

typedef struct { uint64_t start_frame; uint32_t frac_in; } MixBlock;   /* output frame at which the block starts and the fractional sample position it enters with */
typedef struct { const uint8_t *data; uint32_t size, rep; } Drum;
typedef struct { const uint8_t *drum; uint32_t size, rep, freq, vol; uint64_t pos; int running, loop; } Voice;

typedef struct {
    int kind;
    const uint8_t *data;
    size_t length;
    const char *text[3];
    uint64_t total, pos;                              /* output frames: total and next to deliver */
    /* MIX1 */
    uint32_t nblocks, signed_samples, sample_size;
    const uint8_t *samples, *table;
    uint32_t *play;                                   /* indexes of playable blocks */
    uint32_t nplay;
    MixBlock *mb;                                     /* parallel to play[] */
    int compat;                                       /* 1 = reproduce ST-Sound's truncated fixed-point steps (12-bit for MIX1, 16-bit for YMT) and integer samples-per-frame */
    int hold;                                         /* 1 = sample-and-hold, 0 = linear interpolation (default, as in ST-Sound's quality mode) */
    uint32_t cb, crep, cfrac;                         /* current playable block, repeat index and entry fraction of that repeat */
    uint64_t ck;                                      /* sample position within the repeat, in output frames */
    /* YMT */
    uint32_t nvoices, rate, nframes, ndrums, flags, shift, interleaved;
    Drum *drums;
    const uint8_t *events;
    Voice voice[YMT_MAX_VOICES];
    uint32_t frame;                                   /* current tracker frame */
    uint64_t frame_end;                               /* first output frame of the NEXT tracker frame */
    int frame_loaded;
} Ymt;

static uint32_t be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

static int sig(const uint8_t *h, size_t n, const char *id) { return n >= 12u && !memcmp(h, id, 4) && !memcmp(h + 4, "LeOnArD!", 8); }
static int probe(const uint8_t *h, size_t n) { return h && (sig(h, n, "MIX1") || sig(h, n, "YMT1") || sig(h, n, "YMT2")); }

/* Three NUL-terminated strings starting at *at; 0 when one does not terminate inside the data. */
static int read_text(Ymt *s, size_t *at) {
    for (unsigned i = 0u; i < 3u; i++) {
        size_t k = *at;
        while (k < s->length && s->data[k]) k++;
        if (k >= s->length) return 0;
        s->text[i] = (const char *)s->data + *at;
        *at = k + 1u;
    }
    return 1;
}

/* ---------------- MIX1 ---------------- */
static uint64_t block_step(const Ymt *s, uint32_t b) {
    uint64_t f = be16(s->table + 12u * b + 10u);
    return s->compat ? ((f << 12) / YMT_RATE) << 20 : (f << 32) / YMT_RATE;        /* compat: Q12 step truncated, as ST-Sound does */
}
static uint32_t block_len(const Ymt *s, uint32_t b) { return be32(s->table + 12u * b + 4u); }
/* A block with repeat count 0 still plays once (ST-Sound decrements after the first pass); there is no upper clamp in playback (the clamp to 32 applies only to its duration estimate). */
static uint32_t block_reps(const Ymt *s, uint32_t b) { uint32_t r = be16(s->table + 12u * b + 8u); return r ? r : 1u; }
/* Output frames of one repeat entered with fraction f: smallest n with f + n*step >= len<<32. */
static uint64_t repeat_frames(uint64_t len, uint64_t step, uint32_t f) {
    uint64_t need = (len << 32) - f;
    return (need + step - 1u) / step;
}

static int mix_prepare(Ymt *s, size_t at) {
    uint64_t frame = 0u;
    uint32_t frac = 0u;
    s->play = (uint32_t *)malloc((size_t)s->nblocks * sizeof *s->play);
    s->mb = (MixBlock *)malloc((size_t)s->nblocks * sizeof *s->mb);
    if (!s->play || !s->mb) return 0;
    (void)at;
    for (uint32_t b = 0u; b < s->nblocks; b++) {
        uint32_t len = block_len(s, b), reps = block_reps(s, b);
        uint64_t st = be32(s->table + 12u * b);
        if (st + len > s->sample_size) return 0;                                  /* block outside the sample data: corrupt file */
        if (!len) continue;                                                       /* nothing to play */
        if (!be16(s->table + 12u * b + 10u) || !block_step(s, b)) return 0;      /* playable block with zero rate */
        s->play[s->nplay] = b;
        s->mb[s->nplay].start_frame = frame;
        s->mb[s->nplay].frac_in = frac;
        s->nplay++;
        for (uint32_t r = 0u; r < reps; r++) {
            uint64_t n = repeat_frames(len, block_step(s, b), frac);
            uint64_t end = ((uint64_t)frac + n * block_step(s, b));
            frame += n;
            frac = (uint32_t)(end & 0xFFFFFFFFull);                               /* the integer part is dropped, the fraction carries over */
            if (frame > YMT_MAX_FRAMES_OUT) return 0;
        }
    }
    if (!s->nplay) return 0;
    s->total = frame;
    return frame > 0u;
}

static void mix_reset_to(Ymt *s, uint64_t target) {
    uint32_t lo = 0u, hi = s->nplay;
    while (hi - lo > 1u) { uint32_t mid = (lo + hi) / 2u; if (s->mb[mid].start_frame <= target) lo = mid; else hi = mid; }
    s->cb = lo;
    s->crep = 0u;
    s->cfrac = s->mb[lo].frac_in;
    s->ck = 0u;
    {   uint32_t b = s->play[lo];
        uint64_t at = s->mb[lo].start_frame, step = block_step(s, b), len = block_len(s, b);
        for (;;) {
            uint64_t n = repeat_frames(len, step, s->cfrac);
            if (target < at + n || s->crep + 1u >= block_reps(s, b)) { s->ck = target > at ? target - at : 0u; break; }
            s->cfrac = (uint32_t)(((uint64_t)s->cfrac + n * step) & 0xFFFFFFFFull);
            at += n;
            s->crep++;
        }
    }
    s->pos = target;
}

static size_t mix_read(Ymt *s, float *out, size_t frames) {
    size_t done = 0u;
    while (done < frames && s->pos < s->total) {
        uint32_t b = s->play[s->cb];
        uint64_t step = block_step(s, b), len = block_len(s, b), n = repeat_frames(len, step, s->cfrac);
        const uint8_t *smp = s->samples + be32(s->table + 12u * b);
        if (s->ck >= n) {                                                         /* next repeat or block */
            s->cfrac = (uint32_t)(((uint64_t)s->cfrac + n * step) & 0xFFFFFFFFull);
            s->ck = 0u;
            if (++s->crep >= block_reps(s, b)) { s->crep = 0u; s->cb++; if (s->cb >= s->nplay) break; }
            continue;
        }
        while (done < frames && s->ck < n) {
            uint64_t at = (uint64_t)s->cfrac + s->ck * step, idx = at >> 32;
            int a = idx < len ? (int)(int8_t)(smp[idx] ^ (s->signed_samples ? 0u : 0x80u)) * 256 : 0;      /* unsigned data -> signed, then 8 -> 16 bit */
            if (!s->hold && idx + 1u < len) {                                                                /* linear between neighbours; the last sample of a block has none */
                int b = (int)(int8_t)(smp[idx + 1u] ^ (s->signed_samples ? 0u : 0x80u)) * 256;
                a += ((b - a) * (int)((at >> 20) & 0xFFFu)) >> 12;
            }
            out[done++] = (float)a / 32768.0f;
            s->ck++; s->pos++;
        }
    }
    return done;
}

/* ---------------- YMT ---------------- */
static const uint8_t *ev(const Ymt *s, uint32_t frame, uint32_t voice, uint32_t byte) {
    size_t plane = (size_t)voice * 4u + byte;
    return s->events + (s->interleaved ? plane * s->nframes + frame : ((size_t)frame * s->nvoices + voice) * 4u + byte);
}
static void ymt_load_frame(Ymt *s) {
    for (uint32_t v = 0u; v < s->nvoices; v++) {
        Voice *vo = &s->voice[v];
        uint32_t note = *ev(s, s->frame, v, 0u), vol = *ev(s, s->frame, v, 1u);
        uint32_t freq = ((uint32_t)*ev(s, s->frame, v, 2u) << 8) | *ev(s, s->frame, v, 3u);
        if (!freq) { vo->running = 0; vo->freq = 0u; continue; }
        vo->freq = freq; vo->vol = vol & 63u; vo->loop = (vol & 0x40u) != 0u;
        if (note != 0xFFu && note < s->ndrums) {                                  /* out-of-range note: ignored (ST-Sound would read outside its table) */
            vo->drum = s->drums[note].data; vo->size = s->drums[note].size; vo->rep = s->drums[note].rep; vo->pos = 0u; vo->running = vo->size != 0u;
        }
    }
    s->frame_end = s->compat ? (uint64_t)(s->frame + 1u) * (YMT_RATE / s->rate) : (uint64_t)(s->frame + 1u) * YMT_RATE / s->rate;
    s->frame_loaded = 1;
}
static uint64_t ymt_total(const Ymt *s) { return s->compat ? (uint64_t)s->nframes * (YMT_RATE / s->rate) : (uint64_t)s->nframes * YMT_RATE / s->rate; }
static void ymt_reset(Ymt *s) {
    memset(s->voice, 0, sizeof s->voice);
    s->frame = 0u; s->pos = 0u; s->frame_loaded = 0;
}
static size_t ymt_read(Ymt *s, float *out, size_t frames) {
    size_t done = 0u;
    int32_t scale = (int32_t)(256u / s->nvoices);
    while (done < frames && s->pos < s->total) {
        if (!s->frame_loaded) ymt_load_frame(s);
        while (done < frames && s->pos < s->frame_end && s->pos < s->total) {
            int32_t mix = 0;
            for (uint32_t v = 0u; v < s->nvoices; v++) {
                Voice *vo = &s->voice[v];
                if (!vo->running) continue;
                {   uint64_t idx = vo->pos >> 32;
                    int32_t a = (((int32_t)vo->drum[idx] - 128) * scale * (int32_t)vo->vol) / 64;
                    if (!s->hold && idx + 1u < vo->size) {                                  /* linear between neighbours (the volume table is applied first, as in ST-Sound) */
                        int32_t b = (((int32_t)vo->drum[idx + 1u] - 128) * scale * (int32_t)vo->vol) / 64;
                        a += (int32_t)(((int64_t)(b - a) * (int64_t)((vo->pos >> 16) & 0xFFFFu)) >> 16);
                    }
                    mix += a; }
                vo->pos += s->compat ? ((((uint64_t)vo->freq << 16) << s->shift) / YMT_RATE) << 16 : (((uint64_t)vo->freq << s->shift) << 32) / YMT_RATE;
                while (vo->pos >= (uint64_t)vo->size << 32) {
                    if (vo->loop && vo->rep && vo->rep <= vo->size) vo->pos -= (uint64_t)vo->rep << 32;
                    else { vo->running = 0; break; }
                }
            }
            out[done++] = (float)mix / 32768.0f;
            s->pos++;
        }
        if (s->pos >= s->frame_end) { s->frame++; s->frame_loaded = 0; if (s->frame >= s->nframes) break; }
    }
    return done;
}

static void *ymt_open(const uint8_t *data, size_t length, SautiPcmInfo *info) {
    Ymt *s;
    size_t at;
    if (!data || !info || !probe(data, length)) return NULL;
    s = (Ymt *)calloc(1u, sizeof *s);
    if (!s) return NULL;
    s->data = data; s->length = length;
    s->hold = 0;
    s->kind = !memcmp(data, "MIX1", 4) ? K_MIX : !memcmp(data, "YMT1", 4) ? K_YMT1 : K_YMT2;
    if (s->kind == K_MIX) {
        if (length < 24u) goto bad;
        s->signed_samples = be32(data + 12) & 1u;
        s->sample_size = be32(data + 16);
        s->nblocks = be32(data + 20);
        if (!s->nblocks || s->nblocks > YMT_MAX_BLOCKS || (uint64_t)s->nblocks * 12u > length - 24u) goto bad;
        s->table = data + 24;
        at = 24u + (size_t)s->nblocks * 12u;
        if (!read_text(s, &at)) goto bad;
        if (s->sample_size > length - at) goto bad;
        s->samples = data + at;
        if (!mix_prepare(s, at)) goto bad;
        mix_reset_to(s, 0u);
    } else {
        uint64_t events;
        if (length < 30u) goto bad;
        s->nvoices = be16(data + 12); s->rate = be16(data + 14); s->nframes = be32(data + 16); s->ndrums = be16(data + 24); s->flags = be32(data + 26);
        if (s->kind == K_YMT2) { s->shift = (s->flags >> 28) & 15u; s->flags &= 0x0FFFFFFFu; }
        s->interleaved = s->flags & 1u;
        if (!s->nvoices || s->nvoices > YMT_MAX_VOICES || !s->rate || s->rate > YMT_MAX_RATE || !s->nframes || s->ndrums > YMT_MAX_DRUMS) goto bad;
        events = (uint64_t)s->nframes * s->nvoices;
        if (events > YMT_MAX_EVENTS) goto bad;
        at = 30u;
        if (!read_text(s, &at)) goto bad;
        s->drums = (Drum *)calloc(s->ndrums ? s->ndrums : 1u, sizeof *s->drums);
        if (!s->drums) goto bad;
        for (uint32_t d = 0u; d < s->ndrums; d++) {
            uint32_t size, rep;
            if (length - at < 2u) goto bad;
            size = be16(data + at); at += 2u; rep = size;
            if (s->kind == K_YMT2) {
                if (length - at < 4u) goto bad;
                rep = be16(data + at); at += 4u;                                  /* repeat length, then a flag word that is ignored */
                if (rep > size) rep = size;
            }
            if (size > length - at) goto bad;
            s->drums[d].data = data + at; s->drums[d].size = size; s->drums[d].rep = rep;
            at += size;
        }
        if (events * 4u > length - at) goto bad;
        s->events = data + at;
        s->total = ymt_total(s);
        if (!s->total) goto bad;
        ymt_reset(s);
    }
    info->sample_rate = YMT_RATE; info->channels = 1u; info->total_frames = s->total;
    return s;
bad:
    free(s->play); free(s->mb); free(s->drums); free(s);
    return NULL;
}

static size_t rd(void *state, float *out, size_t frames) { Ymt *s = (Ymt *)state; return s && out ? (s->kind == K_MIX ? mix_read(s, out, frames) : ymt_read(s, out, frames)) : 0u; }
static int sk(void *state, uint64_t frame) {
    Ymt *s = (Ymt *)state;
    if (!s || frame > s->total) return 0;
    if (s->kind == K_MIX) { if (frame >= s->total) { s->pos = s->total; return 1; } mix_reset_to(s, frame); return 1; }
    ymt_reset(s);
    {   float scratch[1024];                                                      /* tracker state is path dependent: replay silently up to the target */
        uint64_t left = frame;
        while (left) { size_t n = left > 1024u ? 1024u : (size_t)left; size_t got = ymt_read(s, scratch, n); if (!got) return 0; left -= got; }
    }
    return 1;
}
static void cl(void *state) { Ymt *s = (Ymt *)state; if (!s) return; free(s->play); free(s->mb); free(s->drums); free(s); }

const SautiDecoderOps sauti_decoder_ymt_ops = { "atari-ym-mix-tracker", probe, ymt_open, rd, sk, cl };

const char *sauti_decoder_ymt_text(const SautiDecoder *d, unsigned index) {
    if (!d || d->ops != &sauti_decoder_ymt_ops || !d->state || index >= 3u) return NULL;
    return ((const Ymt *)d->state)->text[index];
}
const char *sauti_decoder_ymt_variant(const SautiDecoder *d) {
    const Ymt *s;
    if (!d || d->ops != &sauti_decoder_ymt_ops || !d->state) return NULL;
    s = (const Ymt *)d->state;
    return s->kind == K_MIX ? "MIX1" : s->kind == K_YMT1 ? "YMT1" : "YMT2";
}

int sauti_decoder_ymt_set_interpolation(const SautiDecoder *d, int linear) {
    if (!d || d->ops != &sauti_decoder_ymt_ops || !d->state) return 0;
    ((Ymt *)d->state)->hold = linear ? 0 : 1;
    return 1;
}

/* Re-derives everything that depends on the step model (lengths, block tables) and restarts at frame 0.  Returns the new total length in *total (0 on failure; the previous mode is then kept). */
int sauti_decoder_ymt_set_stsound_compat(SautiDecoder *d, int on) {
    Ymt *s;
    int old;
    if (!d || d->ops != &sauti_decoder_ymt_ops || !d->state) return 0;
    s = (Ymt *)d->state;
    old = s->compat;
    if ((on != 0) == old) return 1;
    s->compat = on != 0;
    if (s->kind == K_MIX) {
        free(s->play); free(s->mb); s->play = NULL; s->mb = NULL; s->nplay = 0u; s->total = 0u;
        if (!mix_prepare(s, 0u)) { s->compat = old; free(s->play); free(s->mb); s->play = NULL; s->mb = NULL; s->nplay = 0u; if (!mix_prepare(s, 0u)) return 0; mix_reset_to(s, 0u); d->info.total_frames = s->total; return 0; }
        mix_reset_to(s, 0u);
    } else {
        s->total = ymt_total(s);
        if (!s->total) { s->compat = old; s->total = ymt_total(s); return 0; }
        ymt_reset(s);
    }
    d->info.total_frames = s->total;
    return 1;
}
