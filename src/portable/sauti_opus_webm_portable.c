/* C equivalent of sauti_opus_webm.asm. PORTABLE=1 and MSan. */
#include "../decoders/modern/opus/sauti_opus_decoder.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define W_MAX_FILE ((size_t)1 << 31)
#define W_MAX_PKT 2000000u
#define W_MAX_PKT_BYTES (1275u * 255u + 4096u)
#define W_PREROLL_CELT 24000u
#define W_PREROLL_SILK 480000u

typedef struct {
    size_t off;
    uint32_t len;
    uint32_t dur;
    uint64_t start;
} WPkt;

typedef struct {
    const maktabasauti_host_t *host;
    maktabasauti_reader_t *rd;
    uint8_t *file;
    size_t file_n, file_cap;
    uint8_t *blob;
    size_t blob_n, blob_cap;
    WPkt *pkts;
    size_t pkt_n, pkt_cap;
    int channels, family, streams, coupled;
    uint8_t map[255];
    uint32_t preskip, input_rate;
    int32_t gain_q8;
    uint32_t discard;
    uint64_t total, dur_total;
    int has_silk, downmix;
    SautiOpusMem mem;
    SautiOpusDecoder *dec;
    SautiOpusDecoder **decs;
    float *pcm, *pcm_ms;
    size_t pcm_n, pcm_i, pkt_i;
    uint64_t out_pos, skip_left;
    float gain;
    maktabasauti_result_t pend;
    const char *err;
    unsigned nstreams, dec_channels;
    uint64_t ts_scale, track_no;
    int encoded, have_track;
    int live, pull_eof;
    size_t demux_pos, done_pkts;
    char **cmt;
    int ncmt;
} Webm;

void *sauti_opus_ogg_host_alloc(void *user, size_t n);
void sauti_opus_ogg_host_free(void *user, void *p);
float sauti_opus_ogg_gain_of_asm(int32_t q);
void sauti_opus_ogg_apply_gain_asm(float *pcm, size_t n, float gain);
int sauti_opus_packet_parse_asm(const uint8_t *data, size_t len, int self_delimited, SautiOpusPacket *out);
SautiOpusDecoder *sauti_opus_decoder_new_asm(unsigned channels, const SautiOpusMem *mem);
void sauti_opus_decoder_free_asm(SautiOpusDecoder *dec);
void sauti_opus_decoder_reset_asm(SautiOpusDecoder *dec);
int sauti_opus_decoder_decode_asm(SautiOpusDecoder *dec, const SautiOpusPacket *pkt, float *pcm);

typedef struct { const uint8_t *p; size_t n, at; } mm_t;

static maktabasauti_result_t oerr(Webm *w, maktabasauti_result_t r, const char *m) {
    w->err = m;
    w->pend = r;
    return r;
}

static int mm_vint(mm_t *m, uint64_t *v, int is_id) {
    uint8_t b, mask = 0x80u;
    unsigned len = 1, i;
    if (m->at >= m->n) return 0;
    b = m->p[m->at++];
    while (len <= 8u && !(b & mask)) { len++; mask >>= 1; }
    if (len > 8u || m->at + len - 1u > m->n) return 0;
    *v = is_id ? b : (uint64_t)(b & (uint8_t)(mask - 1u));
    for (i = 1; i < len; i++) *v = (*v << 8) | m->p[m->at++];
    return 1;
}

static int mm_next(mm_t *m, uint32_t *id, const uint8_t **data, size_t *size, int *unknown) {
    uint64_t i, s;
    uint8_t b, mask;
    unsigned len, k;
    size_t start;
    if (unknown) *unknown = 0;
    if (!mm_vint(m, &i, 1)) return 0;
    if (m->at >= m->n) return 0;
    start = m->at;
    b = m->p[m->at];
    mask = 0x80u;
    len = 1;
    while (len <= 8u && !(b & mask)) { len++; mask >>= 1; }
    if (len > 8u || m->at + len > m->n) return 0;
    s = (uint64_t)(b & (uint8_t)(mask - 1u));
    m->at++;
    {
        uint64_t all = (uint64_t)(mask - 1u);
        for (k = 1; k < len; k++) { s = (s << 8) | m->p[m->at++]; all = (all << 8) | 0xffu; }
        if (s == all) {
            if (unknown) *unknown = 1;
            *id = (uint32_t)i;
            *data = m->p + m->at;
            *size = m->n - m->at;
            return 1;
        }
    }
    (void)start;
    if (s > m->n - m->at) return 0;
    *id = (uint32_t)i;
    *data = m->p + m->at;
    *size = (size_t)s;
    m->at += (size_t)s;
    return 1;
}

static uint64_t be_uint(const uint8_t *p, size_t n) {
    uint64_t v = 0;
    size_t i;
    for (i = 0; i < n && i < 8u; i++) v = (v << 8) | p[i];
    return v;
}

static int64_t be_int(const uint8_t *p, size_t n) {
    uint64_t u = be_uint(p, n);
    if (!n || n > 8u) return 0;
    if (p[0] & 0x80u) {
        uint64_t fill = ~0ull << (n * 8u);
        return (int64_t)(u | fill);
    }
    return (int64_t)u;
}

static uint64_t ns_to_samp(uint64_t ns) {
    return ns / 1000000000ull * 48000ull + (ns % 1000000000ull) * 48000ull / 1000000000ull;
}

static int find_bytes(const uint8_t *p, size_t n, const uint8_t *pat, size_t pn) {
    size_t i;
    if (n < pn) return 0;
    for (i = 0; i + pn <= n; i++) if (memcmp(p + i, pat, pn) == 0) return 1;
    return 0;
}

int32_t sauti_opus_webm_probe_asm(const uint8_t *prefix, size_t n) {
    static const uint8_t mag[4] = { 0x1Au, 0x45u, 0xDFu, 0xA3u };
    static const uint8_t opus[6] = { 'A', '_', 'O', 'P', 'U', 'S' };
    if (!prefix || n < 16u) return 0;
    if (memcmp(prefix, mag, 4) != 0) return 0;
    if (find_bytes(prefix, n, opus, 6)) return 90;
    return 0;
}

static maktabasauti_result_t blob_add(Webm *w, const uint8_t *p, size_t n, size_t *off) {
    const maktabasauti_host_t *h = w->host;
    if (n > W_MAX_PKT_BYTES) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "pakiet Opus za duzy");
    if (w->blob_n > W_MAX_FILE || n > W_MAX_FILE - w->blob_n) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "plik ponad limit");
    if (w->blob_n + n > w->blob_cap) {
        size_t nc = w->blob_cap ? w->blob_cap : 4096u;
        uint8_t *grown;
        while (nc < w->blob_n + n) {
            size_t n2 = nc * 2u;
            if (n2 < nc) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
            nc = n2;
        }
        grown = w->blob
            ? (uint8_t *)h->realloc(h->user, w->blob, nc)
            : (uint8_t *)h->alloc(h->user, nc);
        if (!grown) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        w->blob = grown;
        w->blob_cap = nc;
    }
    if (n) memcpy(w->blob + w->blob_n, p, n);
    *off = w->blob_n;
    w->blob_n += n;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t add_pkt(Webm *w, size_t off, uint32_t len) {
    const maktabasauti_host_t *h = w->host;
    WPkt *p;
    if (w->pkt_n >= W_MAX_PKT) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "za duzo pakietow");
    if (w->pkt_n == w->pkt_cap) {
        size_t nc = w->pkt_cap ? w->pkt_cap * 2u : 64u;
        WPkt *grown;
        if (nc < w->pkt_cap) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        grown = w->pkts
            ? (WPkt *)h->realloc(h->user, w->pkts, nc * sizeof(WPkt))
            : (WPkt *)h->alloc(h->user, nc * sizeof(WPkt));
        if (!grown) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        w->pkts = grown;
        w->pkt_cap = nc;
    }
    p = &w->pkts[w->pkt_n++];
    p->off = off;
    p->len = len;
    p->dur = 0;
    p->start = 0;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t add_frame(Webm *w, const uint8_t *p, size_t n) {
    size_t off;
    maktabasauti_result_t r;
    if (!n) return MAKTABASAUTI_OK;
    r = blob_add(w, p, n, &off);
    if (r != MAKTABASAUTI_OK) return r;
    return add_pkt(w, off, (uint32_t)n);
}

static maktabasauti_result_t block_frames(Webm *w, const uint8_t *p, size_t n) {
    unsigned lacing;
    size_t at = 3, nframes, i;
    size_t sizes[256];
    if (n < 4) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "urwany Block");
    lacing = (p[2] >> 1) & 3u;
    if (lacing == 0) return add_frame(w, p + at, n - at);
    nframes = (size_t)p[at++] + 1u;
    if (nframes > 256u) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "lacing");
    if (lacing == 2u) {
        size_t each = (n - at) / nframes;
        if (!each || each * nframes != n - at) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "lacing");
        for (i = 0; i < nframes; i++) {
            maktabasauti_result_t r = add_frame(w, p + at + i * each, each);
            if (r != MAKTABASAUTI_OK) return r;
        }
        return MAKTABASAUTI_OK;
    }
    {
        size_t total = 0;
        if (lacing == 1u) {
            for (i = 0; i + 1u < nframes; i++) {
                size_t s = 0;
                uint8_t b;
                do {
                    if (at >= n) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "lacing");
                    b = p[at++];
                    s += b;
                } while (b == 255u);
                sizes[i] = s;
                total += s;
            }
        } else {
            mm_t m;
            uint64_t v;
            int64_t prev = 0;
            m.p = p;
            m.n = n;
            m.at = at;
            for (i = 0; i + 1u < nframes; i++) {
                const size_t start = m.at;
                unsigned len = 1;
                uint8_t mask = 0x80u;
                if (!mm_vint(&m, &v, 0)) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "lacing");
                while (len <= 8u && !(p[start] & mask)) { len++; mask >>= 1; }
                if (i == 0) prev = (int64_t)v;
                else prev += (int64_t)v - ((int64_t)1 << (7u * len - 1u)) + 1;
                if (prev < 0 || (uint64_t)prev > n || (size_t)prev > n - total) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "lacing");
                sizes[i] = (size_t)prev;
                total += (size_t)prev;
            }
            at = m.at;
        }
        if (total > n - at) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "lacing");
        sizes[nframes - 1u] = n - at - total;
        for (i = 0; i < nframes; i++) {
            maktabasauti_result_t r = add_frame(w, p + at, sizes[i]);
            if (r != MAKTABASAUTI_OK) return r;
            at += sizes[i];
        }
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t parse_head(Webm *w, const uint8_t *h, size_t n) {
    if (n < 19u || memcmp(h, "OpusHead", 8) != 0) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, "brak OpusHead");
    if ((h[8] >> 4) != 0) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "wersja OpusHead");
    w->channels = h[9];
    w->preskip = (uint32_t)h[10] | ((uint32_t)h[11] << 8);
    w->input_rate = (uint32_t)h[12] | ((uint32_t)h[13] << 8) | ((uint32_t)h[14] << 16) | ((uint32_t)h[15] << 24);
    w->gain_q8 = (int16_t)((uint32_t)h[16] | ((uint32_t)h[17] << 8));
    w->family = h[18];
    if (w->channels < 1) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "zero kanalow");
    if (w->family == 0) {
        if (w->channels > 2) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "rodzina 0: najwyzej 2 kanaly");
        w->streams = 1;
        w->coupled = w->channels == 2;
        w->map[0] = 0;
        w->map[1] = 1;
    } else if (w->family == 1 || w->family == 255) {
        int mi, nch = w->channels, nb;
        if (w->family == 1 && nch > 8) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "odwzorowanie kanalow rodziny 1/255");
        if (n < (size_t)(21 + nch)) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, "brak OpusHead");
        w->streams = h[19];
        w->coupled = h[20];
        memcpy(w->map, h + 21, (size_t)nch);
        if (w->streams < 1 || w->coupled > w->streams || w->streams + w->coupled > 255)
            return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "odwzorowanie kanalow rodziny 1/255");
        nb = w->streams + w->coupled;
        for (mi = 0; mi < nch; mi++) {
            if (w->map[mi] == 255) continue;
            if (w->map[mi] >= (unsigned)nb)
                return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "odwzorowanie kanalow rodziny 1/255");
        }
    } else {
        return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "odwzorowanie kanalow rodziny 1/255");
    }
    return MAKTABASAUTI_OK;
}

static int parse_track(Webm *w, const uint8_t *p, size_t n) {
    mm_t m;
    uint32_t id;
    const uint8_t *dp;
    size_t ds;
    int unk;
    uint64_t number = 0;
    unsigned type = 0;
    char codec[16];
    const uint8_t *priv = NULL;
    size_t priv_len = 0;
    int encoded = 0;
    uint64_t delay = 0;
    int have_delay = 0;
    memset(codec, 0, sizeof codec);
    m.p = p;
    m.n = n;
    m.at = 0;
    while (m.at < m.n) {
        if (!mm_next(&m, &id, &dp, &ds, &unk)) return 0;
        if (unk) return 0;
        switch (id) {
        case 0xD7: number = be_uint(dp, ds); break;
        case 0x83: type = (unsigned)be_uint(dp, ds); break;
        case 0x86: {
            size_t k = ds < sizeof codec - 1u ? ds : sizeof codec - 1u;
            memcpy(codec, dp, k);
            codec[k] = 0;
            break;
        }
        case 0x63A2: priv = dp; priv_len = ds; break;
        case 0x6D80: encoded = 1; break;
        case 0x56AA: delay = be_uint(dp, ds); have_delay = 1; break;
        default: break;
        }
    }
    if (type != 2u || memcmp(codec, "A_OPUS", 6) != 0) return 0;
    if (encoded || !priv || !priv_len) return -1;
    if (parse_head(w, priv, priv_len) != MAKTABASAUTI_OK) return -1;
    if (have_delay) w->preskip = (uint32_t)ns_to_samp(delay);
    w->track_no = number;
    w->have_track = 1;
    return 1;
}

static maktabasauti_result_t take_block(Webm *w, const uint8_t *p, size_t n) {
    uint64_t tnum;
    unsigned tl = 1;
    uint8_t mask = 0x80u;
    if (n < 4) return MAKTABASAUTI_OK;
    if (!p[0]) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "numer sciezki");
    while (tl <= 8u && !(p[0] & mask)) { tl++; mask >>= 1; }
    if (tl > 8u || tl >= n) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "numer sciezki");
    tnum = p[0] & (uint8_t)(mask - 1u);
    {
        unsigned i;
        for (i = 1; i < tl; i++) tnum = (tnum << 8) | p[i];
    }
    if (tnum != w->track_no) return MAKTABASAUTI_OK;
    return block_frames(w, p + tl, n - tl);
}

static int fold_ascii(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (int)(c - 'A' + 'a') : (int)c;
}

static int field_is(const char *field, const char *key) {
    size_t i = 0;
    if (!key || !key[0] || !field) return 0;
    for (; key[i]; i++)
        if (fold_ascii((unsigned char)field[i]) != fold_ascii((unsigned char)key[i])) return 0;
    return field[i] == '=';
}

static int has_field(const Webm *w, const char *key) {
    int i;
    if (!w->cmt) return 0;
    for (i = 0; i < w->ncmt; i++)
        if (w->cmt[i] && field_is(w->cmt[i], key)) return 1;
    return 0;
}

static maktabasauti_result_t write_tag(char *buf, size_t cap, size_t *needed, const char *s) {
    size_t n = strlen(s) + 1u;
    if (needed) *needed = n;
    if (!buf || cap < n) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buf, s, n);
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t add_cmt(Webm *w, const uint8_t *name, size_t nlen, const uint8_t *val, size_t vlen) {
    const maktabasauti_host_t *h = w->host;
    char *s;
    size_t tot;
    while (nlen && name[nlen - 1u] == 0) nlen--;
    while (vlen && val[vlen - 1u] == 0) vlen--;
    if (!nlen) return MAKTABASAUTI_OK;
    if (nlen > 256u * 1024u || vlen > 256u * 1024u || nlen + 1u + vlen >= 256u * 1024u) return MAKTABASAUTI_OK;
    if (w->ncmt >= 4096) return MAKTABASAUTI_OK;
    if (!w->cmt) {
        w->cmt = (char **)h->alloc(h->user, 8u * sizeof(char *));
        if (!w->cmt) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        memset(w->cmt, 0, 8u * sizeof(char *));
    } else if (w->ncmt >= 8 && (w->ncmt & (w->ncmt - 1)) == 0) {
        char **grown = (char **)h->realloc(h->user, w->cmt, (size_t)w->ncmt * 2u * sizeof(char *));
        if (!grown) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        w->cmt = grown;
    }
    tot = nlen + 1u + vlen + 1u;
    s = (char *)h->alloc(h->user, tot);
    if (!s) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
    memcpy(s, name, nlen);
    s[nlen] = '=';
    if (vlen) memcpy(s + nlen + 1u, val, vlen);
    s[nlen + 1u + vlen] = 0;
    w->cmt[w->ncmt++] = s;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t parse_simple(Webm *w, const uint8_t *p, size_t n) {
    mm_t m;
    uint32_t id;
    const uint8_t *dp, *name = NULL, *str = NULL;
    size_t ds, nlen = 0, slen = 0;
    int unk;
    maktabasauti_result_t r;
    m.p = p;
    m.n = n;
    m.at = 0;
    while (m.at < m.n) {
        if (!mm_next(&m, &id, &dp, &ds, &unk) || unk) break;
        if (id == 0x45A3u) {
            name = dp;
            nlen = ds;
        } else if (id == 0x4487u) {
            str = dp;
            slen = ds;
        }
    }
    if (name && nlen && str) {
        r = add_cmt(w, name, nlen, str, slen);
        if (r != MAKTABASAUTI_OK) return r;
    }
    m.at = 0;
    while (m.at < m.n) {
        if (!mm_next(&m, &id, &dp, &ds, &unk) || unk) break;
        if (id == 0x67C8u) {
            r = parse_simple(w, dp, ds);
            if (r != MAKTABASAUTI_OK) return r;
        }
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t parse_mkv_tags(Webm *w, const uint8_t *p, size_t n) {
    mm_t m;
    uint32_t id;
    const uint8_t *dp;
    size_t ds;
    int unk;
    m.p = p;
    m.n = n;
    m.at = 0;
    while (m.at < m.n) {
        maktabasauti_result_t r;
        if (!mm_next(&m, &id, &dp, &ds, &unk) || unk) break;
        if (id == 0x67C8u) {
            r = parse_simple(w, dp, ds);
            if (r != MAKTABASAUTI_OK) return r;
        } else if (id == 0x7373u) {
            r = parse_mkv_tags(w, dp, ds);
            if (r != MAKTABASAUTI_OK) return r;
        }
    }
    return MAKTABASAUTI_OK;
}

static void trim_live(Webm *w);
static maktabasauti_result_t live_more(Webm *w);

static maktabasauti_result_t demux(Webm *w) {
    mm_t m;
    uint32_t id;
    const uint8_t *dp;
    size_t ds;
    int unk;
    m.p = w->file;
    m.n = w->file_n;
    m.at = w->demux_pos;
    if (!w->ts_scale) w->ts_scale = 1000000ull;
    while (m.at < m.n) {
        size_t saved = m.at;
        if (!mm_next(&m, &id, &dp, &ds, &unk)) {
            mm_t h;
            uint64_t hid, hsz;
            m.at = saved;
            h = m;
            if (mm_vint(&h, &hid, 1) && mm_vint(&h, &hsz, 0)
                && (hid == 0x18538067ull || hid == 0x1F43B675ull || hid == 0x1549A966ull)) {
                m.at = h.at;
                continue;
            }
            w->demux_pos = saved;
            if (w->live && !w->pull_eof) { trim_live(w); return MAKTABASAUTI_OK; }
            if (w->have_track && w->pkt_n) break;
            return oerr(w, MAKTABASAUTI_E_TRUNCATED, "urwany EBML");
        }
        if (id == 0x18538067u || id == 0x1F43B675u || id == 0xA0 || id == 0x1549A966u) {
            m.at = (size_t)(dp - m.p);
            continue;
        }
        if (unk) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "nieznany rozmiar EBML");
        if (id == 0x2AD7B1u) {
            uint64_t sc = be_uint(dp, ds);
            if (sc) w->ts_scale = sc;
            continue;
        }
        if (id == 0x1654AE6Bu) {
            mm_t t;
            uint32_t eid;
            const uint8_t *ep;
            size_t es;
            int u2;
            t.p = dp;
            t.n = ds;
            t.at = 0;
            while (t.at < t.n) {
                if (!mm_next(&t, &eid, &ep, &es, &u2) || u2) break;
                if (eid == 0xAE && !w->have_track) {
                    int r = parse_track(w, ep, es);
                    if (r < 0) return w->pend ? w->pend : oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "sciezka Opus");
                }
            }
            continue;
        }
        if (id == 0xA3 || id == 0xA1) {
            maktabasauti_result_t r;
            if (!w->have_track) continue;
            if (ds < 4u || ds > ((size_t)1 << 24)) continue;
            r = take_block(w, dp, ds);
            if (r != MAKTABASAUTI_OK) return r;
            continue;
        }
        if (id == 0x75A2) {
            int64_t d = be_int(dp, ds);
            if (d > 0) w->discard = (uint32_t)ns_to_samp((uint64_t)d);
            continue;
        }
        if (id == 0x7BA9) {
            if (!has_field(w, "TITLE")) {
                maktabasauti_result_t r = add_cmt(w, (const uint8_t *)"TITLE", 5, dp, ds);
                if (r != MAKTABASAUTI_OK) return r;
            }
            continue;
        }
        if (id == 0x1254C367u) {
            maktabasauti_result_t r = parse_mkv_tags(w, dp, ds);
            if (r != MAKTABASAUTI_OK) return r;
            continue;
        }
    }
    w->demux_pos = m.at;
    if (w->live) trim_live(w);
    if (!w->live && (!w->have_track || !w->pkt_n)) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, "brak sciezki A_OPUS");
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t finish_pkts(Webm *w) {
    size_t i, i0 = w->done_pkts;
    uint64_t pos = 0;
    if (i0 && i0 <= w->pkt_n) {
        WPkt *prev = &w->pkts[i0 - 1u];
        pos = prev->start + (uint64_t)prev->dur;
    } else if (!i0 && w->dur_total)
        pos = w->dur_total;
    for (i = i0; i < w->pkt_n; i++) {
        WPkt *p = &w->pkts[i];
        const uint8_t *q;
        size_t rem;
        int silk = 0, s, n_out = -1;
        if (!p->len) {
            pos = p->start + (uint64_t)p->dur;
            continue;
        }
        q = w->blob + p->off;
        rem = p->len;
        for (s = 0; s < w->streams; s++) {
            SautiOpusPacket pk;
            int n, self = s < w->streams - 1;
            if (!sauti_opus_packet_parse_asm(q, rem, self, &pk)) { n_out = -1; break; }
            n = pk.frames * pk.frame_samples;
            if (n_out < 0) n_out = n;
            else if (n != n_out) { n_out = -1; break; }
            if ((pk.toc >> 3) < 16) silk = 1;
            if (pk.consumed > rem) { n_out = -1; break; }
            q += pk.consumed;
            rem -= pk.consumed;
        }
        p->dur = n_out < 0 ? 0u : (unsigned)n_out;
        p->start = pos;
        pos += p->dur;
        if (silk) w->has_silk = 1;
    }
    w->done_pkts = w->pkt_n;
    w->dur_total = pos;
    {
        uint64_t trim = (uint64_t)w->preskip + (uint64_t)w->discard;
        if (w->live && !w->pull_eof && !w->discard) w->total = MAKTABASAUTI_UNKNOWN_LENGTH;
        else w->total = pos > trim ? pos - trim : 0;
    }
    return MAKTABASAUTI_OK;
}

static unsigned out_ch(const Webm *w) {
    return (w->downmix && w->channels > 2) ? 2u : (unsigned)w->channels;
}

static const float dm_coef[6][8][2] = {
    {{1.f, 0.f}, {0.7071067811865476f, 0.7071067811865476f}, {0.f, 1.f}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}},
    {{1.f, 0.f}, {0.f, 1.f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0, 0}, {0, 0}, {0, 0}, {0, 0}},
    {{1.f, 0.f}, {0.7071067811865476f, 0.7071067811865476f}, {0.f, 1.f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0, 0}, {0, 0}, {0, 0}},
    {{1.f, 0.f}, {0.7071067811865476f, 0.7071067811865476f}, {0.f, 1.f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0.5f, 0.5f}, {0, 0}, {0, 0}},
    {{1.f, 0.f}, {0.7071067811865476f, 0.7071067811865476f}, {0.f, 1.f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0, 0}},
    {{1.f, 0.f}, {0.7071067811865476f, 0.7071067811865476f}, {0.f, 1.f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0.7071067811865476f, 0.f}, {0.f, 0.7071067811865476f}, {0.5f, 0.5f}}
};

static void downmix_pcm(Webm *w, int n) {
    int ch = w->channels, t, c;
    float *pcm = w->pcm;
    if (!w->downmix || ch <= 2 || n <= 0 || !pcm) return;
    if (w->family == 1 && ch >= 3 && ch <= 8) {
        const float (*cf)[2] = dm_coef[ch - 3];
        for (t = 0; t < n; t++) {
            float l = 0.f, r = 0.f;
            for (c = 0; c < ch; c++) {
                float x = pcm[t * ch + c];
                l += x * cf[c][0];
                r += x * cf[c][1];
            }
            pcm[t * 2] = l;
            pcm[t * 2 + 1] = r;
        }
        return;
    }
    {
        int nL = 0, nR = 0;
        float sL, sR;
        for (c = 0; c < ch; c++) {
            if (w->map[c] == 255) continue;
            if (c & 1) nR++; else nL++;
        }
        sL = nL ? 1.f / sqrtf((float)nL) : 0.f;
        sR = nR ? 1.f / sqrtf((float)nR) : 0.f;
        for (t = 0; t < n; t++) {
            float l = 0.f, r = 0.f;
            for (c = 0; c < ch; c++) {
                float x;
                if (w->map[c] == 255) continue;
                x = pcm[t * ch + c];
                if (c & 1) r += x * sR; else l += x * sL;
            }
            pcm[t * 2] = l;
            pcm[t * 2 + 1] = r;
        }
    }
}

static void mix_stream(Webm *w, int s, int n, int sch) {
    int c, t;
    for (c = 0; c < w->channels; c++) {
        unsigned idx = w->map[c];
        int stream, ch;
        if (idx == 255) continue;
        if (idx < (unsigned)(w->coupled * 2)) { stream = (int)(idx / 2u); ch = (int)(idx % 2u); }
        else { stream = w->coupled + (int)(idx - (unsigned)(w->coupled * 2)); ch = 0; }
        if (stream != s) continue;
        for (t = 0; t < n; t++) w->pcm[t * w->channels + c] = w->pcm_ms[t * sch + ch];
    }
}

static int decode_ms(Webm *w, const uint8_t *data, size_t len) {
    const uint8_t *p = data;
    size_t remain = len;
    int n_out = -1;
    int s;
    if (!w->decs || !w->pcm_ms || !w->pcm) return 0;
    for (s = 0; s < w->streams; s++) {
        SautiOpusPacket pk;
        int n, self = s < w->streams - 1, sch = s < w->coupled ? 2 : 1;
        if (!sauti_opus_packet_parse_asm(p, remain, self, &pk)) return 0;
        n = sauti_opus_decoder_decode_asm(w->decs[s], &pk, w->pcm_ms);
        if (n <= 0) return 0;
        if (n_out < 0) {
            n_out = n;
            memset(w->pcm, 0, (size_t)n * (size_t)w->channels * sizeof(float));
        } else if (n != n_out) return 0;
        mix_stream(w, s, n_out, sch);
        if (pk.consumed > remain) return 0;
        p += pk.consumed;
        remain -= pk.consumed;
    }
    return n_out < 0 ? 0 : n_out;
}

static void rewind_w(Webm *w, size_t first, uint64_t skip) {
    unsigned i;
    if (w->decs) {
        for (i = 0; i < w->nstreams; i++) if (w->decs[i]) sauti_opus_decoder_reset_asm(w->decs[i]);
    } else if (w->dec) sauti_opus_decoder_reset_asm(w->dec);
    w->pkt_i = first;
    w->skip_left = skip;
    w->pcm_n = w->pcm_i = 0;
    w->pend = MAKTABASAUTI_OK;
    w->gain = sauti_opus_ogg_gain_of_asm(w->gain_q8);
}

static maktabasauti_result_t setup(Webm *w) {
    unsigned sig = ((unsigned)w->streams << 16) | (unsigned)w->coupled;
    int s;
    if (!w->decs || w->dec_channels != sig) {
        if (w->decs) {
            unsigned i;
            for (i = 0; i < w->nstreams; i++) if (w->decs[i]) sauti_opus_decoder_free_asm(w->decs[i]);
            w->host->free(w->host->user, w->decs);
            w->decs = NULL;
            w->dec = NULL;
        }
        if (w->streams < 1) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        w->nstreams = (unsigned)w->streams;
        w->decs = (SautiOpusDecoder **)w->host->alloc(w->host->user, sizeof(SautiOpusDecoder *) * (size_t)w->streams);
        if (!w->decs) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        memset(w->decs, 0, sizeof(SautiOpusDecoder *) * (size_t)w->streams);
        for (s = 0; s < w->streams; s++) {
            w->decs[s] = sauti_opus_decoder_new_asm(s < w->coupled ? 2u : 1u, &w->mem);
            if (!w->decs[s]) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        }
        w->dec = w->decs[0];
        w->dec_channels = sig;
    }
    w->out_pos = 0;
    rewind_w(w, 0, w->preskip);
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_webm_produce_asm(Webm *w) {
    for (;;) {
        WPkt *p;
        SautiOpusPacket pk;
        int n;
        size_t skip;
        if (w->live) trim_live(w);
        if (w->pkt_i >= w->pkt_n) {
            if (w->live && !w->pull_eof) {
                maktabasauti_result_t r = live_more(w);
                if (r == MAKTABASAUTI_E_WOULD_BLOCK) return r;
                if (r != MAKTABASAUTI_OK && r != MAKTABASAUTI_EOF) return r;
                continue;
            }
            return MAKTABASAUTI_EOF;
        }
        p = &w->pkts[w->pkt_i];
        if (!p->dur) { w->pkt_i++; continue; }
        w->pkt_i++;
        if (w->family != 0) n = decode_ms(w, w->blob + p->off, p->len);
        else {
            if (!sauti_opus_packet_parse_asm(w->blob + p->off, p->len, 0, &pk)) continue;
            n = sauti_opus_decoder_decode_asm(w->dec, &pk, w->pcm);
        }
        if (n <= 0) return oerr(w, MAKTABASAUTI_E_CORRUPT_DATA, "pakiet Opus nie daje sie zdekodowac");
        sauti_opus_ogg_apply_gain_asm(w->pcm, (size_t)n * (size_t)w->channels, w->gain);
        downmix_pcm(w, n);
        skip = (size_t)n < w->skip_left ? (size_t)n : (size_t)w->skip_left;
        w->skip_left -= skip;
        w->pcm_i = skip;
        w->pcm_n = (size_t)n;
        if (w->pcm_i < w->pcm_n) return MAKTABASAUTI_OK;
    }
}

void sauti_opus_webm_fill_info_asm(const Webm *w, maktabasauti_stream_info_t *info) {
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = 48000;
    info->channels = out_ch(w);
    info->flags = w->live
        ? (MAKTABASAUTI_STREAM_LIVE | MAKTABASAUTI_STREAM_VBR | MAKTABASAUTI_STREAM_GAPLESS_TRIMMED)
        : (MAKTABASAUTI_STREAM_SEEKABLE | MAKTABASAUTI_STREAM_VBR | MAKTABASAUTI_STREAM_GAPLESS_TRIMMED);
    info->channel_mask = info->channels == 1 ? MAKTABASAUTI_LAYOUT_MONO : info->channels == 2 ? MAKTABASAUTI_LAYOUT_STEREO : 0;
    info->native_format = MAKTABASAUTI_FORMAT_F32;
    info->total_frames = w->live ? MAKTABASAUTI_UNKNOWN_LENGTH : w->total;
    info->priming_frames = w->preskip;
    info->end_padding_frames = w->live ? 0u : w->discard;
    if (!w->live && w->dur_total && w->file_n)
        info->bitrate = (uint32_t)((w->file_n * 8ull * 48000ull) / w->dur_total);
    memcpy(info->codec_name, "opus", 5);
    memcpy(info->codec_profile, "Opus", 5);
    memcpy(info->container_name, "webm", 5);
}

static void trim_live(Webm *w) {
    size_t i, keep, min_off, n;
    if (!w->live) return;
    if (w->demux_pos) {
        size_t pos = w->demux_pos;
        if (pos > w->file_n) pos = w->file_n;
        n = w->file_n - pos;
        if (pos && w->file) {
            if (n) memmove(w->file, w->file + pos, n);
            w->file_n = n;
            w->demux_pos = 0;
        }
    }
    keep = w->pkt_i;
    min_off = w->blob_n;
    for (i = keep; i < w->pkt_n; i++) {
        if (w->pkts[i].len && w->pkts[i].off < min_off) min_off = w->pkts[i].off;
    }
    if (min_off >= w->blob_n) w->blob_n = 0;
    else if (min_off > 0 && w->blob) {
        n = w->blob_n - min_off;
        if (n) memmove(w->blob, w->blob + min_off, n);
        w->blob_n = n;
        for (i = keep; i < w->pkt_n; i++) {
            if (w->pkts[i].off >= min_off) w->pkts[i].off -= min_off;
        }
    }
    for (i = 0; i < keep && i < w->pkt_n; i++) {
        w->pkts[i].off = 0;
        w->pkts[i].len = 0;
    }
    /* Drop consumed WPkt rows so the live table stays O(cluster). */
    if (w->pkt_i && w->pkts) {
        size_t drop = w->pkt_i, rest = w->pkt_n > drop ? w->pkt_n - drop : 0;
        if (rest) memmove(w->pkts, w->pkts + drop, rest * sizeof(WPkt));
        w->pkt_n = rest;
        w->pkt_i = 0;
        if (w->done_pkts >= drop) w->done_pkts -= drop;
        else w->done_pkts = 0;
    }
}

static int is_live(const maktabasauti_host_t *h, maktabasauti_reader_t *rd) {
    uint32_t fl;
    if (!h || h->struct_size < 112u || !h->input_flags) return 0;
    fl = h->input_flags(h->user, rd);
    return (fl & MAKTABASAUTI_INPUT_SEEKABLE) == 0;
}

static maktabasauti_result_t pull(Webm *w) {
    const maktabasauti_host_t *h = w->host;
    uint8_t *buf = w->file;
    size_t cap = w->file_cap, len = w->file_n;
    int64_t n;
    if (w->pull_eof) return MAKTABASAUTI_EOF;
    if (!buf) {
        cap = 4096;
        buf = (uint8_t *)h->alloc(h->user, cap);
        if (!buf) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        w->file = buf;
        w->file_cap = cap;
    }
    if (len == cap) {
        size_t ncap = cap * 2u;
        uint8_t *grown;
        if (len >= W_MAX_FILE || ncap < cap) return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "plik ponad limit");
        grown = (uint8_t *)h->realloc(h->user, buf, ncap);
        if (!grown) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        w->file = buf = grown;
        w->file_cap = cap = ncap;
    }
    n = h->read(h->user, w->rd, buf + len, cap - len);
    if (n < 0) {
        if ((maktabasauti_result_t)n == MAKTABASAUTI_E_WOULD_BLOCK) return MAKTABASAUTI_E_WOULD_BLOCK;
        return oerr(w, (maktabasauti_result_t)n, "odczyt");
    }
    if (n == 0) { w->pull_eof = 1; return MAKTABASAUTI_EOF; }
    w->file_n = len + (size_t)n;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t live_more(Webm *w) {
    maktabasauti_result_t r = pull(w);
    if (r == MAKTABASAUTI_E_WOULD_BLOCK) return r;
    if (r != MAKTABASAUTI_OK && r != MAKTABASAUTI_EOF) return r;
    r = demux(w);
    if (r != MAKTABASAUTI_OK) return r;
    return finish_pkts(w);
}

static maktabasauti_result_t load_file(Webm *w, maktabasauti_reader_t *rd) {
    const maktabasauti_host_t *h = w->host;
    size_t cap = 4096, len = 0;
    uint8_t *buf = (uint8_t *)h->alloc(h->user, cap);
    if (!buf) return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
    for (;;) {
        int64_t n;
        if (len == cap) {
            size_t ncap = cap * 2u;
            uint8_t *grown;
            if (len >= W_MAX_FILE) { h->free(h->user, buf); return oerr(w, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "plik ponad limit"); }
            grown = (uint8_t *)h->realloc(h->user, buf, ncap);
            if (!grown) { h->free(h->user, buf); return oerr(w, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci"); }
            buf = grown;
            cap = ncap;
        }
        n = h->read(h->user, rd, buf + len, cap - len);
        if (n < 0) { h->free(h->user, buf); return oerr(w, (maktabasauti_result_t)n, "odczyt"); }
        if (n == 0) break;
        len += (size_t)n;
    }
    if (!len) { h->free(h->user, buf); return oerr(w, MAKTABASAUTI_E_TRUNCATED, "pusty odczyt"); }
    w->file = buf;
    w->file_n = len;
    w->file_cap = cap;
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_webm_read_asm(void *state, void *dst, size_t dst_frames, size_t *frames) {
    Webm *w = (Webm *)state;
    float *out = (float *)dst;
    size_t done = 0;
    *frames = 0;
    if (w->pend != MAKTABASAUTI_OK) return w->pend;
    while (done < dst_frames) {
        size_t have, take, ch = (size_t)out_ch(w);
        if (w->pcm_i >= w->pcm_n) {
            maktabasauti_result_t r;
            if (w->total != MAKTABASAUTI_UNKNOWN_LENGTH && w->out_pos >= w->total) {
                if (done) { *frames = done; return MAKTABASAUTI_OK; }
                return MAKTABASAUTI_EOF;
            }
            r = sauti_opus_webm_produce_asm(w);
            if (r == MAKTABASAUTI_EOF) {
                if (done) { *frames = done; return MAKTABASAUTI_OK; }
                return r;
            }
            if (r != MAKTABASAUTI_OK) {
                if (r == MAKTABASAUTI_E_WOULD_BLOCK) {
                    if (done) { *frames = done; return MAKTABASAUTI_OK; }
                    return r;
                }
                w->pend = r;
                if (done) { *frames = done; return MAKTABASAUTI_OK; }
                return r;
            }
            continue;
        }
        have = w->pcm_n - w->pcm_i;
        if (w->total != MAKTABASAUTI_UNKNOWN_LENGTH && (uint64_t)have > w->total - w->out_pos)
            have = (size_t)(w->total - w->out_pos);
        take = dst_frames - done;
        if (take > have) take = have;
        memcpy(out + done * ch, w->pcm + w->pcm_i * ch, take * ch * sizeof(float));
        w->pcm_i += take;
        w->out_pos += take;
        done += take;
        if (w->total != MAKTABASAUTI_UNKNOWN_LENGTH && w->out_pos >= w->total) w->pcm_i = w->pcm_n;
    }
    *frames = done;
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_webm_seek_asm(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    Webm *w = (Webm *)state;
    uint64_t target, from;
    size_t lo, hi, i0;
    (void)flags;
    if (w->live) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (frame > w->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    target = frame + w->preskip;
    {
        uint64_t preroll = w->has_silk ? W_PREROLL_SILK : W_PREROLL_CELT;
        from = target > preroll ? target - preroll : 0;
    }
    lo = 0;
    hi = w->pkt_n;
    i0 = 0;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2u;
        if (w->pkts[mid].start <= from) { i0 = mid; lo = mid + 1; }
        else hi = mid;
    }
    if (i0 >= w->pkt_n && w->pkt_n) i0 = w->pkt_n - 1;
    w->out_pos = frame;
    rewind_w(w, i0, target > w->pkts[i0].start ? target - w->pkts[i0].start : 0);
    if (actual) *actual = frame;
    return MAKTABASAUTI_OK;
}

void sauti_opus_webm_free_all_asm(Webm *w) {
    const maktabasauti_host_t *h;
    if (!w) return;
    h = w->host;
    if (w->decs) {
        unsigned di;
        for (di = 0; di < w->nstreams; di++) if (w->decs[di]) sauti_opus_decoder_free_asm(w->decs[di]);
        h->free(h->user, w->decs);
    } else if (w->dec) sauti_opus_decoder_free_asm(w->dec);
    if (w->pcm_ms) h->free(h->user, w->pcm_ms);
    if (w->pcm) h->free(h->user, w->pcm);
    if (w->file) h->free(h->user, w->file);
    if (w->blob) h->free(h->user, w->blob);
    if (w->pkts) h->free(h->user, w->pkts);
    if (w->cmt) {
        int i;
        for (i = 0; i < w->ncmt; i++) if (w->cmt[i]) h->free(h->user, w->cmt[i]);
        h->free(h->user, w->cmt);
    }
    h->free(h->user, w);
}

maktabasauti_result_t sauti_opus_webm_open_asm(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                             maktabasauti_stream_info_t *info, void **state) {
    Webm *w;
    maktabasauti_result_t r;
    int maxch;
    (void)self;
    *state = NULL;
    if (!host || !host->alloc || !host->free || !host->read || !host->realloc || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    w = (Webm *)host->alloc(host->user, sizeof *w);
    if (!w) return MAKTABASAUTI_E_NO_MEMORY;
    memset(w, 0, sizeof *w);
    w->host = host;
    w->mem.alloc = sauti_opus_ogg_host_alloc;
    w->mem.release = sauti_opus_ogg_host_free;
    w->mem.user = (void *)host;
    w->rd = reader;
    w->live = is_live(host, reader);
    if (host->struct_size >= 96u && host->option) {
        const char *v = host->option(host->user, "opus.downmix");
        if (v && (!strcmp(v, "stereo") || !strcmp(v, "on") || !strcmp(v, "1") || !strcmp(v, "2"))) w->downmix = 1;
    }
    if (w->live) {
        for (;;) {
            r = live_more(w);
            if (r == MAKTABASAUTI_E_WOULD_BLOCK) { sauti_opus_webm_free_all_asm(w); return r; }
            if (r != MAKTABASAUTI_OK && r != MAKTABASAUTI_EOF) { sauti_opus_webm_free_all_asm(w); return r; }
            if (w->have_track && w->pkt_n) break;
            if (w->pull_eof) { sauti_opus_webm_free_all_asm(w); return oerr(w, MAKTABASAUTI_E_TRUNCATED, "brak sciezki A_OPUS"); }
        }
    } else {
        r = load_file(w, reader);
        if (r != MAKTABASAUTI_OK) { host->free(host->user, w); return r; }
        r = demux(w);
        if (r != MAKTABASAUTI_OK) { sauti_opus_webm_free_all_asm(w); return r; }
        r = finish_pkts(w);
        if (r != MAKTABASAUTI_OK) { sauti_opus_webm_free_all_asm(w); return r; }
    }
    maxch = w->channels;
    if (maxch < 1) { sauti_opus_webm_free_all_asm(w); return MAKTABASAUTI_E_NO_MEMORY; }
    w->pcm = (float *)host->alloc(host->user, sizeof(float) * 5760u * (unsigned)maxch);
    if (!w->pcm) { sauti_opus_webm_free_all_asm(w); return MAKTABASAUTI_E_NO_MEMORY; }
    w->pcm_ms = (float *)host->alloc(host->user, sizeof(float) * 5760u * 2u);
    if (!w->pcm_ms) { sauti_opus_webm_free_all_asm(w); return MAKTABASAUTI_E_NO_MEMORY; }
    r = setup(w);
    if (r != MAKTABASAUTI_OK) { sauti_opus_webm_free_all_asm(w); return r; }
    sauti_opus_webm_fill_info_asm(w, info);
    *state = w;
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_webm_reset_asm(void *state) {
    Webm *w = (Webm *)state;
    if (w->live) return MAKTABASAUTI_E_NOT_SEEKABLE;
    w->out_pos = 0;
    rewind_w(w, 0, w->preskip);
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_webm_flush_asm(void *state) {
    ((Webm *)state)->pend = MAKTABASAUTI_OK;
    return MAKTABASAUTI_OK;
}

maktabasauti_result_t sauti_opus_webm_get_tag_asm(const void *state, const char *key, char *buf, size_t cap, size_t *needed) {
    const Webm *w = (const Webm *)state;
    int i;
    if (!w || !key) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    if (!w->cmt) return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
    for (i = 0; i < w->ncmt; i++) {
        const char *eq;
        if (!w->cmt[i]) continue;
        eq = strchr(w->cmt[i], '=');
        if (!eq || !field_is(w->cmt[i], key)) continue;
        return write_tag(buf, cap, needed, eq + 1);
    }
    return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
}

const char *sauti_opus_webm_last_error_asm(const void *state) {
    return state ? ((const Webm *)state)->err : NULL;
}

maktabasauti_result_t sauti_opus_webm_get_info_asm(const void *state, maktabasauti_stream_info_t *info) {
    if (!state || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    sauti_opus_webm_fill_info_asm((const Webm *)state, info);
    return MAKTABASAUTI_OK;
}

void sauti_opus_webm_close_asm(void *state) {
    if (state) sauti_opus_webm_free_all_asm((Webm *)state);
}
