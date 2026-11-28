/* MaktabaSauti module: Ogg Opus (RFC 7845) decoding to 48 kHz float PCM.  The Opus decoder itself (RFC 6716) is sauti_opus_decoder.c and friends; this file is the container: Ogg
 * pages (tolerant like libogg + opusfile: damaged or foreign pages are skipped), OpusHead / OpusTags, chained streams, pre-skip and end trimming from the granule positions, the output
 * gain of the header and seeking with the 80 ms pre-roll.  The whole file is read at open (like the Vorbis module). */
#include "maktabasauti/maktabasauti_codec.h"
#include "sauti_opus_decoder.h"
#include <stdint.h>
#include <string.h>

#define O_MAX_FILE ((size_t)1 << 31)
#define O_MAX_PKT 2000000u
#define O_MAX_LINKS 256
#define O_MAX_PKT_BYTES (1275u * 48u + 4096u)
#define O_PREROLL_CELT 24000u       /* RFC 7845 asks for 80 ms; the energy prediction and the post-filter of CELT converge only to a few 1e-3 in that time, 500 ms gives the continuous result */
#define O_PREROLL_SILK 480000u      /* SILK keeps state much longer (cold starts were measured to need up to 1.3 s of 60 ms packets before the output is bit exact): 10 s, decoding runs at 200 - 1000 x real time */

typedef struct {
    size_t off;
    uint32_t len;
    int64_t granule;
    int has_g;
    uint64_t start;          /* samples (48 kHz) before this packet within the link, from the TOC durations */
    uint32_t dur;            /* samples in the packet, 0 = invalid */
} Pkt;

typedef struct {
    size_t pkt0, npkt;       /* first packet after the headers is pkt0 + 2 */
    int channels, family, streams, coupled;
    uint8_t map[255];
    uint32_t preskip, input_rate;
    int32_t gain_q8;
    int missing_eos, holes;
    uint64_t total;          /* frames after the trimming */
    uint64_t dur_total;      /* samples of all packets */
    int64_t gp_start;        /* granule position before the first packet */
    char *vendor;
    char **cmt;
    int ncmt;
    uint32_t bitrate;
    int has_silk;            /* some packet is SILK or hybrid */
} Link;

typedef struct {
    const maktabasauti_host_t *host;
    uint8_t *file;
    size_t file_n;
    uint8_t *blob;
    size_t blob_n, blob_cap;
    Pkt *pkts;
    size_t pkt_n, pkt_cap;
    Link links[O_MAX_LINKS];
    int nlinks, link;
    SautiOpusMem mem;
    SautiOpusDecoder *dec;
    unsigned dec_channels;
    size_t pkt_i;            /* next packet to decode (index into pkts) */
    uint64_t out_pos;        /* frames delivered in this link */
    uint64_t skip_left;      /* samples still to discard: pre-skip and the part before a seek target */
    float *pcm;              /* decoded packet: up to 5760 samples */
    size_t pcm_n, pcm_i;
    float gain;
    maktabasauti_result_t pend;
    const char *err;
} Opus;

static maktabasauti_result_t oerr(Opus *o, maktabasauti_result_t r, const char *m) {
    o->err = m;
    return r;
}

static void *host_alloc(void *user, size_t n) { const maktabasauti_host_t *h = (const maktabasauti_host_t *)user; return h->alloc(h->user, n); }
static void host_free(void *user, void *p) { const maktabasauti_host_t *h = (const maktabasauti_host_t *)user; h->free(h->user, p); }

static void opus_free_all(Opus *o) {
    const maktabasauti_host_t *h;
    int i, k;
    if (!o) return;
    h = o->host;
    for (i = 0; i < o->nlinks; i++) {
        Link *L = &o->links[i];
        if (L->vendor) h->free(h->user, L->vendor);
        for (k = 0; k < L->ncmt; k++) if (L->cmt[k]) h->free(h->user, L->cmt[k]);
        if (L->cmt) h->free(h->user, L->cmt);
    }
    if (o->dec) sauti_opus_decoder_free(o->dec);
    if (o->pcm) h->free(h->user, o->pcm);
    if (o->file) h->free(h->user, o->file);
    if (o->blob) h->free(h->user, o->blob);
    if (o->pkts) h->free(h->user, o->pkts);
    h->free(h->user, o);
}

static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n) {
    size_t i;
    int b;
    for (i = 0; i < n; i++) {
        crc ^= (uint32_t)p[i] << 24;
        for (b = 0; b < 8; b++) crc = (crc & 0x80000000u) ? ((crc << 1) ^ 0x04C11DB7u) : (crc << 1);
    }
    return crc;
}

static int ogg_crc_ok(const uint8_t *page, size_t n, uint32_t stored) {
    uint8_t z[4] = {0, 0, 0, 0};
    uint32_t c;
    if (n < 26) return 0;
    c = crc_update(0, page, 22);
    c = crc_update(c, z, 4);
    c = crc_update(c, page + 26, n - 26);
    return c == stored;
}

static uint32_t rd_le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static int64_t rd_le64(const uint8_t *p) { return (int64_t)((uint64_t)rd_le32(p) | ((uint64_t)rd_le32(p + 4) << 32)); }
static uint32_t rd_le16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }

static int blob_add(Opus *o, const uint8_t *p, size_t n) {
    const maktabasauti_host_t *h = o->host;
    if (o->blob_n + n < o->blob_n) return -1;
    if (o->blob_n + n > o->blob_cap) {
        size_t nc = o->blob_cap ? o->blob_cap : 4096u;
        uint8_t *nb;
        while (nc < o->blob_n + n) {
            if (nc > (SIZE_MAX / 2u)) return -1;
            nc *= 2u;
        }
        nb = o->blob ? (uint8_t *)h->realloc(h->user, o->blob, nc) : (uint8_t *)h->alloc(h->user, nc);
        if (!nb) return -1;
        o->blob = nb;
        o->blob_cap = nc;
    }
    if (n) memcpy(o->blob + o->blob_n, p, n);
    o->blob_n += n;
    return 0;
}

static int add_pkt(Opus *o, size_t off, size_t len) {
    const maktabasauti_host_t *h = o->host;
    if (o->pkt_n >= O_MAX_PKT || len > O_MAX_PKT_BYTES) return -2;
    if (o->pkt_n == o->pkt_cap) {
        size_t nc = o->pkt_cap ? o->pkt_cap * 2u : 64u;
        Pkt *nb = o->pkts ? (Pkt *)h->realloc(h->user, o->pkts, nc * sizeof(Pkt)) : (Pkt *)h->alloc(h->user, nc * sizeof(Pkt));
        if (!nb) return -1;
        o->pkts = nb;
        o->pkt_cap = nc;
    }
    memset(&o->pkts[o->pkt_n], 0, sizeof(Pkt));
    o->pkts[o->pkt_n].off = off;
    o->pkts[o->pkt_n].len = (uint32_t)len;
    o->pkt_n++;
    return 0;
}

static int is_opus_head(const uint8_t *p, size_t n) { return n >= 19 && memcmp(p, "OpusHead", 8) == 0; }

static int page_is_opus_ident(const uint8_t *pg, uint32_t segs, size_t body_at) {
    uint32_t k, first = 0;
    for (k = 0; k < segs; k++) { first += pg[27 + k]; if (pg[27 + k] < 255u) break; }
    return is_opus_head(pg + body_at, first);
}

/* Ogg page layer; same tolerance rules as the Vorbis module.  Pages of other logical streams are ignored; a link starts at the BOS page of an OpusHead stream. */
static maktabasauti_result_t demux(Opus *o) {
    size_t pos = 0;
    int link = -1, expect_bos = 1, acc = 0, skipping = 0;
    size_t acc_off = 0, acc_len = 0;
    uint32_t serial = 0, seq = 0, ign[16];
    int nign = 0, cut = 0;
    if (o->file_n < 4 || memcmp(o->file, "OggS", 4) != 0) return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, "to nie Ogg");
    while (pos + 27 <= o->file_n) {
        const uint8_t *pg = o->file + pos;
        uint32_t segs, body = 0, k, stored, ser, pseq;
        size_t header, page_n;
        int flags, finished = -1, i, foreign = 0;
        int64_t granule;
        if (memcmp(pg, "OggS", 4) != 0 || pg[4] != 0) {
            size_t q = pos + 1;
            while (q + 4 <= o->file_n && memcmp(o->file + q, "OggS", 4) != 0) q++;
            if (link >= 0 && !expect_bos) { acc = 0; skipping = 0; o->links[link].holes = 1; }
            if (q + 4 > o->file_n) break;
            pos = q;
            continue;
        }
        flags = pg[5];
        granule = rd_le64(pg + 6);
        segs = pg[26];
        header = 27u + segs;
        if (pos + header > o->file_n) { cut = 1; break; }
        for (k = 0; k < segs; k++) body += pg[27 + k];
        page_n = header + body;
        if (pos + page_n > o->file_n) {
            if (link >= 0 && !expect_bos) o->links[link].holes = 1;
            cut = 1;
            break;
        }
        stored = rd_le32(pg + 22);
        if (!ogg_crc_ok(pg, page_n, stored)) {
            if (link >= 0 && !expect_bos) { acc = 0; skipping = 0; o->links[link].holes = 1; }
            pos += 1;
            continue;
        }
        ser = rd_le32(pg + 14);
        pseq = rd_le32(pg + 18);
        for (i = 0; i < nign; i++) if (ign[i] == ser) foreign = 1;
        if (!foreign) {
            if (flags & 2) {
                if (!expect_bos || (flags & 1) || !page_is_opus_ident(pg, segs, header)) {
                    if (nign < 16) ign[nign++] = ser;
                    foreign = 1;
                }
            } else if (expect_bos || ser != serial) foreign = 1;
        }
        if (foreign) { pos += page_n; continue; }
        if (expect_bos) {
            if (link + 1 >= O_MAX_LINKS) return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "za duzo linkow");
            link++;
            o->links[link].pkt0 = o->pkt_n;
            serial = ser;
            seq = pseq;
            expect_bos = 0;
            acc = 0;
            skipping = 0;
        } else if (pseq != seq) {
            o->links[link].holes = 1;
            acc = 0;
            skipping = 1;
            seq = pseq;
        }
        seq++;
        if (flags & 1) {
            if (!acc) skipping = 1;
        } else {
            if (acc) acc = 0;
            skipping = 0;
        }
        {
            size_t data = pos + header;
            for (k = 0; k < segs; k++) {
                uint32_t Lseg = pg[27 + k];
                if (skipping) {
                    data += Lseg;
                    if (Lseg < 255u) skipping = 0;
                    continue;
                }
                if (!acc) { acc_off = o->blob_n; acc_len = 0; acc = 1; }
                if (acc_len > O_MAX_PKT_BYTES - Lseg) return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "pakiet ponad limit");
                if (blob_add(o, o->file + data, Lseg)) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
                acc_len += Lseg;
                data += Lseg;
                if (Lseg < 255u) {
                    int ar = add_pkt(o, acc_off, acc_len);
                    if (ar == -2) return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "za duzo pakietow");
                    if (ar) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
                    finished = (int)o->pkt_n - 1;
                    acc = 0;
                }
            }
        }
        if (finished >= 0 && granule != -1) {
            o->pkts[finished].has_g = 1;
            o->pkts[finished].granule = granule;
        }
        if (flags & 4) {
            o->links[link].npkt = o->pkt_n - o->links[link].pkt0;
            o->links[link].missing_eos = 0;
            expect_bos = 1;
            acc = 0;
            skipping = 0;
        }
        pos += page_n;
    }
    if (link < 0) return cut || o->file_n < 27u ? oerr(o, MAKTABASAUTI_E_TRUNCATED, "urwana strona") : oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, "brak strumienia Opus");
    if (!expect_bos) {
        o->links[link].npkt = o->pkt_n - o->links[link].pkt0;
        o->links[link].missing_eos = 1;
    }
    o->nlinks = link + 1;
    return MAKTABASAUTI_OK;
}

static const uint8_t *pkt_data(const Opus *o, const Pkt *p) { return o->blob + p->off; }

static char *dup_n(Opus *o, const uint8_t *s, size_t n) {
    char *d = (char *)o->host->alloc(o->host->user, n + 1u);
    if (!d) return NULL;
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static maktabasauti_result_t parse_tags(Opus *o, Link *L, const uint8_t *p, size_t n) {
    size_t pos = 8;
    uint32_t vlen, count, i;
    if (n < 16 || memcmp(p, "OpusTags", 8) != 0) return MAKTABASAUTI_OK;       /* tags are optional for decoding */
    vlen = rd_le32(p + pos);
    pos += 4;
    if (vlen > n - pos) return MAKTABASAUTI_OK;
    L->vendor = dup_n(o, p + pos, vlen);
    if (!L->vendor) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
    pos += vlen;
    if (n - pos < 4) return MAKTABASAUTI_OK;
    count = rd_le32(p + pos);
    pos += 4;
    if (count > 4096u) count = 4096u;
    if (count) {
        L->cmt = (char **)o->host->alloc(o->host->user, sizeof(char *) * count);
        if (!L->cmt) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
        memset(L->cmt, 0, sizeof(char *) * count);
    }
    for (i = 0; i < count; i++) {
        uint32_t l;
        if (n - pos < 4) break;
        l = rd_le32(p + pos);
        pos += 4;
        if (l > n - pos) break;
        if (l < 256u * 1024u) {                    /* embedded pictures and other large fields are not kept */
            L->cmt[L->ncmt] = dup_n(o, p + pos, l);
            if (!L->cmt[L->ncmt]) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
            L->ncmt++;
        }
        pos += l;
    }
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t parse_link(Opus *o, int idx) {
    Link *L = &o->links[idx];
    const Pkt *hp;
    const uint8_t *h;
    size_t i;
    uint64_t pos = 0;
    int64_t last_g = -1, first_g = -1;
    uint64_t first_g_pos = 0;
    uint64_t bytes = 0;
    if (L->npkt < 2) return oerr(o, MAKTABASAUTI_E_TRUNCATED, "brak naglowkow Opus");
    hp = &o->pkts[L->pkt0];
    h = pkt_data(o, hp);
    if (!is_opus_head(h, hp->len)) return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, "brak OpusHead");
    if ((h[8] >> 4) != 0) return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "wersja OpusHead");
    L->channels = h[9];
    L->preskip = rd_le16(h + 10);
    L->input_rate = rd_le32(h + 12);
    L->gain_q8 = (int16_t)rd_le16(h + 16);
    L->family = h[18];
    if (L->channels < 1) return oerr(o, MAKTABASAUTI_E_CORRUPT_DATA, "zero kanalow");
    if (L->family == 0) {
        if (L->channels > 2) return oerr(o, MAKTABASAUTI_E_CORRUPT_DATA, "rodzina 0: najwyzej 2 kanaly");
        L->streams = 1;
        L->coupled = L->channels == 2;
        L->map[0] = 0;
        L->map[1] = 1;
    } else {
        return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "odwzorowanie kanalow rodziny 1/255");
    }
    if (parse_tags(o, L, pkt_data(o, &o->pkts[L->pkt0 + 1]), o->pkts[L->pkt0 + 1].len) != MAKTABASAUTI_OK) return MAKTABASAUTI_E_NO_MEMORY;
    for (i = L->pkt0 + 2; i < L->pkt0 + L->npkt; i++) {
        Pkt *p = &o->pkts[i];
        unsigned d = sauti_opus_packet_samples(pkt_data(o, p), p->len);
        p->dur = d;
        if (d && (pkt_data(o, p)[0] >> 3) < 16) L->has_silk = 1;
        p->start = pos;
        pos += d;
        bytes += p->len;
        if (p->has_g) {
            if (first_g < 0) { first_g = p->granule; first_g_pos = pos; }
            last_g = p->granule;
        }
    }
    L->dur_total = pos;
    /* granule positions count the samples including the pre-skip; a stream cut out of a longer one starts at a positive granule position */
    L->gp_start = 0;
    if (first_g >= 0 && (uint64_t)first_g >= first_g_pos && (uint64_t)first_g - first_g_pos > 0) L->gp_start = first_g - (int64_t)first_g_pos;
    {
        uint64_t avail = pos > L->preskip ? pos - L->preskip : 0;
        uint64_t total = avail;
        if (last_g >= 0) {
            int64_t t = last_g - L->gp_start - (int64_t)L->preskip;
            if (t < 0) t = 0;
            if ((uint64_t)t < avail) total = (uint64_t)t;
        }
        L->total = total;
    }
    L->bitrate = L->total ? (uint32_t)((bytes * 8u * 48000u) / (L->dur_total ? L->dur_total : 1u)) : 0;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t load_file(Opus *o, maktabasauti_reader_t *rd) {
    const maktabasauti_host_t *h = o->host;
    size_t cap = 4096, len = 0;
    uint8_t *buf = (uint8_t *)h->alloc(h->user, cap);
    if (!buf) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
    for (;;) {
        int64_t n;
        if (len == cap) {
            size_t ncap = cap * 2u;
            uint8_t *grown;
            if (len >= O_MAX_FILE) { h->free(h->user, buf); return oerr(o, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "plik ponad limit"); }
            grown = (uint8_t *)h->realloc(h->user, buf, ncap);
            if (!grown) { h->free(h->user, buf); return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci"); }
            buf = grown;
            cap = ncap;
        }
        n = h->read(h->user, rd, buf + len, cap - len);
        if (n < 0) { h->free(h->user, buf); return oerr(o, (maktabasauti_result_t)n, "odczyt"); }
        if (n == 0) break;
        len += (size_t)n;
    }
    if (!len) { h->free(h->user, buf); return oerr(o, MAKTABASAUTI_E_TRUNCATED, "pusty odczyt"); }
    o->file = buf;
    o->file_n = len;
    return MAKTABASAUTI_OK;
}

static float gain_of(const Link *L) {
    double g = 1.0;
    int q = L->gain_q8;
    if (q) {
        /* 10^(q / (20 * 256)) */
        double e = (double)q / 5120.0 * 2.302585092994046;
        double term = 1.0, sum = 1.0;
        int k;
        for (k = 1; k < 40; k++) { term *= e / (double)k; sum += term; }
        g = sum;
    }
    return (float)g;
}

static void rewind_link(Opus *o, size_t first_pkt, uint64_t skip) {
    Link *L = &o->links[o->link];
    if (o->dec) sauti_opus_decoder_reset(o->dec);
    o->pkt_i = first_pkt;
    o->skip_left = skip;
    o->pcm_n = o->pcm_i = 0;
    o->pend = MAKTABASAUTI_OK;
    o->gain = gain_of(L);
}

static maktabasauti_result_t setup_link(Opus *o) {
    Link *L = &o->links[o->link];
    if (!o->dec || o->dec_channels != (unsigned)L->channels) {
        if (o->dec) sauti_opus_decoder_free(o->dec);
        o->dec = sauti_opus_decoder_new((unsigned)L->channels, &o->mem);
        o->dec_channels = (unsigned)L->channels;
        if (!o->dec) return oerr(o, MAKTABASAUTI_E_NO_MEMORY, "brak pamieci");
    }
    o->out_pos = 0;
    rewind_link(o, L->pkt0 + 2, L->preskip);
    return MAKTABASAUTI_OK;
}

/* Decodes the next packet into o->pcm; applies the gain.  EOF at the end of the link's packets. */
static maktabasauti_result_t produce(Opus *o) {
    Link *L = &o->links[o->link];
    for (;;) {
        const Pkt *p;
        SautiOpusPacket pk;
        int n;
        size_t skip;
        if (o->pkt_i >= L->pkt0 + L->npkt) return MAKTABASAUTI_EOF;
        p = &o->pkts[o->pkt_i++];
        if (!p->dur) continue;
        if (!sauti_opus_packet_parse(pkt_data(o, p), p->len, 0, &pk)) continue;
        n = sauti_opus_decoder_decode(o->dec, &pk, o->pcm);
        if (n <= 0) return oerr(o, MAKTABASAUTI_E_CORRUPT_DATA, "pakiet Opus nie daje sie zdekodowac");
        {
            size_t i, total = (size_t)n * (size_t)L->channels;
            if (o->gain != 1.0f) for (i = 0; i < total; i++) o->pcm[i] *= o->gain;
        }
        skip = (size_t)n < o->skip_left ? (size_t)n : (size_t)o->skip_left;
        o->skip_left -= skip;
        o->pcm_i = skip;
        o->pcm_n = (size_t)n;
        if (o->pcm_i < o->pcm_n) return MAKTABASAUTI_OK;
    }
}

static void fill_info(const Opus *o, maktabasauti_stream_info_t *info) {
    const Link *L = &o->links[o->link];
    memset(info, 0, sizeof *info);
    info->struct_size = sizeof *info;
    info->sample_rate = 48000;
    info->channels = (uint32_t)L->channels;
    info->flags = MAKTABASAUTI_STREAM_SEEKABLE | MAKTABASAUTI_STREAM_VBR | MAKTABASAUTI_STREAM_GAPLESS_TRIMMED;
    info->channel_mask = L->channels == 1 ? MAKTABASAUTI_LAYOUT_MONO : MAKTABASAUTI_LAYOUT_STEREO;
    info->native_format = MAKTABASAUTI_FORMAT_F32;
    info->total_frames = L->total;
    info->priming_frames = L->preskip;
    info->end_padding_frames = L->dur_total > L->preskip + L->total ? L->dur_total - L->preskip - L->total : 0;
    info->bitrate = L->bitrate;
    memcpy(info->codec_name, "opus", 5);
    memcpy(info->codec_profile, "Opus", 5);
    memcpy(info->container_name, "ogg", 4);
}

static int32_t MAKTABASAUTI_CALL opus_probe(const maktabasauti_codec_t *self, const uint8_t *prefix, size_t n, const char *name_hint) {
    size_t segs, body;
    (void)self;
    (void)name_hint;
    if (!prefix || n < 27) return 0;
    if (memcmp(prefix, "OggS", 4) != 0 || prefix[4] != 0) return 0;
    segs = prefix[26];
    if (segs < 1 || n < 27u + segs) return 0;
    body = 27u + segs;
    if (n < body + 19u) return 0;
    if (memcmp(prefix + body, "OpusHead", 8) == 0) return 90;
    return 0;
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_open(const maktabasauti_codec_t *self, const maktabasauti_host_t *host, maktabasauti_reader_t *reader,
                                                        maktabasauti_stream_info_t *info, void **state) {
    Opus *o;
    maktabasauti_result_t r;
    int i;
    (void)self;
    *state = NULL;
    if (!host || !host->alloc || !host->free || !host->read || !host->realloc || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    o = (Opus *)host->alloc(host->user, sizeof *o);
    if (!o) return MAKTABASAUTI_E_NO_MEMORY;
    memset(o, 0, sizeof *o);
    o->host = host;
    o->mem.alloc = host_alloc;
    o->mem.release = host_free;
    o->mem.user = (void *)host;
    r = load_file(o, reader);
    if (r != MAKTABASAUTI_OK) { host->free(host->user, o); return r; }
    r = demux(o);
    if (r != MAKTABASAUTI_OK) { opus_free_all(o); return r; }
    for (i = 0; i < o->nlinks; i++) {
        r = parse_link(o, i);
        if (r != MAKTABASAUTI_OK) { opus_free_all(o); return r; }
    }
    o->pcm = (float *)host->alloc(host->user, sizeof(float) * 5760u * 2u);
    if (!o->pcm) { opus_free_all(o); return MAKTABASAUTI_E_NO_MEMORY; }
    o->link = 0;
    r = setup_link(o);
    if (r != MAKTABASAUTI_OK) { opus_free_all(o); return r; }
    fill_info(o, info);
    *state = o;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t end_link(Opus *o) {
    Link *L = &o->links[o->link];
    if (o->link + 1 < o->nlinks) {
        int prev_ch = L->channels;
        maktabasauti_result_t r;
        o->link++;
        r = setup_link(o);
        if (r != MAKTABASAUTI_OK) return r;
        return o->links[o->link].channels != prev_ch ? MAKTABASAUTI_E_FORMAT_CHANGED : MAKTABASAUTI_OK;
    }
    if (L->missing_eos) return oerr(o, MAKTABASAUTI_E_TRUNCATED, "brak EOS");
    return MAKTABASAUTI_EOF;
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_read(void *state, void *dst, size_t dst_frames, size_t *frames) {
    Opus *o = (Opus *)state;
    float *out = (float *)dst;
    size_t done = 0;
    *frames = 0;
    if (o->pend != MAKTABASAUTI_OK) return o->pend;
    while (done < dst_frames) {
        Link *L = &o->links[o->link];
        size_t have, take, ch = (size_t)L->channels;
        if (o->pcm_i >= o->pcm_n) {
            maktabasauti_result_t r;
            if (o->out_pos >= L->total) {
                if (done) { *frames = done; return MAKTABASAUTI_OK; }
                r = end_link(o);
                if (r == MAKTABASAUTI_OK) continue;
                return r;
            }
            r = produce(o);
            if (r == MAKTABASAUTI_EOF) {
                if (done) { *frames = done; return MAKTABASAUTI_OK; }
                r = end_link(o);
                if (r == MAKTABASAUTI_OK) continue;
                return r;
            }
            if (r != MAKTABASAUTI_OK) {
                o->pend = r;
                if (done) { *frames = done; return MAKTABASAUTI_OK; }
                return r;
            }
            continue;
        }
        have = o->pcm_n - o->pcm_i;
        if ((uint64_t)have > L->total - o->out_pos) have = (size_t)(L->total - o->out_pos);
        take = dst_frames - done;
        if (take > have) take = have;
        memcpy(out + done * ch, o->pcm + o->pcm_i * ch, take * ch * sizeof(float));
        o->pcm_i += take;
        o->out_pos += take;
        done += take;
        if (o->out_pos >= L->total) o->pcm_i = o->pcm_n;
    }
    *frames = done;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_seek(void *state, uint64_t frame, uint32_t flags, uint64_t *actual) {
    Opus *o = (Opus *)state;
    Link *L = &o->links[o->link];
    uint64_t target, from;
    size_t lo, hi, i0;
    (void)flags;
    if (frame > L->total) return MAKTABASAUTI_E_OUT_OF_RANGE;
    target = frame + L->preskip;                    /* position in the decoded samples of the link */
    {
        uint64_t preroll = L->has_silk ? O_PREROLL_SILK : O_PREROLL_CELT;
        from = target > preroll ? target - preroll : 0;
    }
    lo = L->pkt0 + 2;
    hi = L->pkt0 + L->npkt;
    i0 = lo;
    while (lo < hi) {                               /* last packet starting at or before `from` */
        size_t mid = lo + (hi - lo) / 2u;
        if (o->pkts[mid].start <= from) { i0 = mid; lo = mid + 1; } else hi = mid;
    }
    if (i0 >= L->pkt0 + L->npkt && L->npkt > 2) i0 = L->pkt0 + L->npkt - 1;
    o->out_pos = frame;
    rewind_link(o, i0, target > o->pkts[i0].start ? target - o->pkts[i0].start : 0);
    if (actual) *actual = frame;
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_reset(void *state) {
    Opus *o = (Opus *)state;
    o->link = 0;
    return setup_link(o);
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_flush(void *state) {
    ((Opus *)state)->pend = MAKTABASAUTI_OK;
    return MAKTABASAUTI_OK;
}

static int fold_ascii(unsigned char c) { return (c >= 'A' && c <= 'Z') ? (int)(c - 'A' + 'a') : (int)c; }
static int name_eq(const char *a, const char *b) {
    size_t i = 0;
    for (; a[i] || b[i]; i++) if (fold_ascii((unsigned char)a[i]) != fold_ascii((unsigned char)b[i])) return 0;
    return 1;
}
static int field_is(const char *field, const char *key) {
    size_t i = 0;
    if (!key[0]) return 0;
    for (; key[i]; i++) if (fold_ascii((unsigned char)field[i]) != fold_ascii((unsigned char)key[i])) return 0;
    return field[i] == '=';
}
static maktabasauti_result_t write_tag(char *buf, size_t cap, size_t *needed, const char *s) {
    size_t n = strlen(s) + 1u;
    if (needed) *needed = n;
    if (!buf || cap < n) return MAKTABASAUTI_E_BUFFER_TOO_SMALL;
    memcpy(buf, s, n);
    return MAKTABASAUTI_OK;
}

static maktabasauti_result_t MAKTABASAUTI_CALL opus_get_tag(const void *state, const char *key, char *buf, size_t cap, size_t *needed) {
    const Opus *o = (const Opus *)state;
    const Link *L;
    int i;
    if (!o || !key) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    L = &o->links[o->link];
    if (name_eq(key, "vendor")) return write_tag(buf, cap, needed, L->vendor ? L->vendor : "");
    for (i = 0; i < L->ncmt; i++) {
        const char *eq;
        if (!L->cmt[i]) continue;
        eq = strchr(L->cmt[i], '=');
        if (!eq || !field_is(L->cmt[i], key)) continue;
        return write_tag(buf, cap, needed, eq + 1);
    }
    return MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
}

static const char *MAKTABASAUTI_CALL opus_last_error(const void *state) { return state ? ((const Opus *)state)->err : NULL; }

static maktabasauti_result_t MAKTABASAUTI_CALL opus_get_info(const void *state, maktabasauti_stream_info_t *info) {
    if (!state || !info) return MAKTABASAUTI_E_INVALID_ARGUMENT;
    fill_info((const Opus *)state, info);
    return MAKTABASAUTI_OK;
}

static void MAKTABASAUTI_CALL opus_close(void *state) { if (state) opus_free_all((Opus *)state); }

const maktabasauti_codec_t maktabasauti_opus_desc = {
    sizeof(maktabasauti_codec_t), MAKTABASAUTI_ABI_VERSION, "opus", "Ogg Opus (RFC 6716, RFC 7845)", "maktabasauti_opus",
    MAKTABASAUTI_CODEC_FLAG_STREAMING | MAKTABASAUTI_CODEC_FLAG_HAS_SEEK | MAKTABASAUTI_CODEC_FLAG_HAS_TAGS, 0, NULL,
    opus_probe, opus_open, opus_read, opus_seek, opus_reset, opus_flush,
    opus_get_tag, opus_last_error, opus_get_info, opus_close, { NULL }, { NULL }
};
