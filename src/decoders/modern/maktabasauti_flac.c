/* Native streaming FLAC. Commit bytes only after a complete frame passes CRC. */
#include "maktabasauti/maktabasauti_codec.h"
#include "flac/frame.h"
#include <string.h>

#define PEEK_BYTES 16384u
#define STAGE_EXTRA (PEEK_BYTES + 4096u)
#define NEED_MIN 4096u
#define NEED_MAX (8u << 20)

/* ---- MD5 (RFC 1321) of the unencoded samples: STREAMINFO carries it, a full linear decode is compared with it ---- */
typedef struct { uint32_t h[4]; uint64_t bytes; uint8_t tail[64]; } md5_t;
static const uint32_t MD5_K[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
    0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
    0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau, 0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
    0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
    0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
    0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u, 0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
};
static void md5_start(md5_t *m) { m->h[0] = 0x67452301u; m->h[1] = 0xefcdab89u; m->h[2] = 0x98badcfeu; m->h[3] = 0x10325476u; m->bytes = 0; }
static void md5_block(md5_t *m, const uint8_t *p) {
    static const uint8_t rot[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
    uint32_t w[16], a = m->h[0], b = m->h[1], c = m->h[2], d = m->h[3];
    for (unsigned i = 0; i < 16; i++) w[i] = (uint32_t)p[4*i] | (uint32_t)p[4*i+1] << 8 | (uint32_t)p[4*i+2] << 16 | (uint32_t)p[4*i+3] << 24;
    for (unsigned i = 0; i < 64; i++) {
        uint32_t f, t; unsigned g; const unsigned s = rot[i >> 4][i & 3u];
        if (i < 16) { f = (b & c) | (~b & d); g = i; }
        else if (i < 32) { f = (d & b) | (~d & c); g = (5u * i + 1u) & 15u; }
        else if (i < 48) { f = b ^ c ^ d; g = (3u * i + 5u) & 15u; }
        else { f = c ^ (b | ~d); g = (7u * i) & 15u; }
        t = a + f + MD5_K[i] + w[g];
        a = d; d = c; c = b; b += t << s | t >> (32u - s);
    }
    m->h[0] += a; m->h[1] += b; m->h[2] += c; m->h[3] += d;
}
static void md5_byte(md5_t *m, uint8_t v) {
    m->tail[m->bytes++ & 63u] = v;
    if (!(m->bytes & 63u)) md5_block(m, m->tail);
}
static int md5_matches(md5_t m, const uint8_t want[16]) {          /* works on a copy: the stream may go on */
    const uint64_t bits = m.bytes * 8u;
    md5_byte(&m, 0x80u);
    while ((m.bytes & 63u) != 56u) md5_byte(&m, 0u);
    for (unsigned i = 0; i < 8; i++) md5_byte(&m, (uint8_t)(bits >> (8u * i)));
    for (unsigned i = 0; i < 16; i++) if (want[i] != (uint8_t)(m.h[i >> 2] >> (8u * (i & 3u)))) return 0;
    return 1;
}

/* ---- WAVEFORMATEXTENSIBLE_CHANNEL_MASK from the Vorbis comment (RFC 9639 8.6.2), read byte by byte: the block may be 16 MiB long ---- */
typedef struct { unsigned field, n; uint32_t left, value; uint8_t text[48]; uint64_t mask; int found; } comments_t;
static const char MASK_KEY[] = "WAVEFORMATEXTENSIBLE_CHANNEL_MASK=";
static void comment_done(comments_t *c) {
    const unsigned key = sizeof MASK_KEY - 1u; uint64_t v = 0; unsigned i;
    if (c->n <= key + 2u || c->n > sizeof c->text) return;
    for (i = 0; i < key; i++) { const uint8_t ch = c->text[i]; if ((ch >= 'a' && ch <= 'z' ? ch - 32 : ch) != MASK_KEY[i]) return; }
    if (c->text[key] != '0' || (c->text[key + 1u] | 32) != 'x' || c->n > key + 10u) return;
    for (i = key + 2u; i < c->n; i++) {
        const uint8_t ch = c->text[i] | 32;
        if (c->text[i] >= '0' && c->text[i] <= '9') v = v * 16u + (c->text[i] - '0');
        else if (ch >= 'a' && ch <= 'f') v = v * 16u + (ch - 'a' + 10u);
        else return;
    }
    c->mask = v; c->found = 1;
}
static void comment_byte(comments_t *c, uint8_t b) {                /* field: 0 vendor length, 1 vendor, 2 count, 3 comment length, 4 comment */
    if (c->field == 1u) { if (!--c->left) c->field = 2u; return; }
    if (c->field == 4u) {
        if (c->n < sizeof c->text) c->text[c->n] = b;
        c->n++;
        if (!--c->left) { comment_done(c); c->field = 3u; c->n = 0; }
        return;
    }
    c->value |= (uint32_t)b << (8u * c->n);
    if (++c->n < 4u) return;
    c->left = c->value; c->value = 0; c->n = 0;
    if (c->field == 0u) c->field = c->left ? 1u : 2u;
    else if (c->field == 2u) c->field = 3u;
    else if (c->left) c->field = 4u;
}
static unsigned bit_count(uint64_t v) { unsigned n = 0; for (; v; v &= v - 1u) n++; return n; }

typedef struct {
    const maktabasauti_host_t *host; maktabasauti_reader_t *rd;
    uint8_t *buf; size_t cap, at, have, need;
    uint64_t in_pos;                              /* przesuniecie wejscia tuz za ostatnim bajtem w buforze posrednim */
    int64_t size;
    int seekable, can_seek, eof, fast, even;      /* even: min = max block size, so the number of a fixed-size frame gives its first sample */
    maktabasauti_result_t input_error;
    SautiFlacFormat fmt;
    int64_t *pcm;
    unsigned index, count;
    uint64_t first;
    maktabasauti_stream_info_t info;                                /* opis strumienia (get_info: rdzen sprawdza flage SEEKABLE przed przewinieciem wejscia) */
    uint32_t channels;
    uint64_t total, pos; int total_known;
    maktabasauti_result_t pend;
    uint8_t md5_want[16]; md5_t md5; int md5_known, md5_on;   /* md5_on: every frame since the start of the stream has been hashed */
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

static void hash_frame(flac_t *v) {
    const unsigned bytes = (v->fmt.depth + 7u) / 8u;
    for (unsigned i = 0; i < v->count; i++)
        for (unsigned c = 0; c < v->channels; c++) {
            const uint64_t s = (uint64_t)v->pcm[c*v->fmt.max_block+i];
            for (unsigned b = 0; b < bytes; b++) md5_byte(&v->md5, (uint8_t)(s >> (8u * b)));
        }
}
/* the end of the stream: EOF, or E_CORRUPT_DATA when the samples are not the ones the encoder hashed */
static maktabasauti_result_t at_end(flac_t *v) {
    if (v->md5_on && !md5_matches(v->md5, v->md5_want)) return MAKTABASAUTI_E_CORRUPT_DATA;
    return MAKTABASAUTI_EOF;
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
                if (v->md5_on) hash_frame(v);
                return MAKTABASAUTI_OK;
            }
            if (rc != FLAC_SHORT || left == v->cap) return MAKTABASAUTI_E_CORRUPT_DATA;
        }
        if (v->eof) {
            if (left || (v->total_known && v->pos < v->total)) return MAKTABASAUTI_E_TRUNCATED;
            return at_end(v);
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
        if (v->total_known && v->pos == v->total) {
            maktabasauti_result_t r;
            if (*frames) return MAKTABASAUTI_OK;
            r = at_end(v);
            if (r < 0) v->pend = r;
            return r;
        }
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

/* The first complete frame (both CRCs pass) that starts in [from, end): 1 = found, 0 = none, < 0 = input error.  Overwrites the buffers. */
static int find_frame(flac_t *v, uint64_t from, uint64_t end, uint64_t *where, uint64_t *sample) {
    int64_t r = v->host->seek(v->host->user,v->rd,(int64_t)from,0);
    size_t have = 0;
    if (r < 0) return (int)r;
    while (have < v->need && (r = v->host->read(v->host->user,v->rd,v->buf+have,v->need-have)) != 0) {      /* need: two of the largest frames, so a whole one fits behind any offset */
        if (r < 0) return (int)r;
        have += (size_t)r;
    }
    for (size_t at = 0; at+2u <= have && from+at < end; at++) {
        SautiFlacFrame frame;
        if (v->buf[at] != 0xffu || (v->buf[at+1] & 0xfeu) != 0xf8u || sauti_flac_frame(v->buf+at,have-at,&v->fmt,v->pcm,&frame)) continue;
        if (!frame.variable && (!v->even || frame.number > v->total/v->fmt.max_block)) return 0;
        *sample = frame.variable ? frame.number : frame.number*v->fmt.max_block;
        *where = from+at;
        return 1;
    }
    return 0;
}
/* Bisection over the file: *byte and *sample become a frame at or before `frame`.  Streams whose first frame is not sample 0 (cut out of a longer one) keep the start: there the
 * numbers do not say where a frame is, and the caller decodes from the beginning. */
static maktabasauti_result_t nearest_frame(flac_t *v, uint64_t frame, uint64_t *byte, uint64_t *sample) {
    uint64_t hi, at = 0, first = 0;
    int r;
    if (v->size <= 0 || (uint64_t)v->size <= v->first || frame/4u < v->fmt.max_block) return MAKTABASAUTI_OK;
    hi = (uint64_t)v->size;
    r = find_frame(v,v->first,v->first+1u,&at,&first);
    if (r <= 0 || first) return r < 0 ? (maktabasauti_result_t)r : MAKTABASAUTI_OK;
    while (hi-*byte > v->need && frame-*sample > 2u*(uint64_t)v->fmt.max_block) {
        const uint64_t middle = *byte+(hi-*byte)/2u;
        r = find_frame(v,middle,hi,&at,&first);
        if (r < 0) return (maktabasauti_result_t)r;
        if (r && first <= frame && first > *sample) { *byte = at; *sample = first; }
        else hi = middle;
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t flac_goto(flac_t *v, uint64_t frame) {
    uint64_t byte = v->first, sample = 0;
    int64_t r = nearest_frame(v,frame,&byte,&sample);
    if (r < 0) {                                                  /* a blocked or failing input: the buffers hold a probe, so the state goes back to the start and the caller seeks again */
        v->at = v->have = v->count = v->index = v->eof = 0;
        v->pos = 0; v->md5_on = 0;
        (void)v->host->seek(v->host->user,v->rd,(int64_t)v->first,0);
        return (maktabasauti_result_t)r;
    }
    r = v->host->seek(v->host->user,v->rd,(int64_t)byte,0);
    if (r < 0) return (maktabasauti_result_t)r;
    v->at = v->have = v->count = v->index = v->eof = 0;
    v->pend = MAKTABASAUTI_OK;
    v->pos = sample;
    v->md5_on = v->md5_known && frame == 0;                       /* after a seek the sum would not cover the whole stream */
    md5_start(&v->md5);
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
    v->even = si[8]*256u+si[9] == maxbs;
    v->pcm = h->alloc(h->user,maxbs*ch*sizeof(int64_t));
    if (!v->pcm) { free_all(h,v); return MAKTABASAUTI_E_NO_MEMORY; }
    uint8_t tmp[512];
    comments_t notes;
    memset(&notes,0,sizeof notes);
    int last = si[4]&128;
    if (cb_read(v,tmp,42) != 42) goto incomplete;
    while (!last) {
        if (cb_read(v,tmp,4) != 4) goto incomplete;
        if (!(tmp[0]&127) || (tmp[0]&127)==127) {
            free_all(h,v);
            return MAKTABASAUTI_E_CORRUPT_DATA;
        }
        last = tmp[0]&128;
        const int comments = (tmp[0]&127) == 4;
        size_t left = be24(tmp+1);
        while (left) {
            size_t k = left < sizeof tmp ? left : sizeof tmp;
            if (cb_read(v,tmp,k) != k) goto incomplete;
            for (size_t i = 0; comments && i < k; i++) comment_byte(&notes,tmp[i]);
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
    memcpy(v->md5_want, si + 26, sizeof v->md5_want);
    for (unsigned i = 0; i < sizeof v->md5_want; i++) v->md5_known |= v->md5_want[i];      /* all zero: the encoder did not store it */
    v->md5_on = v->md5_known != 0;
    md5_start(&v->md5);
    v->total_known = v->total != 0;
    v->can_seek = v->seekable && v->total_known;
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = rate; info->channels = v->channels; info->channel_mask = default_mask(v->channels);
    /* fewer speakers than channels: the rest is unassigned, and the API can only say "unknown"; more: not a valid mask, keep the default */
    if (notes.found && notes.mask < (UINT64_C(1) << 18) && bit_count(notes.mask) <= ch) info->channel_mask = bit_count(notes.mask) == ch ? notes.mask : 0u;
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
