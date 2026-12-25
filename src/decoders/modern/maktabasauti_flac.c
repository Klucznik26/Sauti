/* Native streaming FLAC. Commit bytes only after a complete frame passes CRC. */
#include "maktabasauti/maktabasauti_codec.h"
#include "flac/frame.h"
#include <string.h>

#define PEEK_BYTES 16384u
#define STAGE_EXTRA (PEEK_BYTES + 4096u)
#define NEED_MIN 4096u
#define NEED_MAX (8u << 20)

typedef struct {
    const maktabasauti_host_t *host; maktabasauti_reader_t *rd;
    uint8_t *buf; size_t cap, at, have, need;
    uint64_t in_pos;                              /* przesuniecie wejscia tuz za ostatnim bajtem w buforze posrednim */
    int64_t size;
    int seekable, can_seek, eof, fast;
    maktabasauti_result_t input_error;
    SautiFlacFormat fmt;
    int64_t *pcm;
    unsigned index, count;
    uint64_t first;
    maktabasauti_stream_info_t info;                                /* opis strumienia (get_info: rdzen sprawdza flage SEEKABLE przed przewinieciem wejscia) */
    uint32_t channels;
    uint64_t total, pos; int total_known;
    maktabasauti_result_t pend;
} flac_t;

static uint32_t be24(const uint8_t *p) { return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]; }
/* the FLAC channel assignments of the format specification (3: L R C; 4: FL FR BL BR; 5: FL FR FC BL BR; 6: 5.1; 7: FL FR FC LFE BC SL SR; 8: 7.1), the same order as the WAVE mask */
static uint64_t default_mask(uint32_t ch) {
    const uint64_t lr = MAKTABASAUTI_CH_FL | MAKTABASAUTI_CH_FR;
    switch (ch) {
    case 1u: return MAKTABASAUTI_LAYOUT_MONO;
    case 2u: return MAKTABASAUTI_LAYOUT_STEREO;
    case 3u: return lr | MAKTABASAUTI_CH_FC;
    case 4u: return lr | MAKTABASAUTI_CH_BL | MAKTABASAUTI_CH_BR;
    case 5u: return lr | MAKTABASAUTI_CH_FC | MAKTABASAUTI_CH_BL | MAKTABASAUTI_CH_BR;
    case 6u: return MAKTABASAUTI_LAYOUT_5_1;
    case 7u: return lr | MAKTABASAUTI_CH_FC | MAKTABASAUTI_CH_LFE | MAKTABASAUTI_CH_BC | MAKTABASAUTI_CH_SL | MAKTABASAUTI_CH_SR;
    case 8u: return MAKTABASAUTI_LAYOUT_7_1;
    default: return 0u;
    }
}

static int refill(flac_t *v) {                                    /* 1 = sa dane, 0 = brak (koniec wejscia, blokada albo blad; flagi ustawione) */
    int64_t m;
    if (v->fast || v->eof) return 0;                               /* tryb otwarcia z prefiksu: nie ruszamy wejscia; po koncu wejscia nie czytamy ponownie */
    v->at = v->have = 0;
    m = v->host->read(v->host->user, v->rd, v->buf, v->cap);
    if (m < 0) { v->input_error = (maktabasauti_result_t)m; return 0; }
    if (m == 0) { v->eof = 1; return 0; }
    v->have = (size_t)m; v->in_pos += (uint64_t)m;
    return 1;
}
static size_t cb_read(void *u, void *out, size_t n) {
    flac_t *v = (flac_t *)u; uint8_t *o = (uint8_t *)out; size_t got = 0;
    while (got < n) {
        size_t t;
        if (v->at >= v->have && !refill(v)) break;
        t = v->have - v->at; if (t > n - got) t = n - got;
        memcpy(o + got, v->buf + v->at, t); v->at += t; got += t;
    }
    return got;
}
static int32_t MAKTABASAUTI_CALL flac_probe(const maktabasauti_codec_t *self, const uint8_t *p, size_t n, const char *hint) {
    (void)self; (void)hint;
    return (p && n >= 4u && memcmp(p, "fLaC", 4) == 0) ? 50 : 0;
}

/* wyrownanie do ramek: ile bajtow bufora posredniego trzeba miec przed dekodowaniem nowej ramki */
static size_t need_bytes(uint32_t maxbs, uint32_t ch, uint32_t bps) {
    const uint64_t bs = maxbs ? maxbs : 65535u;
    const uint64_t bound = 18u + (uint64_t)ch * (8u + (bs * bps + 7u) / 8u);          /* ramka z samymi podramkami VERBATIM + naglowek + CRC (max_framesize z STREAMINFO jest pomijany: nie jest wiarygodny i pozwalalby wymusic duzy bufor) */
    uint64_t need = 2u * bound + 1024u + 4096u;
    if (need < NEED_MIN) need = NEED_MIN;
    if (need > NEED_MAX) need = NEED_MAX;
    return (size_t)need;
}

static maktabasauti_result_t next_frame(flac_t *v) {
    for (;;) {
        size_t left = v->have-v->at;
        if (left) {
            SautiFlacFrame frame;
            int rc = sauti_flac_frame(v->buf+v->at,left,&v->fmt,v->pcm,&frame);
            if (!rc) {
                if (v->total_known && frame.count > v->total-v->pos)
                    return MAKTABASAUTI_E_CORRUPT_DATA;
                v->at += frame.bytes;
                v->index = 0;
                v->count = frame.count;
                return MAKTABASAUTI_OK;
            }
            if (rc != FLAC_SHORT || left == v->cap) return MAKTABASAUTI_E_CORRUPT_DATA;
        }
        if (v->eof) {
            if (left || (v->total_known && v->pos < v->total)) return MAKTABASAUTI_E_TRUNCATED;
            return MAKTABASAUTI_EOF;
        }
        if (v->at) {
            memmove(v->buf,v->buf+v->at,left);
            v->at = 0;
            v->have = left;
        }
        /* Batch short reads but attempt decode before propagating a stall. */
        while (v->have < v->cap) {
            int64_t n = v->host->read(v->host->user,v->rd,v->buf+v->have,v->cap-v->have);
            if (n < 0) {
                if (left == v->have) return (maktabasauti_result_t)n;
                break;
            }
            if (!n) { v->eof = 1; break; }
            v->have += (size_t)n;
            if (v->have-left >= 4096) break;
        }
    }
}

static maktabasauti_result_t MAKTABASAUTI_CALL flac_read(void *state, void *dst, size_t n, size_t *frames) {
    flac_t *v = state;
    float *out = dst;
    *frames = 0;
    if (v->pend) return v->pend;
    float scale = 1.0f / (UINT32_C(1) << (v->fmt.depth-1));
    while (*frames < n) {
        if (v->total_known && v->pos == v->total) return *frames ? MAKTABASAUTI_OK : MAKTABASAUTI_EOF;
        if (v->index == v->count) {
            maktabasauti_result_t r = next_frame(v);
            if (r) {
                if (r < 0 && r != MAKTABASAUTI_E_WOULD_BLOCK) v->pend = r;
                return *frames ? MAKTABASAUTI_OK : r;
            }
        }
        unsigned take = v->count-v->index;
        if (take > n-*frames) take = (unsigned)(n-*frames);
        for (unsigned i = 0; i < take; i++)
            for (unsigned c = 0; c < v->channels; c++)
                *out++ = (float)v->pcm[c*v->fmt.max_block+v->index+i]*scale;
        v->index += take;
        v->pos += take;
        *frames += take;
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t flac_goto(flac_t *v, uint64_t frame) {
    int64_t r = v->host->seek(v->host->user,v->rd,(int64_t)v->first,0);
    if (r < 0) return (maktabasauti_result_t)r;
    v->at = v->have = v->count = v->index = v->eof = 0;
    v->pend = MAKTABASAUTI_OK;
    v->pos = 0;
    while (v->pos < frame) {
        maktabasauti_result_t status = next_frame(v);
        if (status) return status;
        uint64_t left = frame-v->pos;
        v->index = left < v->count ? (unsigned)left : v->count;
        v->pos += v->index;
    }
    return MAKTABASAUTI_OK;
}
static maktabasauti_result_t MAKTABASAUTI_CALL flac_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    flac_t *v = (flac_t *)state; maktabasauti_result_t r; (void)flags;
    if (!v->can_seek) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (frame > v->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    r = flac_goto(v, frame);
    if (actual && r == MAKTABASAUTI_OK) *actual = frame;
    return r;
}
static maktabasauti_result_t MAKTABASAUTI_CALL flac_reset(void *state) { flac_t *v = (flac_t *)state; return v->can_seek ? flac_goto(v, 0) : MAKTABASAUTI_E_NOT_SEEKABLE; }
static maktabasauti_result_t MAKTABASAUTI_CALL flac_flush(void *state) { ((flac_t *)state)->pend = MAKTABASAUTI_OK; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL flac_last_error(const void *state) { (void)state; return NULL; }
static maktabasauti_result_t MAKTABASAUTI_CALL flac_get_info(const void *state, maktabasauti_stream_info_t *info) { *info = ((const flac_t *)state)->info; return MAKTABASAUTI_OK; }
static void free_all(const maktabasauti_host_t *h, flac_t *v) {
    if (!v) return;
    if (v->pcm) h->free(h->user,v->pcm);
    if (v->buf) h->free(h->user, v->buf);
    h->free(h->user, v);
}
static void MAKTABASAUTI_CALL flac_close(void *state) { flac_t *v = (flac_t *)state; if (v) free_all(v->host, v); }

static maktabasauti_result_t MAKTABASAUTI_CALL flac_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *h, maktabasauti_reader_t *rd, maktabasauti_stream_info_t *info, void **state) {
    uint8_t si[42]; int64_t n; uint32_t fl, rate, ch, bps, maxbs; flac_t *v; maktabasauti_result_t r; size_t need;
    (void)self; *state = NULL;
    n = h->peek(h->user, rd, si, sizeof si);
    if (n < 0) return (maktabasauti_result_t)n;
    if (n < (int64_t)sizeof si || memcmp(si, "fLaC", 4) != 0 || (si[4] & 0x7fu) != 0 || be24(si + 5) != 34u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;       /* pierwszy blok to STREAMINFO (34 B) */
    maxbs = ((uint32_t)si[10] << 8) | si[11];
    rate = ((uint32_t)si[18] << 12) | ((uint32_t)si[19] << 4) | (si[20] >> 4);
    ch = (uint32_t)((si[20] >> 1) & 7u) + 1u;
    bps = ((uint32_t)(si[20] & 1u) << 4 | (si[21] >> 4)) + 1u;
    if (rate == 0 || ch > 8u || bps < 4u) return MAKTABASAUTI_E_UNSUPPORTED_FORMAT;
    need = need_bytes(maxbs, ch, bps);
    v = (flac_t *)h->alloc(h->user, sizeof *v);
    if (!v) return MAKTABASAUTI_E_NO_MEMORY;
    memset(v, 0, sizeof *v);
    v->host = h; v->rd = rd; v->need = need; v->cap = need + STAGE_EXTRA;
    v->buf = (uint8_t *)h->alloc(h->user, v->cap);
    if (!v->buf) { h->free(h->user, v); return MAKTABASAUTI_E_NO_MEMORY; }
    fl = h->input_flags ? h->input_flags(h->user, rd) : 0u;
    v->seekable = (fl & MAKTABASAUTI_INPUT_SEEKABLE) != 0;
    v->size = (fl & MAKTABASAUTI_INPUT_SIZE_KNOWN) && h->size ? h->size(h->user, rd) : -1;
    /* prefiks: caly naglowek (metadane + pierwsza ramka) w oknie czytnika = otwarcie bez zuzycia wejscia */
    n = h->peek(h->user, rd, v->buf, PEEK_BYTES);
    if (n < 0) { free_all(h, v); return (maktabasauti_result_t)n; }
    {   uint64_t off = 4u; int last = 0; unsigned blocks = 0;
        while (!last && off + 4u <= (uint64_t)n && blocks++ < 65536u) { last = (v->buf[off] & 0x80u) != 0; off += 4u + be24(v->buf + off + 1); }
        v->fast = last && (off + 48u <= (uint64_t)n || (n < (int64_t)PEEK_BYTES && off <= (uint64_t)n));
    }
    if (v->fast) { v->have = (size_t)n; v->in_pos = (uint64_t)n; v->at = 0; }
    else { v->have = v->at = 0; v->in_pos = 0; }
    if (maxbs < 16 || si[8]*256u+si[9] < 16 || si[8]*256u+si[9] > maxbs) {
        free_all(h,v);
        return MAKTABASAUTI_E_CORRUPT_DATA;
    }
    v->total = si[21]&15;
    for (unsigned i = 22; i < 26; i++) v->total = v->total*256+si[i];
    v->fmt = (SautiFlacFormat){rate,ch,bps,maxbs,v->total};
    v->pcm = h->alloc(h->user,maxbs*ch*sizeof(int64_t));
    if (!v->pcm) { free_all(h,v); return MAKTABASAUTI_E_NO_MEMORY; }
    uint8_t tmp[512];
    int last = si[4]&128;
    if (cb_read(v,tmp,42) != 42) goto incomplete;
    while (!last) {
        if (cb_read(v,tmp,4) != 4) goto incomplete;
        if (!(tmp[0]&127) || (tmp[0]&127)==127) {
            free_all(h,v);
            return MAKTABASAUTI_E_CORRUPT_DATA;
        }
        last = tmp[0]&128;
        size_t left = be24(tmp+1);
        while (left) {
            size_t k = left < sizeof tmp ? left : sizeof tmp;
            if (cb_read(v,tmp,k) != k) goto incomplete;
            left -= k;
        }
    }
    v->first = v->in_pos-(v->have-v->at);
    if (v->fast) {
        size_t used = v->at;
        while (used) {
            uint8_t tmp[512]; const size_t w = used < sizeof tmp ? used : sizeof tmp; const int64_t m = h->read(h->user, rd, tmp, w);
            if (m <= 0) { free_all(h, v); return m < 0 ? (maktabasauti_result_t)m : MAKTABASAUTI_E_UNSUPPORTED_FORMAT; }
            used -= (size_t)m;
        }
        v->in_pos = v->at; v->have = v->at = 0; v->fast = 0; v->eof = 0;
    }
    v->channels = ch;
    v->total_known = v->total != 0;
    v->can_seek = v->seekable && v->total_known;
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = rate; info->channels = v->channels; info->channel_mask = default_mask(v->channels);
    info->native_format = MAKTABASAUTI_FORMAT_F32; info->bits_per_sample = bps;
    info->total_frames = v->total_known ? v->total : MAKTABASAUTI_UNKNOWN_LENGTH;
    info->flags = (v->can_seek ? MAKTABASAUTI_STREAM_SEEKABLE : 0u) | MAKTABASAUTI_STREAM_LOSSLESS;
    strncpy(info->codec_name, "flac", sizeof info->codec_name - 1u);
    strncpy(info->container_name, "flac", sizeof info->container_name - 1u);
    v->info = *info;
    *state = v;
    return MAKTABASAUTI_OK;
incomplete:
    r = v->input_error ? v->input_error : MAKTABASAUTI_E_TRUNCATED;
    free_all(h,v);
    return r;
}

const maktabasauti_codec_t maktabasauti_flac_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "flac", "FLAC (Sauti, streaming)", "maktabasauti_flac",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK, 0u, NULL,
    flac_probe, flac_open, flac_read, flac_seek, flac_reset, flac_flush, NULL, flac_last_error, flac_get_info, flac_close, { NULL }, { NULL }
};
