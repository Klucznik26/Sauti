/* Własny dekoder MPEG-1/2/2.5 Layer III (ISO/IEC 11172-3 i 13818-3),
   MPEG-1/2/2.5 Layer II (sauti_mp3_decode_layer2) oraz MPEG-1/2/2.5
   Layer I (sauti_mp3_decode_layer1).
   minimp3 nie jest źródłem i nie jest linkowany. sauti_decoder_mp3_ops woła
   sauti_mp3_open/read/seek/close. Strumień bierze pierwszą potwierdzoną
   warstwę I, II albo III. Znacznik Xing zostaje przy Layer III. Free format
   jest w Layer III, Layer I oraz w Layer II. W MPEG-1 free format idzie
   tablicą B.2a przy 48 kHz i B.2b przy 44,1 oraz 32 kHz.
   Końcowy ID3v1 i poprawna stopka APEv2 odpadają przed skanem.
   Deemfaza (emphasis 1 i 3) jest filtrem po syntezie. 0 i 2 zostawiają próbki.
   MPEG-1 Layer II może dołożyć w ancillary rozszerzenie 13818-3 (3/2, 3/1,
   3/0, 2/2, 2/1; procedury 0, 1 i 3). Zła suma albo tryb spoza wycinka
   zostawia zgodne stereo.
   Gorące sumy syntezy: sauti_mp3_dot_asm i sauti_mp3_stride_sum_asm.
   Wiersz IMDCT: sauti_mp3_imdct_row_asm (akumulator double, wynik float).
   Nakładanie okna długiego: sauti_mp3_overlap18_asm (float, 18 próbek).
   Antyaliasing: sauti_mp3_antialias_asm (osiem par na podpasmo, float). */
#include "sauti_mp3.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

extern const uint16_t sauti_mp3_nodes[];
extern const uint16_t sauti_mp3_huff_off[32];
extern const uint16_t sauti_mp3_huff_nn[32];
extern const uint8_t sauti_mp3_huff_ylen[32];
extern const uint8_t sauti_mp3_huff_lin[32];
extern const uint16_t sauti_mp3_quad_off[2];
extern const uint16_t sauti_mp3_quad_nn[2];
extern const int32_t sauti_mp3_dk[512];

enum { POW43_N = 8207, RES_MAX = 2048, RES_KEEP = 511, L2_OUT_MAX = 5 };
/* Pole delay w znaczniku LAME nie zawiera opóźnienia filtra polifazowego.
   529 próbek dosuwa obcięcie do ffmpeg mp3float. */

/* Wiersz = 3·wersja + indeks częstotliwości: 44,1 48 32, 22,05 24 16, 11,025 12 8 kHz.
   MPEG-1: 11172-3 B.8. MPEG-2: 13818-3 B.2. 11,025 i 12 kHz jak 16 kHz. 8 kHz: układ powszechny. */
static const int16_t SFB_LONG[9][23] = {
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 52, 62, 74, 90, 110, 134, 162, 196, 238, 288, 342, 418, 576},
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 42, 50, 60, 72, 88, 106, 128, 156, 190, 230, 276, 330, 384, 576},
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 54, 66, 82, 102, 126, 156, 194, 240, 296, 364, 448, 550, 576},
    {0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 116, 140, 168, 200, 238, 284, 336, 396, 464, 522, 576},
    {0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 114, 136, 162, 194, 232, 278, 332, 394, 464, 540, 576},
    {0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 116, 140, 168, 200, 238, 284, 336, 396, 464, 522, 576},
    {0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 116, 140, 168, 200, 238, 284, 336, 396, 464, 522, 576},
    {0, 6, 12, 18, 24, 30, 36, 44, 54, 66, 80, 96, 116, 140, 168, 200, 238, 284, 336, 396, 464, 522, 576},
    {0, 12, 24, 36, 48, 60, 72, 88, 108, 132, 160, 192, 232, 280, 336, 400, 476, 566, 568, 570, 572, 574, 576},
};
static const int16_t SFB_SHORT[9][14] = {
    {0, 4, 8, 12, 16, 22, 30, 40, 52, 66, 84, 106, 136, 192},
    {0, 4, 8, 12, 16, 22, 28, 38, 50, 64, 80, 100, 126, 192},
    {0, 4, 8, 12, 16, 22, 30, 42, 58, 78, 104, 138, 180, 192},
    {0, 4, 8, 12, 18, 24, 32, 42, 56, 74, 100, 132, 174, 192},
    {0, 4, 8, 12, 18, 26, 36, 48, 62, 80, 104, 136, 180, 192},
    {0, 4, 8, 12, 18, 26, 36, 48, 62, 80, 104, 134, 174, 192},
    {0, 4, 8, 12, 18, 26, 36, 48, 62, 80, 104, 134, 174, 192},
    {0, 4, 8, 12, 18, 26, 36, 48, 62, 80, 104, 134, 174, 192},
    {0, 8, 16, 24, 36, 52, 72, 96, 124, 160, 162, 164, 166, 192},
};
/* 13818-3 §2.4.3.2: ile współczynników w czterech częściach, wiersz × rodzaj bloku (długi, krótki, mieszany). */
static const uint8_t LSF_NR[6][3][4] = {
    {{6, 5, 5, 5}, {9, 9, 9, 9}, {6, 9, 9, 9}},
    {{6, 5, 7, 3}, {9, 9, 12, 6}, {6, 9, 12, 6}},
    {{11, 10, 0, 0}, {18, 18, 0, 0}, {15, 18, 0, 0}},
    {{7, 7, 7, 0}, {12, 12, 12, 0}, {6, 15, 12, 0}},
    {{6, 6, 6, 3}, {12, 9, 9, 6}, {6, 12, 9, 6}},
    {{8, 8, 5, 0}, {15, 12, 9, 0}, {6, 18, 9, 0}},
};
static const uint8_t SLEN1[16] = {0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4};
static const uint8_t SLEN2[16] = {0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3};
static const uint8_t PRETAB[22] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0};
static const float QTAB[4] = {
    1.0f,
    1.1892071150027210f,
    1.4142135623730951f,
    1.6817928305074290f,
};
static const double ALIAS_C[8] = {-0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037};

typedef struct {
    const uint8_t *p;
    size_t nbits;
    size_t bit;
} Br;

typedef struct {
    int part2_3;
    int big_values;
    int global_gain;
    int scalefac_compress;
    int window_switch;
    int block_type;
    int mixed;
    int table_select[3];
    int subblock_gain[3];
    int region0;
    int region1;
    int preflag;
    int scalefac_scale;
    int count1table;
    int scalefac[40];
    int region_size[3];
    int long_end;
    int short_start;
    int switch_samples;
} Gr;

typedef struct {
    int crc;
    int version;
    int lsf;
    int sample_rate;
    int sr_index;
    int band;
    int bitrate;
    int padding;
    int mode;
    int mode_ext;
    int channels;
    int frame_bytes;
    int spf;
    int side_bytes;
    int layer;
    int emphasis;
} Hdr;

struct SautiMp3 {
    float pow43[POW43_N];
    float ncos[64][32];
    float c36[36][18];
    float c12[12][6];
    float D[512];
    float win[4][36];
    float win12[12];
    float cs[8];
    float ca[8];
    float is_kl[7];
    float is_kr[7];
    float overlap[2][32][18];
    float fifo[L2_OUT_MAX][1024];
    uint8_t res[RES_MAX];
    int res_len;
    double eb0, eb1, ea1;
    double ex[L2_OUT_MAX], ey[L2_OUT_MAX];
    int e_sr;
    int e_mode;
    int e_on;
};

static int br_get(Br *b, int n) {
    int v = 0;
    int i;
    if (n < 0 || b->bit + (size_t)n > b->nbits) return -1;
    for (i = 0; i < n; i++) {
        size_t pos = b->bit++;
        int bit = (b->p[pos >> 3] >> (7 - (int)(pos & 7))) & 1;
        v = (v << 1) | bit;
    }
    return v;
}

static int br_get_to(Br *b, int n, size_t end) {
    if (b->bit + (size_t)n > end) return -1;
    return br_get(b, n);
}

static int bands_ok(void) {
    int sr, i, sum;
    for (sr = 0; sr < 9; sr++) {
        if (SFB_LONG[sr][22] != 576 || SFB_SHORT[sr][13] != 192) return 0;
        sum = 0;
        for (i = 0; i < 22; i++) sum += SFB_LONG[sr][i + 1] - SFB_LONG[sr][i];
        if (sum != 576) return 0;
        sum = 0;
        for (i = 0; i < 13; i++) sum += SFB_SHORT[sr][i + 1] - SFB_SHORT[sr][i];
        if (sum != 192) return 0;
    }
    return 1;
}

SautiMp3 *sauti_mp3_new(void) {
    SautiMp3 *m;
    int i, k;
    if (!bands_ok()) return NULL;
    m = (SautiMp3 *)calloc(1, sizeof *m);
    if (!m) return NULL;
    m->pow43[0] = 0.0f;
    for (i = 1; i < POW43_N; i++) m->pow43[i] = powf((float)i, 4.0f / 3.0f);
    for (i = 0; i < 64; i++) {
        for (k = 0; k < 32; k++)
            m->ncos[i][k] = (float)cos((3.14159265358979323846 / 64.0) * (double)(16 + i) * (double)(2 * k + 1));
    }
    for (i = 0; i < 36; i++) {
        for (k = 0; k < 18; k++)
            m->c36[i][k] = (float)cos((3.14159265358979323846 / 72.0) * (double)(2 * i + 19) * (double)(2 * k + 1));
    }
    for (i = 0; i < 12; i++) {
        for (k = 0; k < 6; k++)
            m->c12[i][k] = (float)cos((3.14159265358979323846 / 24.0) * (double)(2 * i + 7) * (double)(2 * k + 1));
    }
    for (i = 0; i < 512; i++) m->D[i] = (float)sauti_mp3_dk[i] / 65536.0f;
    for (i = 0; i < 36; i++) {
        double s = sin(3.14159265358979323846 / 36.0 * ((double)i + 0.5));
        m->win[0][i] = (float)s;
        if (i < 18) m->win[1][i] = (float)s;
        else if (i < 24) m->win[1][i] = 1.0f;
        else if (i < 30) m->win[1][i] = (float)sin(3.14159265358979323846 / 12.0 * ((double)(i - 18) + 0.5));
        else m->win[1][i] = 0.0f;
        if (i < 6) m->win[3][i] = 0.0f;
        else if (i < 12) m->win[3][i] = (float)sin(3.14159265358979323846 / 12.0 * ((double)(i - 6) + 0.5));
        else if (i < 18) m->win[3][i] = 1.0f;
        else m->win[3][i] = (float)s;
    }
    for (i = 0; i < 12; i++)
        m->win12[i] = (float)sin(3.14159265358979323846 / 12.0 * ((double)i + 0.5));
    for (i = 0; i < 8; i++) {
        double den = sqrt(1.0 + ALIAS_C[i] * ALIAS_C[i]);
        m->cs[i] = (float)(1.0 / den);
        m->ca[i] = (float)(ALIAS_C[i] / den);
    }
    for (i = 0; i < 7; i++) {
        double ang = (double)i * 3.14159265358979323846 / 12.0;
        double s = sin(ang), c = cos(ang);
        m->is_kl[i] = (float)(s / (s + c));
        m->is_kr[i] = (float)(c / (s + c));
    }
    return m;
}

void sauti_mp3_free(SautiMp3 *m) { free(m); }

static int parse_header(const uint8_t *p, size_t n, Hdr *h) {
    static const int br_m1[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const int br_lsf[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int srs[3][3] = {
        {44100, 48000, 32000},
        {22050, 24000, 16000},
        {11025, 12000, 8000},
    };
    uint32_t w;
    int ver, br, sr, id;
    if (n < 4) return -1;
    w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if ((w >> 21) != 0x7FFu) return -1;
    if (((w >> 17) & 3u) != 1u) return -1;
    id = (int)((w >> 19) & 3u);
    if (id == 3) ver = 0;
    else if (id == 2) ver = 1;
    else if (id == 0) ver = 2;
    else return -1;
    br = (int)((w >> 12) & 0xFu);
    sr = (int)((w >> 10) & 3u);
    if (br == 15 || sr > 2) return -1;
    h->version = ver;
    h->lsf = ver != 0;
    h->crc = ((w >> 16) & 1u) == 0;
    h->bitrate = br == 0 ? 0 : (h->lsf ? br_lsf[br] : br_m1[br]) * 1000;
    h->sample_rate = srs[ver][sr];
    h->sr_index = sr;
    h->band = ver * 3 + sr;
    h->padding = (int)((w >> 9) & 1u);
    h->mode = (int)((w >> 6) & 3u);
    h->mode_ext = (int)((w >> 4) & 3u);
    h->channels = h->mode == 3 ? 1 : 2;
    h->emphasis = (int)(w & 3u);
    h->spf = h->lsf ? 576 : 1152;
    h->side_bytes = h->lsf ? (h->channels == 1 ? 9 : 17) : (h->channels == 1 ? 17 : 32);
    h->layer = 3;
    if (br == 0) {
        h->frame_bytes = 0;
        return 0;
    }
    h->frame_bytes = ((h->lsf ? 72 : 144) * h->bitrate) / h->sample_rate + h->padding;
    if (h->frame_bytes < 4 + h->side_bytes) return -1;
    return 0;
}

/* Free format: długości nie ma w nagłówku. base to rozmiar bez paddingu.
   Górna granica 640 kb/s jest limitem LAME, nie normy. */
static int discover_free(const uint8_t *data, size_t n, size_t off, const Hdr *h, int *base_out) {
    int hdr = 4 + (h->crc ? 2 : 0);
    int minb = hdr + h->side_bytes;
    int max = ((h->lsf ? 72 : 144) * 640000) / h->sample_rate + 1;
    int d, lim;
    size_t room;
    if (minb < 8 || max < minb || off >= n) return 0;
    room = n - off;
    lim = max;
    if ((size_t)lim > room) lim = (int)room;
    for (d = minb; d <= lim; d++) {
        Hdr nxt, n3;
        int base, d2;
        size_t off2, off3;
        if (off + (size_t)d + 4 > n) break;
        if (parse_header(data + off + (size_t)d, n - off - (size_t)d, &nxt) != 0) continue;
        if (nxt.band != h->band || nxt.bitrate != 0) continue;
        base = d - h->padding;
        if (base < minb) continue;
        d2 = base + nxt.padding;
        if (d2 < minb) continue;
        off2 = off + (size_t)d;
        off3 = off2 + (size_t)d2;
        if (off3 > n) continue;
        if (off3 == n || (n - off3 == 128 && memcmp(data + off3, "TAG", 3) == 0) ||
            (off3 + 4 <= n && parse_header(data + off3, n - off3, &n3) == 0 && n3.band == h->band && n3.bitrate == 0)) {
            *base_out = base;
            return d;
        }
    }
    return 0;
}

static int resolve_free(const uint8_t *data, size_t n, size_t off, int *base, Hdr *h) {
    int fb;
    if (*base > 0) {
        fb = *base + h->padding;
        if (fb < 4 + h->side_bytes) return 0;
        h->frame_bytes = fb;
        return 1;
    }
    fb = discover_free(data, n, off, h, base);
    if (fb < 4 + h->side_bytes) return 0;
    h->frame_bytes = fb;
    return 1;
}

static int region_sizes(Gr *g, int band) {
    int cum0, cum1, prev, i;
    int cum[3];
    if (g->window_switch) {
        if (g->block_type == 2) cum0 = band == 8 ? 36 : 18;
        else if (band <= 2) cum0 = 18;
        else if (band != 8) cum0 = 27;
        else cum0 = 54;
        cum1 = 288;
    } else {
        int a = g->region0 + 1;
        int b = g->region0 + g->region1 + 2;
        if (a > 22) a = 22;
        if (b > 22) b = 22;
        cum0 = SFB_LONG[band][a] / 2;
        cum1 = SFB_LONG[band][b] / 2;
    }
    cum[0] = cum0;
    cum[1] = cum1;
    cum[2] = 288;
    prev = 0;
    for (i = 0; i < 3; i++) {
        int k = cum[i];
        if (k > g->big_values) k = g->big_values;
        if (k < prev) return -1;
        g->region_size[i] = k - prev;
        prev = k;
    }
    if (g->block_type == 2) {
        if (g->mixed) {
            g->long_end = band <= 2 ? 8 : 6;
            g->short_start = 3;
            g->switch_samples = SFB_LONG[band][g->long_end];
        } else {
            g->long_end = 0;
            g->short_start = 0;
            g->switch_samples = 0;
        }
    } else {
        g->long_end = 22;
        g->short_start = 13;
        g->switch_samples = 0;
    }
    return 0;
}

static int read_side(Br *b, Gr g[2][2], int *scfsi1, int channels, int joint_ms_only, int band, int lsf) {
    int main_begin, ch, gr, i;
    int ngr = lsf ? 1 : 2;
    memset(g, 0, sizeof(Gr) * 4u);
    if (lsf) {
        main_begin = br_get(b, 8);
        if (main_begin < 0 || br_get(b, channels == 1 ? 1 : 2) < 0) return -1;
    } else {
        main_begin = br_get(b, 9);
        if (main_begin < 0 || br_get(b, channels == 1 ? 5 : 3) < 0) return -1;
        for (ch = 0; ch < channels; ch++) {
            scfsi1[ch] = br_get(b, 4);
            if (scfsi1[ch] < 0) return -1;
        }
    }
    for (gr = 0; gr < ngr; gr++) {
        for (ch = 0; ch < channels; ch++) {
            Gr *s = &g[gr][ch];
            s->part2_3 = br_get(b, 12);
            s->big_values = br_get(b, 9);
            s->global_gain = br_get(b, 8);
            s->scalefac_compress = br_get(b, lsf ? 9 : 4);
            s->window_switch = br_get(b, 1);
            if (s->part2_3 < 0 || s->big_values < 0 || s->global_gain < 0 || s->scalefac_compress < 0 || s->window_switch < 0)
                return -1;
            if (s->big_values > 288) return -1;
            if (joint_ms_only) s->global_gain -= 2;
            if (s->window_switch) {
                s->block_type = br_get(b, 2);
                s->mixed = br_get(b, 1);
                s->table_select[0] = br_get(b, 5);
                s->table_select[1] = br_get(b, 5);
                if (s->block_type <= 0 || s->mixed < 0 || s->table_select[0] < 0 || s->table_select[1] < 0) return -1;
                for (i = 0; i < 3; i++) {
                    s->subblock_gain[i] = br_get(b, 3);
                    if (s->subblock_gain[i] < 0) return -1;
                }
            } else {
                for (i = 0; i < 3; i++) {
                    s->table_select[i] = br_get(b, 5);
                    if (s->table_select[i] < 0) return -1;
                }
                s->region0 = br_get(b, 4);
                s->region1 = br_get(b, 3);
                if (s->region0 < 0 || s->region1 < 0) return -1;
            }
            s->preflag = lsf ? 0 : br_get(b, 1);
            s->scalefac_scale = br_get(b, 1);
            s->count1table = br_get(b, 1);
            if (s->preflag < 0 || s->scalefac_scale < 0 || s->count1table < 0) return -1;
            if (region_sizes(s, band) != 0) return -1;
        }
    }
    return main_begin;
}

static int read_scalefacs(Br *b, Gr *s, const Gr *g0, int scfsi, size_t end) {
    int sl1 = SLEN1[s->scalefac_compress];
    int sl2 = SLEN2[s->scalefac_compress];
    int j = 0, i, k, n, slen;
    memset(s->scalefac, 0, sizeof s->scalefac);
    if (s->block_type == 2) {
        n = s->mixed ? 17 : 18;
        for (i = 0; i < n; i++) {
            int v = sl1 ? br_get_to(b, sl1, end) : 0;
            if (v < 0) return -1;
            s->scalefac[j++] = v;
        }
        for (i = 0; i < 18; i++) {
            int v = sl2 ? br_get_to(b, sl2, end) : 0;
            if (v < 0) return -1;
            s->scalefac[j++] = v;
        }
        return 0;
    }
    for (k = 0; k < 4; k++) {
        n = k == 0 ? 6 : 5;
        if ((scfsi & (0x8 >> k)) == 0) {
            slen = k < 2 ? sl1 : sl2;
            for (i = 0; i < n; i++) {
                int v = slen ? br_get_to(b, slen, end) : 0;
                if (v < 0) return -1;
                s->scalefac[j++] = v;
            }
        } else {
            for (i = 0; i < n; i++) s->scalefac[j] = g0->scalefac[j], j++;
        }
    }
    s->scalefac[j] = 0;
    return 0;
}

static void lsf_expand(int slen[4], int sf, int n1, int n2, int n3) {
    int div[3] = {n3, n2, n1};
    int i;
    for (i = 0; i < 3; i++) {
        if (div[i]) {
            slen[3 - i] = sf % div[i];
            sf /= div[i];
        } else {
            slen[3 - i] = 0;
        }
    }
    slen[0] = sf;
}

static int read_scalefacs_lsf(Br *b, Gr *s, int intensity_right, size_t end) {
    int slen[4];
    int row, kind, k, i, j = 0;
    int sf = s->scalefac_compress;
    memset(s->scalefac, 0, sizeof s->scalefac);
    s->preflag = 0;
    if (intensity_right) {
        sf >>= 1;
        if (sf < 180) {
            lsf_expand(slen, sf, 6, 6, 0);
            row = 3;
        } else if (sf < 244) {
            lsf_expand(slen, sf - 180, 4, 4, 0);
            row = 4;
        } else {
            lsf_expand(slen, sf - 244, 3, 0, 0);
            row = 5;
        }
    } else if (sf < 400) {
        lsf_expand(slen, sf, 5, 4, 4);
        row = 0;
    } else if (sf < 500) {
        lsf_expand(slen, sf - 400, 5, 4, 0);
        row = 1;
    } else {
        lsf_expand(slen, sf - 500, 3, 0, 0);
        row = 2;
        s->preflag = 1;
    }
    kind = s->block_type == 2 ? (s->mixed ? 2 : 1) : 0;
    for (k = 0; k < 4; k++) {
        int n = LSF_NR[row][kind][k];
        int sl = slen[k];
        for (i = 0; i < n; i++) {
            int v = sl ? br_get_to(b, sl, end) : 0;
            if (v < 0 || j >= 40) return -1;
            s->scalefac[j++] = v;
        }
    }
    return 0;
}

static float requant(const SautiMp3 *m, int mag, int q) {
    int e, r;
    if (mag <= 0) return 0.0f;
    if (mag >= POW43_N) return 0.0f;
    e = q / 4;
    r = q - e * 4;
    if (r < 0) {
        r += 4;
        e -= 1;
    }
    return m->pow43[mag] * ldexpf(QTAB[r], e);
}

static int sample_q(const Gr *g, int sr, int index, int *q_out) {
    const int16_t *L = SFB_LONG[sr];
    const int16_t *S = SFB_SHORT[sr];
    int sfb, w, n = 0;
    int sfi = 0, sbg = 0, longband = 0, band = 0;
    if (g->block_type != 2) {
        for (sfb = 0; sfb < 22; sfb++) {
            int width = L[sfb + 1] - L[sfb];
            if (index < n + width) {
                sfi = sfb;
                sbg = 0;
                longband = 1;
                band = sfb;
                goto found;
            }
            n += width;
        }
    } else if (g->mixed) {
        for (sfb = 0; sfb < g->long_end; sfb++) {
            int width = L[sfb + 1] - L[sfb];
            if (index < n + width) {
                sfi = sfb;
                sbg = 0;
                longband = 1;
                band = sfb;
                goto found;
            }
            n += width;
        }
        for (sfb = 3; sfb < 13; sfb++) {
            int width = S[sfb + 1] - S[sfb];
            for (w = 0; w < 3; w++) {
                if (index < n + width) {
                    sfi = g->long_end + (sfb - 3) * 3 + w;
                    sbg = g->subblock_gain[w];
                    longband = 0;
                    band = sfb;
                    goto found;
                }
                n += width;
            }
        }
    } else {
        for (sfb = 0; sfb < 13; sfb++) {
            int width = S[sfb + 1] - S[sfb];
            for (w = 0; w < 3; w++) {
                if (index < n + width) {
                    sfi = sfb < 12 ? sfb * 3 + w : 36 + w;
                    sbg = g->subblock_gain[w];
                    longband = 0;
                    band = sfb;
                    goto found;
                }
                n += width;
            }
        }
    }
    return -1;
found:
    {
        int sf = g->scalefac[sfi];
        if (longband) sf += PRETAB[band] * g->preflag;
        *q_out = g->global_gain - 210 - 8 * sbg - 2 * (g->scalefac_scale + 1) * sf;
    }
    return 0;
}

static int walk_symbol(Br *b, const uint16_t *base, unsigned nn, size_t end, int *sym) {
    unsigned node = 0;
    int step;
    for (step = 0; step < 19; step++) {
        int bit = br_get_to(b, 1, end);
        uint16_t c;
        if (bit < 0) return -1;
        if (node >= nn) return -1;
        c = base[node * 2u + (unsigned)bit];
        if (c == 0) return -1;
        if (c & 0x8000u) {
            *sym = (int)(c & 0x7fffu);
            return 0;
        }
        node = c;
    }
    return -1;
}

static int read_magnitude(Br *b, int v, int linbits, size_t end, int *out) {
    int sign;
    if (v == 15 && linbits > 0) {
        int extra = br_get_to(b, linbits, end);
        if (extra < 0) return -1;
        v += extra;
    }
    if (v < 0 || v > 8206) return -1;
    if (v != 0) {
        sign = br_get_to(b, 1, end);
        if (sign < 0) return -1;
        if (sign) v = -v;
    }
    *out = v;
    return 0;
}

static int huffman_channel(const SautiMp3 *m, Br *b, Gr *g, int sr, float *xr, size_t end) {
    int region, s_index = 0;
    memset(xr, 0, 576 * sizeof(float));
    for (region = 0; region < 3; region++) {
        int pairs = g->region_size[region];
        int table = g->table_select[region];
        int ylen, linbits, p;
        if (pairs == 0) continue;
        if (table < 0 || table > 31) return -1;
        ylen = sauti_mp3_huff_ylen[table];
        linbits = sauti_mp3_huff_lin[table];
        if (table != 0 && ylen == 0) return -1;
        if (table == 0 || ylen == 0) {
            s_index += pairs * 2;
            continue;
        }
        for (p = 0; p < pairs; p++) {
            size_t save;
            int sym, x, y, vx, vy, qx, qy;
            const uint16_t *base;
            if (b->bit >= end) return -1;
            save = b->bit;
            base = sauti_mp3_nodes + sauti_mp3_huff_off[table];
            if (walk_symbol(b, base, sauti_mp3_huff_nn[table], end, &sym) != 0 || sym < 0 || sym >= ylen * ylen) {
                b->bit = save;
                return -1;
            }
            x = sym / ylen;
            y = sym % ylen;
            if (read_magnitude(b, x, linbits, end, &vx) != 0 || read_magnitude(b, y, linbits, end, &vy) != 0) {
                b->bit = save;
                return -1;
            }
            if (s_index + 1 >= 576) return -1;
            if (sample_q(g, sr, s_index, &qx) != 0 || sample_q(g, sr, s_index + 1, &qy) != 0) return -1;
            xr[s_index] = vx < 0 ? -requant(m, -vx, qx) : requant(m, vx, qx);
            xr[s_index + 1] = vy < 0 ? -requant(m, -vy, qy) : requant(m, vy, qy);
            s_index += 2;
        }
    }
    while (s_index <= 572) {
        size_t save = b->bit;
        int sym, i, stop = 0;
        const uint16_t *base = sauti_mp3_nodes + sauti_mp3_quad_off[g->count1table];
        float tmp[4];
        if (walk_symbol(b, base, sauti_mp3_quad_nn[g->count1table], end, &sym) != 0 || sym < 0 || sym > 15) {
            b->bit = save;
            break;
        }
        for (i = 0; i < 4; i++) {
            int mag = (sym >> (3 - i)) & 1;
            int sign = 0;
            int qq;
            if (mag) {
                sign = br_get_to(b, 1, end);
                if (sign < 0) {
                    b->bit = save;
                    stop = 1;
                    break;
                }
            }
            if (sample_q(g, sr, s_index + i, &qq) != 0) return -1;
            tmp[i] = mag ? (sign ? -requant(m, 1, qq) : requant(m, 1, qq)) : 0.0f;
        }
        if (stop) break;
        for (i = 0; i < 4; i++) xr[s_index + i] = tmp[i];
        s_index += 4;
    }
    if (b->bit > end) return -1;
    b->bit = end;
    return 0;
}

static int is_sf(const Gr *g, int sfb, int w) {
    if (g->block_type != 2) return sfb == 21 ? 20 : sfb;
    if (sfb > 11) sfb = 11;
    if (g->mixed) return g->long_end + (sfb - 3) * 3 + w;
    return sfb * 3 + w;
}

static int short_origin(const Gr *g, int sr, int sfb, int w, int *width) {
    const int16_t *S = SFB_SHORT[sr];
    int p = g->mixed ? 36 : 0;
    int s;
    *width = S[sfb + 1] - S[sfb];
    for (s = g->short_start; s < sfb; s++) p += 3 * (S[s + 1] - S[s]);
    return p + w * (*width);
}

static void lsf_is_gain(int scale, int sf, float *kl, float *kr) {
    int e = -(scale + 1) * ((sf + 1) >> 1);
    int q = e / 4;
    int r = e - q * 4;
    float f;
    if (r < 0) {
        r += 4;
        q -= 1;
    }
    f = ldexpf(QTAB[r], q);
    if (sf & 1) {
        *kl = f;
        *kr = 1.0f;
    } else {
        *kl = 1.0f;
        *kr = f;
    }
}

static void ms_or_is(const SautiMp3 *m, float *L, float *R, int n, int sf, int sf_max, int lsf, int iscale, int ms, int *nz) {
    int j;
    if (!*nz) {
        for (j = 0; j < n; j++) {
            if (R[j] != 0.0f) {
                *nz = 1;
                break;
            }
        }
        if (!*nz && sf >= 0 && sf < sf_max) {
            float a, b;
            if (lsf) lsf_is_gain(iscale, sf, &a, &b);
            else {
                a = m->is_kl[sf];
                b = m->is_kr[sf];
            }
            for (j = 0; j < n; j++) {
                float mid = L[j];
                L[j] = mid * a;
                R[j] = mid * b;
            }
            return;
        }
    }
    if (ms) {
        const float s = 0.7071067811865476f;
        for (j = 0; j < n; j++) {
            float mid = L[j], side = R[j];
            L[j] = (mid + side) * s;
            R[j] = (mid - side) * s;
        }
    }
}

static void stereo(const SautiMp3 *m, float *L, float *R, const Gr *g1, int sr, int ms, int is, int lsf) {
    if (is) {
        int nz_s[3] = {0, 0, 0};
        int sfb, w;
        int sf_max = lsf ? 16 : 7;
        int iscale = g1->scalefac_compress & 1;
        if (g1->short_start < 13) {
            for (sfb = 12; sfb >= g1->short_start; sfb--) {
                for (w = 0; w < 3; w++) {
                    int width, pos = short_origin(g1, sr, sfb, w, &width);
                    int sf = g1->scalefac[is_sf(g1, sfb, w)];
                    ms_or_is(m, L + pos, R + pos, width, sf, sf_max, lsf, iscale, ms, &nz_s[w]);
                }
            }
        }
        {
            int nz = nz_s[0] | nz_s[1] | nz_s[2];
            const int16_t *Lb = SFB_LONG[sr];
            for (sfb = g1->long_end - 1; sfb >= 0; sfb--) {
                int width = Lb[sfb + 1] - Lb[sfb];
                int sf = g1->scalefac[is_sf(g1, sfb, 0)];
                ms_or_is(m, L + Lb[sfb], R + Lb[sfb], width, sf, sf_max, lsf, iscale, ms, &nz);
            }
        }
    } else if (ms) {
        int i;
        for (i = 0; i < 576; i++) {
            float mid = L[i], side = R[i];
            L[i] = mid + side;
            R[i] = mid - side;
        }
    }
}

static int reorder_short(float *xr, int sr, int switch_samples, int short_start) {
    const int16_t *S = SFB_SHORT[sr];
    float tmp[576];
    int sfb, w, k, pos = switch_samples;
    memcpy(tmp, xr, sizeof tmp);
    for (sfb = short_start; sfb < 13; sfb++) {
        int width = S[sfb + 1] - S[sfb];
        for (w = 0; w < 3; w++) {
            for (k = 0; k < width; k++) {
                int freq = S[sfb] + k;
                xr[(freq / 6) * 18 + w * 6 + (freq % 6)] = tmp[pos++];
            }
        }
    }
    return pos == 576 ? 0 : -1;
}

static void antialias(const SautiMp3 *m, float *xr, int nsb) {
    sauti_mp3_antialias_asm(xr, m->cs, m->ca, nsb);
}

static void imdct36(const SautiMp3 *m, const float *X, float *y) {
    int i;
    for (i = 0; i < 36; i++) y[i] = sauti_mp3_imdct_row_asm(X, m->c36[i], 18);
}

static void overlap18(float *ov, const float *y, const float *win, float *t) {
    /* Długi blok. Krótki zostaje w imdct_short_sb. */
    sauti_mp3_overlap18_asm(ov, y, win, t);
}

static void imdct_short_sb(const SautiMp3 *m, const float *X, float *ov, float *t) {
    float y[3][12];
    int w, i;
    /* Trzy okna co 6 próbek. Pierwsze 6 wyjść to sam poprzedni ogon (okno start
       ma tam zera). Górne 6 poprzedniego ogona zastępuje ten blok, nie dodaje się. */
    for (w = 0; w < 3; w++) {
        for (i = 0; i < 12; i++)
            y[w][i] = sauti_mp3_imdct_row_asm(X + w * 6, m->c12[i], 6) * m->win12[i];
    }
    for (i = 0; i < 6; i++) {
        t[i] = ov[i];
        t[6 + i] = ov[6 + i] + y[0][i];
        t[12 + i] = y[0][6 + i] + y[1][i];
        ov[i] = y[1][6 + i] + y[2][i];
        ov[6 + i] = y[2][6 + i];
        ov[12 + i] = 0.0f;
    }
}

static void freq_invert(float *t, int sb) {
    int i;
    if ((sb & 1) == 0) return;
    for (i = 1; i < 18; i += 2) t[i] = -t[i];
}

static void imdct_channel(SautiMp3 *m, const Gr *g, float *xr, float ov[32][18], float slots[18][32]) {
    int sb, s;
    int nalias = 0;
    if (g->block_type != 2) nalias = 31;
    else if (g->mixed) nalias = 1;
    antialias(m, xr, nalias);
    for (sb = 0; sb < 32; sb++) {
        float t[18];
        int short_sb = g->block_type == 2 && !(g->mixed && sb < 2);
        if (short_sb) imdct_short_sb(m, xr + sb * 18, ov[sb], t);
        else {
            float y[36];
            int wtype = g->block_type == 2 ? 0 : g->block_type;
            imdct36(m, xr + sb * 18, y);
            overlap18(ov[sb], y, m->win[wtype], t);
        }
        freq_invert(t, sb);
        for (s = 0; s < 18; s++) slots[s][sb] = t[s];
    }
}

static void synth_slot(SautiMp3 *m, float *fifo, const float *sb, float *pcm) {
    float u[512];
    int i, j;
    memmove(fifo + 64, fifo, 960 * sizeof(float));
    for (i = 0; i < 64; i++) fifo[i] = sauti_mp3_dot_asm(m->ncos[i], sb, 32);
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 32; j++) {
            u[i * 64 + j] = fifo[i * 128 + j];
            u[i * 64 + 32 + j] = fifo[i * 128 + 96 + j];
        }
    }
    for (i = 0; i < 512; i++) u[i] *= m->D[i];
    for (j = 0; j < 32; j++) pcm[j] = sauti_mp3_stride_sum_asm(u + j, 32, 16);
}

static void synth_granule(SautiMp3 *m, float slots[2][18][32], int channels, float *dst) {
    int s, t, ch;
    for (s = 0; s < 18; s++) {
        float pcm[2][32];
        for (ch = 0; ch < channels; ch++) synth_slot(m, m->fifo[ch], slots[ch][s], pcm[ch]);
        for (t = 0; t < 32; t++) {
            for (ch = 0; ch < channels; ch++) *dst++ = pcm[ch][t];
        }
    }
}

static int decode_body(SautiMp3 *m, Br *b, Gr g[2][2], const int *scfsi1, int channels, int band, int ms, int is, int lsf, float *dst) {
    float xr[2][576];
    int gr, ch;
    int ngr = lsf ? 1 : 2;
    for (gr = 0; gr < ngr; gr++) {
        float slots[2][18][32];
        for (ch = 0; ch < channels; ch++) {
            Gr *s = &g[gr][ch];
            size_t start = b->bit;
            size_t end = start + (size_t)s->part2_3;
            int scfsi = gr == 0 ? 0 : scfsi1[ch];
            if (end > b->nbits) return -1;
            if (lsf) {
                if (read_scalefacs_lsf(b, s, is && ch == 1, end) != 0) return -1;
            } else if (read_scalefacs(b, s, &g[0][ch], scfsi, end) != 0) {
                return -1;
            }
            if (huffman_channel(m, b, s, band, xr[ch], end) != 0) return -1;
        }
        if (channels == 2 && (ms || is)) stereo(m, xr[0], xr[1], &g[gr][1], band, ms, is, lsf);
        for (ch = 0; ch < channels; ch++) {
            Gr *s = &g[gr][ch];
            if (s->block_type == 2 && reorder_short(xr[ch], band, s->switch_samples, s->short_start) != 0) return -1;
            imdct_channel(m, s, xr[ch], m->overlap[ch], slots[ch]);
        }
        synth_granule(m, slots, channels, dst + (size_t)gr * 576u * (size_t)channels);
    }
    return 0;
}

static void silence_frame(SautiMp3 *m, Gr g[2][2], int channels, int lsf, float *dst) {
    int gr, ch;
    int ngr = lsf ? 1 : 2;
    for (gr = 0; gr < ngr; gr++) {
        float slots[2][18][32];
        float xr[576];
        memset(xr, 0, sizeof xr);
        for (ch = 0; ch < channels; ch++) imdct_channel(m, &g[gr][ch], xr, m->overlap[ch], slots[ch]);
        synth_granule(m, slots, channels, dst + (size_t)gr * 576u * (size_t)channels);
    }
}

static int append_main(SautiMp3 *m, const uint8_t *src, int n) {
    if (n < 0) return -1;
    if (m->res_len > RES_KEEP) {
        memmove(m->res, m->res + m->res_len - RES_KEEP, (size_t)RES_KEEP);
        m->res_len = RES_KEEP;
    }
    if (m->res_len + n > RES_MAX) return -1;
    if (n) memcpy(m->res + m->res_len, src, (size_t)n);
    m->res_len += n;
    return 0;
}

/* 11172-3: CRC-16, x^16+x^15+x^2+1, start 0xFFFF, od najstarszego bitu.
   Layer III: dolne 16 bitów nagłówka i bajty side info.
   Layer II: dolne 16 bitów nagłówka, potem bity alokacji i scfsi. */
static void crc16_bit(uint16_t *c, unsigned bit) {
    unsigned hi = (*c >> 15) & 1u;
    *c = (uint16_t)(*c << 1);
    if (hi ^ (bit & 1u)) *c ^= 0x8005u;
}

static void crc16_byte(uint16_t *c, unsigned byte) {
    int b;
    for (b = 7; b >= 0; b--) crc16_bit(c, (byte >> b) & 1u);
}

static int crc_ok(const uint8_t *frame, int side_bytes) {
    uint16_t c = 0xFFFFu;
    uint16_t stored;
    int i;
    crc16_byte(&c, frame[2]);
    crc16_byte(&c, frame[3]);
    for (i = 0; i < side_bytes; i++) crc16_byte(&c, frame[6 + i]);
    stored = (uint16_t)((frame[4] << 8) | frame[5]);
    return c == stored;
}

static int take_frame(SautiMp3 *m, const uint8_t *frame, const Hdr *h, float *dst) {
    int side_bytes = h->side_bytes;
    int hdr_bytes = 4 + (h->crc ? 2 : 0);
    int main_len, main_begin, pos;
    int scfsi1[2] = {0, 0};
    int joint = h->mode == 1;
    int ms = joint && (h->mode_ext & 2) != 0;
    int is = joint && (h->mode_ext & 1) != 0;
    Gr g[2][2];
    Br side, body;
    const uint8_t *main_ptr;
    if (hdr_bytes + side_bytes > h->frame_bytes) return -1;
    main_len = h->frame_bytes - hdr_bytes - side_bytes;
    if (main_len < 0) return -1;
    main_ptr = frame + hdr_bytes + side_bytes;
    /* Zła suma nie kończy pliku: ramka jest ciszą długich bloków, a main data
       i tak wchodzi do zbiornika (następna ramka ma na nie main_data_begin). */
    if (h->crc && !crc_ok(frame, side_bytes)) {
        Gr z[2][2];
        if (append_main(m, main_ptr, main_len) != 0) return -1;
        memset(z, 0, sizeof z);
        silence_frame(m, z, h->channels, h->lsf, dst);
        return 0;
    }
    side.p = frame + hdr_bytes;
    side.nbits = (size_t)side_bytes * 8u;
    side.bit = 0;
    main_begin = read_side(&side, g, scfsi1, h->channels, ms && !is, h->band, h->lsf);
    if (main_begin < 0) return -1;
    if (append_main(m, main_ptr, main_len) != 0) return -1;
    pos = m->res_len - main_len - main_begin;
    if (pos < 0) {
        silence_frame(m, g, h->channels, h->lsf, dst);
        return 0;
    }
    body.p = m->res;
    body.nbits = (size_t)m->res_len * 8u;
    body.bit = (size_t)pos * 8u;
    return decode_body(m, &body, g, scfsi1, h->channels, h->band, ms, is, h->lsf, dst);
}

static size_t skip_id3v2(const uint8_t *data, size_t n) {
    size_t sz, total;
    if (n < 10) return 0;
    if (data[0] != 'I' || data[1] != 'D' || data[2] != '3') return 0;
    if ((data[6] | data[7] | data[8] | data[9]) & 0x80u) return 0;
    sz = ((size_t)(data[6] & 0x7f) << 21) | ((size_t)(data[7] & 0x7f) << 14) | ((size_t)(data[8] & 0x7f) << 7) | (size_t)(data[9] & 0x7f);
    total = 10u + sz + ((data[5] & 0x10u) ? 10u : 0u);
    if (total > n) return n;
    return total;
}

/* Długość audio bez końcowego ID3v1 i bez stopki APEv2.
   Najpierw 128 B „TAG”, potem stopka: wersja 1000 albo 2000, rozmiar to pola
   razem ze stopką (bez nagłówka), rozmiar mieści się przed nią, pól jest
   co najwyżej 4096, bit 0x20000000 zgaszony. Inna stopka nie skraca bufora
   i nie sięga przed jego początek. */
static size_t audio_limit(const uint8_t *data, size_t n) {
    size_t end = n;
    uint32_t version, size, count, flags;
    size_t foot;
    if (!data) return 0;
    if (end >= 128 && memcmp(data + end - 128, "TAG", 3) == 0) end -= 128;
    if (end < 32 || memcmp(data + end - 32, "APETAGEX", 8) != 0) return end;
    foot = end - 32;
    version = (uint32_t)data[foot + 8] | ((uint32_t)data[foot + 9] << 8) | ((uint32_t)data[foot + 10] << 16) | ((uint32_t)data[foot + 11] << 24);
    size = (uint32_t)data[foot + 12] | ((uint32_t)data[foot + 13] << 8) | ((uint32_t)data[foot + 14] << 16) | ((uint32_t)data[foot + 15] << 24);
    count = (uint32_t)data[foot + 16] | ((uint32_t)data[foot + 17] << 8) | ((uint32_t)data[foot + 18] << 16) | ((uint32_t)data[foot + 19] << 24);
    flags = (uint32_t)data[foot + 20] | ((uint32_t)data[foot + 21] << 8) | ((uint32_t)data[foot + 22] << 16) | ((uint32_t)data[foot + 23] << 24);
    if ((version == 1000u || version == 2000u) && size >= 32u && count <= 4096u && (flags & 0x20000000u) == 0 &&
        (size_t)(size - 32u) <= foot)
        end = foot - (size_t)(size - 32u);
    return end;
}

/* 1 = ta pozycja jest ramką do zdekodowania, 0 = przesuń się o bajt, -1 = koniec.
   *free_base to rozmiar ramki free format bez paddingu; 0 dopóki go nie znamy. */
static int consider_frame(const uint8_t *data, size_t n, size_t off, int any, int allow_lsf, int have_fmt, int sr, int ch, int *free_base, Hdr *h) {
    Hdr nxt;
    int learned = free_base ? *free_base : 0;
    if (parse_header(data + off, n - off, h) != 0 || (!allow_lsf && h->lsf)) return any ? -1 : 0;
    if (have_fmt && ((learned > 0) != (h->bitrate == 0))) return -1;
    if (h->bitrate == 0 && !resolve_free(data, n, off, &learned, h)) return any ? -1 : 0;
    if (off + (size_t)h->frame_bytes > n) return any ? -1 : 0;
    if (off + (size_t)h->frame_bytes + 4 <= n &&
        (parse_header(data + off + (size_t)h->frame_bytes, n - off - (size_t)h->frame_bytes, &nxt) != 0 || nxt.band != h->band) &&
        !any)
        return 0;
    if (have_fmt && (h->sample_rate != sr || h->channels != ch)) return -1;
    if (free_base) *free_base = learned;
    return 1;
}

/* Znacznik od p. lead i tail to próbki na kanał do odcięcia z całego PCM. */
static int lame_tag(const uint8_t *end, const uint8_t *p, int spf, int *lead, int *tail) {
    uint32_t flags;
    int delay, pad, start, endcut;
    if (p + 8 > end) return 0;
    if (memcmp(p, "Xing", 4) != 0 && memcmp(p, "Info", 4) != 0) return 0;
    flags = ((uint32_t)p[4] << 24) | ((uint32_t)p[5] << 16) | ((uint32_t)p[6] << 8) | p[7];
    if (flags & ~0xfu) return 0;
    p += 8;
    if (flags & 1u) {
        if (p + 4 > end) return 0;
        p += 4;
    }
    if (flags & 2u) {
        if (p + 4 > end) return 0;
        p += 4;
    }
    if (flags & 4u) {
        if (p + 100 > end) return 0;
        p += 100;
    }
    if (flags & 8u) {
        if (p + 4 > end) return 0;
        p += 4;
    }
    if (p + 24 > end) return 0;
    if (memcmp(p, "LAME", 4) != 0 && memcmp(p, "Lavc", 4) != 0 && memcmp(p, "Lavf", 4) != 0) return 0;
    p += 21;
    delay = ((int)p[0] << 4) | (p[1] >> 4);
    pad = ((int)(p[1] & 0x0f) << 8) | p[2];
    if (pad < 529) return 0;
    start = spf + delay + 529;
    endcut = pad - 529;
    if (start < 0 || endcut < 0) return 0;
    *lead = start;
    *tail = endcut;
    return 1;
}

/* Pierwsza ramka Xing/Info. Przy CRC LAME 3.100 kładzie magic o dwa bajty wcześniej
   (koniec side info), a słowo CRC jest już liczone z tego układu. */
static int lame_gap(const uint8_t *frame, int nbytes, int *lead, int *tail) {
    Hdr h;
    const uint8_t *end;
    int hdr, early;
    *lead = 0;
    *tail = 0;
    if (!frame || nbytes < 8 || parse_header(frame, (size_t)nbytes, &h) != 0) return 0;
    /* Wolny bitrate ma frame_bytes == 0: długość podał już wołający. */
    if (h.frame_bytes > 0 && h.frame_bytes < nbytes) nbytes = h.frame_bytes;
    end = frame + nbytes;
    hdr = 4 + (h.crc ? 2 : 0);
    if (hdr + h.side_bytes + 8 <= nbytes && lame_tag(end, frame + hdr + h.side_bytes, h.spf, lead, tail)) return 1;
    early = 4 + h.side_bytes;
    if (h.crc && early + 8 <= nbytes && lame_tag(end, frame + early, h.spf, lead, tail)) return 1;
    *lead = 0;
    *tail = 0;
    return 0;
}

/* Emphasis 0 i zastrzeżone 2 nie ruszają próbek. 1 odwraca preemfazę CD
   50/15 µs: H(s) = (1 + s·15e-6) / (1 + s·50e-6), wzmocnienie przy DC równe 1.
   3 jest półką odwrotną do ITU-T J.17: ω0 = 3000 rad/s, wzmocnienie przy DC
   równe sqrt(75), przy wysokich częstotliwościach 1. Współczynniki z
   przekształcenia dwuliniowego. Stan przechodzi między ramkami. */
static void emphasis_drop(SautiMp3 *m) {
    int i;
    for (i = 0; i < L2_OUT_MAX; i++) m->ex[i] = m->ey[i] = 0.0;
    m->e_on = 0;
}

static void apply_emphasis(SautiMp3 *m, float *pcm, int nsamp, int ch, int sr, int emphasis) {
    int c, i;
    if (!m || !pcm || nsamp < 1 || ch < 1 || ch > L2_OUT_MAX || sr < 1) return;
    if (emphasis != 1 && emphasis != 3) {
        emphasis_drop(m);
        return;
    }
    if (!m->e_on || m->e_sr != sr || m->e_mode != emphasis) {
        double tz, tp, g, k, a0;
        emphasis_drop(m);
        if (emphasis == 1) {
            tz = 15e-6;
            tp = 50e-6;
            g = 1.0;
        } else {
            double w0 = 3000.0;
            tp = 1.0 / w0;
            tz = 1.0 / (w0 * sqrt(75.0));
            g = sqrt(75.0);
        }
        k = 2.0 * (double)sr;
        a0 = 1.0 + tp * k;
        m->eb0 = g * (1.0 + tz * k) / a0;
        m->eb1 = g * (1.0 - tz * k) / a0;
        m->ea1 = (1.0 - tp * k) / a0;
        m->e_sr = sr;
        m->e_mode = emphasis;
        m->e_on = 1;
    }
    for (c = 0; c < ch; c++) {
        double x1 = m->ex[c];
        double y1 = m->ey[c];
        for (i = 0; i < nsamp; i++) {
            double x = (double)pcm[(size_t)i * (size_t)ch + (size_t)c];
            double y = m->eb0 * x + m->eb1 * x1 - m->ea1 * y1;
            pcm[(size_t)i * (size_t)ch + (size_t)c] = (float)y;
            x1 = x;
            y1 = y;
        }
        m->ex[c] = x1;
        m->ey[c] = y1;
    }
    for (c = ch; c < L2_OUT_MAX; c++) m->ex[c] = m->ey[c] = 0.0;
}

static int decode_layer3(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels, int allow_lsf) {
    SautiMp3 *m;
    float *out = NULL;
    const uint8_t *gap_frame = NULL;
    size_t cap = 0, got = 0, off;
    int sr = 0, ch = 0, any = 0, gap_bytes = 0, free_base = 0;
    if (!pcm || !frames || !sample_rate || !channels) return -1;
    *pcm = NULL;
    *frames = 0;
    *sample_rate = 0;
    *channels = 0;
    if (!data || n == 0) return -1;
    n = audio_limit(data, n);
    m = sauti_mp3_new();
    if (!m) return -1;
    off = skip_id3v2(data, n);
    while (off + 4 <= n) {
        Hdr h;
        float *frame;
        size_t need;
        int step = consider_frame(data, n, off, any, allow_lsf, any, sr, ch, &free_base, &h);
        if (step < 0) break;
        if (step == 0) {
            off += 1;
            continue;
        }
        if (!any) {
            gap_frame = data + off;
            gap_bytes = h.frame_bytes;
        }
        need = (got + (size_t)h.spf) * (size_t)h.channels;
        if (need > cap) {
            size_t ncap = cap ? cap * 2u : (size_t)h.spf * (size_t)h.channels * 8u;
            float *p;
            while (ncap < need) ncap *= 2u;
            p = (float *)realloc(out, ncap * sizeof(float));
            if (!p) {
                free(out);
                sauti_mp3_free(m);
                return -1;
            }
            out = p;
            cap = ncap;
        }
        frame = out + got * (size_t)h.channels;
        if (take_frame(m, data + off, &h, frame) != 0) {
            free(out);
            sauti_mp3_free(m);
            return -1;
        }
        apply_emphasis(m, frame, h.spf, h.channels, h.sample_rate, h.emphasis);
        sr = h.sample_rate;
        ch = h.channels;
        got += (size_t)h.spf;
        any = 1;
        off += (size_t)h.frame_bytes;
    }
    sauti_mp3_free(m);
    if (!any) {
        free(out);
        return -1;
    }
    if (gap_frame) {
        int lead = 0, tail = 0;
        if (lame_gap(gap_frame, gap_bytes, &lead, &tail)) {
            size_t cut = (size_t)lead + (size_t)tail;
            if (cut < got) {
                size_t keep = got - cut;
                memmove(out, out + (size_t)lead * (size_t)ch, keep * (size_t)ch * sizeof(float));
                got = keep;
            }
        }
    }
    *pcm = out;
    *frames = got;
    *sample_rate = sr;
    *channels = ch;
    return 0;
}

int sauti_mp3_decode_mpeg1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels) {
    return decode_layer3(data, n, pcm, frames, sample_rate, channels, 0);
}

int sauti_mp3_decode_layer3(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels) {
    return decode_layer3(data, n, pcm, frames, sample_rate, channels, 1);
}

static void decoder_reset(SautiMp3 *m) {
    memset(m->overlap, 0, sizeof m->overlap);
    memset(m->fifo, 0, sizeof m->fifo);
    m->res_len = 0;
    emphasis_drop(m);
    m->e_sr = 0;
    m->e_mode = 0;
}

struct SautiMp3Stream {
    SautiMp3 *dec;
    const uint8_t *data;
    size_t n;
    uint32_t *off;
    uint32_t *len;
    size_t nframes;
    size_t fi;
    int sr;
    int ch;
    int base_ch;
    int spf;
    uint64_t total;
    uint64_t pos;
    int lead;
    int tail;
    float *pcm;
    int have;
    int at;
    int layer;
    float scale[64];
};

static int parse_layer2(const uint8_t *p, size_t n, Hdr *h);
static int parse_layer1(const uint8_t *p, size_t n, Hdr *h);
static int resolve_free_l1(const uint8_t *data, size_t n, size_t off, int *base, Hdr *h);
static int resolve_free_l2(const uint8_t *data, size_t n, size_t off, int *base, Hdr *h);
static int l2_tables_ok(void);
static int l2_present_channels(const uint8_t *frame, const Hdr *h, const float scale[64]);
static int decode_layer2_frame(SautiMp3 *m, const uint8_t *frame, const Hdr *h, const float scale[64], float *dst, int *out_ch);
static int decode_layer1_frame(SautiMp3 *m, const uint8_t *frame, const Hdr *h, const float scale[64], float *dst);

/* Warstwa I (bity 11) albo II (bity 10). Przed pierwszą ramką fałszywy sync
   — brak następnego nagłówka tej warstwy i tej częstotliwości — jest pomijany.
   Free format warstwy I oraz warstwy II uczy się długości tutaj.
   *free_base zapisujemy dopiero, gdy ramka zostaje. */
static int consider_sublayer(const uint8_t *data, size_t n, size_t off, int any, int sr, int ch, int *free_base, Hdr *h, int layer) {
    Hdr nxt;
    int pr, nr, learned;
    if (layer == 1) pr = parse_layer1(data + off, n - off, h);
    else pr = parse_layer2(data + off, n - off, h);
    if (pr != 0) return any ? -1 : 0;
    learned = free_base ? *free_base : 0;
    if (h->bitrate == 0) {
        int ok = 0;
        if (free_base && layer == 1) ok = resolve_free_l1(data, n, off, &learned, h);
        else if (free_base && layer == 2) ok = resolve_free_l2(data, n, off, &learned, h);
        if (!ok) return any ? -1 : 0;
    }
    if (h->frame_bytes < 4 || off + (size_t)h->frame_bytes > n) return any ? -1 : 0;
    if (!any && off + (size_t)h->frame_bytes + 4 <= n) {
        if (layer == 1) nr = parse_layer1(data + off + (size_t)h->frame_bytes, n - off - (size_t)h->frame_bytes, &nxt);
        else nr = parse_layer2(data + off + (size_t)h->frame_bytes, n - off - (size_t)h->frame_bytes, &nxt);
        if (nr != 0 || nxt.sample_rate != h->sample_rate) return 0;
    }
    if (any && (h->sample_rate != sr || h->channels != ch)) return -1;
    if (free_base) *free_base = learned;
    return 1;
}

/* 1 = ramka, 0 = bajt dalej, -1 = koniec. locked to warstwa pierwszej ramki (1, 2 albo 3). */
static int consider_stream(const uint8_t *data, size_t n, size_t off, int any, int sr, int ch, int locked, int *free_base, Hdr *h) {
    uint32_t w;
    int bits;
    if (n - off < 4) return any ? -1 : 0;
    w = ((uint32_t)data[off] << 24) | ((uint32_t)data[off + 1] << 16) | ((uint32_t)data[off + 2] << 8) | data[off + 3];
    if ((w >> 21) != 0x7FFu) return any ? -1 : 0;
    bits = (int)((w >> 17) & 3u);
    if (any) {
        int want = locked == 1 ? 3 : locked == 2 ? 2 : 1;
        if (bits != want) return -1;
    }
    if (bits == 1) return consider_frame(data, n, off, any, 1, any, sr, ch, free_base, h);
    if (bits == 2) return consider_sublayer(data, n, off, any, sr, ch, free_base, h, 2);
    if (bits == 3) return consider_sublayer(data, n, off, any, sr, ch, free_base, h, 1);
    return any ? -1 : 0;
}

SautiMp3Stream *sauti_mp3_open(const uint8_t *data, size_t n, int *sample_rate, int *channels, uint64_t *frames) {
    SautiMp3Stream *s;
    size_t off, cap = 0;
    int any = 0, sr = 0, base = 0, present = 0, free_base = 0;
    if (sample_rate) *sample_rate = 0;
    if (channels) *channels = 0;
    if (frames) *frames = 0;
    if (!data || n == 0) return NULL;
    s = (SautiMp3Stream *)calloc(1, sizeof *s);
    if (!s) return NULL;
    s->dec = sauti_mp3_new();
    if (!s->dec) {
        free(s);
        return NULL;
    }
    s->data = data;
    n = audio_limit(data, n);
    s->n = n;
    off = skip_id3v2(data, n);
    while (off + 4 <= n) {
        Hdr h;
        int step = consider_stream(data, n, off, any, sr, base, s->layer, &free_base, &h);
        uint32_t *no, *nl;
        if (step < 0) break;
        if (step == 0) {
            off += 1;
            continue;
        }
        if (off > UINT32_MAX || (size_t)h.frame_bytes > UINT32_MAX) {
            sauti_mp3_close(s);
            return NULL;
        }
        if (!any) {
            int i;
            if (h.layer == 2 && !l2_tables_ok()) {
                sauti_mp3_close(s);
                return NULL;
            }
            if (h.layer == 1 || h.layer == 2) {
                for (i = 0; i < 64; i++) s->scale[i] = (float)exp2((3.0 - (double)i) / 3.0);
            }
            sr = h.sample_rate;
            base = h.channels;
            present = h.channels;
            if (h.layer == 2) {
                int p = l2_present_channels(data + off, &h, s->scale);
                if (p > 0) present = p;
            }
            s->spf = h.spf;
            s->layer = h.layer;
        } else if (h.layer == 2) {
            int p = l2_present_channels(data + off, &h, s->scale);
            if (p > 0 && p != present) break;
        }
        if (s->nframes == cap) {
            size_t ncap = cap ? cap * 2u : 64u;
            no = (uint32_t *)realloc(s->off, ncap * sizeof(uint32_t));
            if (!no) {
                sauti_mp3_close(s);
                return NULL;
            }
            s->off = no;
            nl = (uint32_t *)realloc(s->len, ncap * sizeof(uint32_t));
            if (!nl) {
                sauti_mp3_close(s);
                return NULL;
            }
            s->len = nl;
            cap = ncap;
        }
        s->off[s->nframes] = (uint32_t)off;
        s->len[s->nframes] = (uint32_t)h.frame_bytes;
        s->nframes++;
        any = 1;
        off += (size_t)h.frame_bytes;
    }
    if (!any || base < 1 || base > 2 || present < 1 || present > L2_OUT_MAX || s->spf < 1) {
        sauti_mp3_close(s);
        return NULL;
    }
    s->sr = sr;
    s->base_ch = base;
    s->ch = present;
    s->total = (uint64_t)s->nframes * (uint64_t)s->spf;
    if (s->layer == 3 && s->len[0] <= s->n - s->off[0]) {
        int lead = 0, tail = 0;
        if (lame_gap(s->data + s->off[0], (int)s->len[0], &lead, &tail)) {
            uint64_t cut = (uint64_t)lead + (uint64_t)tail;
            if (cut < s->total) {
                s->lead = lead;
                s->tail = tail;
                s->total -= cut;
            }
        }
    }
    s->pcm = (float *)malloc((size_t)s->spf * (size_t)present * sizeof(float));
    if (!s->pcm) {
        sauti_mp3_close(s);
        return NULL;
    }
    if (sample_rate) *sample_rate = sr;
    if (channels) *channels = present;
    if (frames) *frames = s->total;
    return s;
}

static int pull_frame(SautiMp3Stream *s) {
    Hdr h;
    const uint8_t *p;
    size_t left;
    int rc;
    if (s->fi >= s->nframes) return -1;
    p = s->data + s->off[s->fi];
    left = s->n - s->off[s->fi];
    if (s->layer == 3) {
        if (parse_header(p, left, &h) != 0) return -1;
        if (h.bitrate == 0) {
            if ((size_t)s->len[s->fi] > left) return -1;
            h.frame_bytes = (int)s->len[s->fi];
        }
        if (h.spf != s->spf || h.channels != s->ch) return -1;
        if (take_frame(s->dec, p, &h, s->pcm) != 0) return -1;
        apply_emphasis(s->dec, s->pcm, h.spf, h.channels, h.sample_rate, h.emphasis);
    } else if (s->layer == 2 || s->layer == 1) {
        rc = s->layer == 2 ? parse_layer2(p, left, &h) : parse_layer1(p, left, &h);
        if (rc != 0) return -1;
        if ((s->layer == 1 || s->layer == 2) && h.bitrate == 0) {
            if (s->len[s->fi] < 4 || (size_t)s->len[s->fi] > left) return -1;
            h.frame_bytes = (int)s->len[s->fi];
        }
        if (h.frame_bytes != (int)s->len[s->fi] || h.spf != s->spf) return -1;
        if (s->layer == 2) {
            int och = 0;
            if (h.channels != s->base_ch) return -1;
            if ((size_t)h.frame_bytes > left) return -1;
            rc = decode_layer2_frame(s->dec, p, &h, s->scale, s->pcm, &och);
            if (rc != 0 || och != s->ch) return -1;
            apply_emphasis(s->dec, s->pcm, h.spf, s->ch, h.sample_rate, h.emphasis);
        } else {
            if (h.channels != s->ch) return -1;
            if ((size_t)h.frame_bytes > left) return -1;
            rc = decode_layer1_frame(s->dec, p, &h, s->scale, s->pcm);
            if (rc != 0) return -1;
            apply_emphasis(s->dec, s->pcm, h.spf, h.channels, h.sample_rate, h.emphasis);
        }
    } else {
        return -1;
    }
    s->fi++;
    s->have = s->spf * s->ch;
    s->at = 0;
    return 0;
}

static size_t read_raw(SautiMp3Stream *s, float *dst, size_t frames) {
    size_t done = 0;
    if (!s || !dst || frames == 0) return 0;
    while (done < frames) {
        size_t avail, n;
        if (s->at >= s->have) {
            if (pull_frame(s) != 0) {
                s->fi = s->nframes;
                s->have = 0;
                s->at = 0;
                break;
            }
        }
        avail = (size_t)(s->have - s->at) / (size_t)s->ch;
        n = frames - done;
        if (n > avail) n = avail;
        memcpy(dst + done * (size_t)s->ch, s->pcm + s->at, n * (size_t)s->ch * sizeof(float));
        s->at += (int)(n * (size_t)s->ch);
        s->pos += n;
        done += n;
    }
    return done;
}

size_t sauti_mp3_read(SautiMp3Stream *s, float *dst, size_t frames) {
    uint64_t end;
    if (!s || !dst || frames == 0) return 0;
    while (s->pos < (uint64_t)s->lead) {
        float junk[1152 * L2_OUT_MAX];
        uint64_t left = (uint64_t)s->lead - s->pos;
        size_t chunk = left > 1152u ? 1152u : (size_t)left;
        if (read_raw(s, junk, chunk) == 0) return 0;
    }
    end = s->total + (uint64_t)s->lead;
    if (s->pos >= end) return 0;
    if ((uint64_t)frames > end - s->pos) frames = (size_t)(end - s->pos);
    return read_raw(s, dst, frames);
}

int sauti_mp3_seek(SautiMp3Stream *s, uint64_t frame) {
    uint64_t raw;
    if (!s || frame > s->total) return 0;
    raw = frame + (uint64_t)s->lead;
    if (raw < s->pos) {
        decoder_reset(s->dec);
        s->fi = 0;
        s->have = 0;
        s->at = 0;
        s->pos = 0;
    }
    while (s->pos < raw) {
        float junk[1152 * L2_OUT_MAX];
        uint64_t left = raw - s->pos;
        size_t chunk = left > 1152u ? 1152u : (size_t)left;
        if (read_raw(s, junk, chunk) == 0) return 0;
    }
    return 1;
}

void sauti_mp3_close(SautiMp3Stream *s) {
    if (!s) return;
    sauti_mp3_free(s->dec);
    free(s->off);
    free(s->len);
    free(s->pcm);
    free(s);
}

/* Alokacja Layer II. MPEG-1: ISO 11172-3 tablice B.2a–B.2d (bitrate na kanał).
   Liczby z ETS 300 401 tablice 13 i 14 oraz z tych samych tablic w przekładzie
   aneksu. MPEG-2 (16 / 22,05 / 24 kHz): jedna tablica, ISO 13818-3 B.1.
   MPEG-2.5 (11,025 / 12 / 8 kHz) bierze tę samą tablicę. To nie jest w 13818-3.
   Układ własny: klasa wiersza na podpasmo. Wiersz 0–1 tablicy B.2d w druku
   powtarza 8191 i gubi 1023; tu jest ten sam ciąg co B.2c (1023 jest, 8191 raz). */
static const uint16_t L2_LEVELS[8][15] = {
    {3, 7, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 16383, 32767, 65535},
    {3, 5, 7, 9, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 65535},
    {3, 5, 7, 9, 15, 31, 65535},
    {3, 5, 65535},
    {3, 5, 9, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 16383, 32767},
    {3, 5, 9, 15, 31, 63, 127},
    {3, 5, 7, 9, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 16383},
    {3, 5, 9},
};
static const uint8_t L2_NLEV[8] = {15, 15, 7, 3, 15, 7, 15, 3};
static const uint8_t L2_NBAL[8] = {4, 4, 3, 2, 4, 3, 4, 2};
/* -1 = podpasmo poza sblimit. Wiersze: B.2a, B.2b, B.2c, B.2d, 13818-3 B.1. */
static const int8_t L2_CLASS[5][32] = {
    {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, -1, -1, -1, -1, -1},
    {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, -1, -1},
    {4, 4, 5, 5, 5, 5, 5, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    {6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, -1, -1},
};
static const int L2_SBLIMIT[5] = {27, 30, 8, 12, 30};

static int l2_tables_ok(void) {
    static const int expect_sum[5] = {88, 94, 26, 38, 75};
    int t, sb;
    for (t = 0; t < 5; t++) {
        int sum = 0;
        for (sb = 0; sb < 32; sb++) {
            int c = L2_CLASS[t][sb];
            int nb = c < 0 ? 0 : (int)L2_NBAL[c];
            if ((sb < L2_SBLIMIT[t]) != (nb != 0)) return 0;
            sum += nb;
        }
        if (sum != expect_sum[t]) return 0;
    }
    return 1;
}

/* Nagłówki tablic B.2 dla bitrate z listy, na kanał. Poza tą listą zwraca -1
   (w tym ponad 192 kb/s na kanał). Free format wybiera l2_free_table.
   MPEG-2 i 2.5 nie wołają tej funkcji: zawsze tablica o indeksie 4. */
static int l2_table(int sr_index, int kbps_ch) {
    if (sr_index == 1) {
        if (kbps_ch == 32 || kbps_ch == 48) return 2;
        if (kbps_ch == 56 || kbps_ch == 64 || kbps_ch == 80 || kbps_ch == 96 || kbps_ch == 112 || kbps_ch == 128 ||
            kbps_ch == 160 || kbps_ch == 192)
            return 0;
        return -1;
    }
    if (sr_index == 0 || sr_index == 2) {
        if (kbps_ch == 32 || kbps_ch == 48) return sr_index == 2 ? 3 : 2;
        if (kbps_ch == 56 || kbps_ch == 64 || kbps_ch == 80) return 0;
        if (kbps_ch == 96 || kbps_ch == 112 || kbps_ch == 128 || kbps_ch == 160 || kbps_ch == 192) return 1;
        return -1;
    }
    return -1;
}

/* Free format nie niesie bitrate na kanał. Nagłówki B.2 kładą go na B.2a przy
   48 kHz i na B.2b przy 44,1 oraz 32 kHz. B.2c i B.2d go nie wymieniają
   (KR 0181488 streszcza te nagłówki IS11172-3). MPEG-2 i 2.5 zostają przy
   tablicy B.1 (indeks 4). */
static int l2_free_table(const Hdr *h) {
    if (!h || h->version != 0) return 4;
    if (h->sr_index == 1) return 0;
    if (h->sr_index == 0 || h->sr_index == 2) return 1;
    return -1;
}

/* Bity samej alokacji. scfsi dochodzi tylko przy niezerowym indeksie,
   więc krótsza ramka i tak nie niesie próbek. */
static int l2_alloc_bits(const Hdr *h, int table) {
    int sblimit = L2_SBLIMIT[table];
    int bound = sblimit;
    int sb, bits = 0;
    if (h->mode == 1) {
        bound = (h->mode_ext + 1) * 4;
        if (bound > sblimit) bound = sblimit;
    }
    for (sb = 0; sb < bound; sb++) bits += (int)L2_NBAL[L2_CLASS[table][sb]] * h->channels;
    for (sb = bound; sb < sblimit; sb++) bits += (int)L2_NBAL[L2_CLASS[table][sb]];
    return bits;
}

static int l2_free_min_bytes(const Hdr *h) {
    int table = l2_free_table(h);
    int bits;
    if (table < 0) return 0;
    bits = 32 + (h->crc ? 16 : 0) + l2_alloc_bits(h, table);
    return (bits + 7) / 8;
}

/* Najwyższy bitrate tabeli plus jeden bajt paddingu. Slot ma jeden bajt.
   MPEG-1: 384 kb/s. MPEG-2 i 2.5: 160 kb/s. 13818-3 nie wymaga free formatu
   ponad 160 kb/s przy ID=0. */
static int l2_free_max_bytes(const Hdr *h) {
    int top;
    if (h->sample_rate <= 0) return 0;
    top = h->version == 0 ? 384000 : 160000;
    return (144 * top) / h->sample_rate + 1;
}

static int parse_layer2(const uint8_t *p, size_t n, Hdr *h) {
    static const int br_m1[16] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0};
    static const int br_m2[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int srs[3][3] = {
        {44100, 48000, 32000},
        {22050, 24000, 16000},
        {11025, 12000, 8000},
    };
    uint32_t w;
    int id, ver, bri, sr, kbps, ch;
    if (n < 4) return -1;
    w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if ((w >> 21) != 0x7FFu) return -1;
    if (((w >> 17) & 3u) != 2u) return -1;
    id = (int)((w >> 19) & 3u);
    if (id == 3) ver = 0;
    else if (id == 2) ver = 1;
    else if (id == 0) ver = 2;
    else return -1;
    bri = (int)((w >> 12) & 0xFu);
    sr = (int)((w >> 10) & 3u);
    if (bri == 15 || sr > 2) return -1;
    kbps = bri == 0 ? 0 : (ver ? br_m2[bri] : br_m1[bri]);
    ch = ((w >> 6) & 3u) == 3u ? 1 : 2;
    if (bri != 0 && !ver && (kbps % ch != 0 || l2_table(sr, kbps / ch) < 0)) return -1;
    h->crc = ((w >> 16) & 1u) == 0;
    h->version = ver;
    h->lsf = ver != 0;
    h->sample_rate = srs[ver][sr];
    h->sr_index = sr;
    h->band = ver * 3 + sr;
    h->bitrate = kbps * 1000;
    h->padding = (int)((w >> 9) & 1u);
    h->mode = (int)((w >> 6) & 3u);
    h->mode_ext = (int)((w >> 4) & 3u);
    h->channels = ch;
    h->emphasis = (int)(w & 3u);
    h->spf = 1152;
    h->layer = 2;
    h->side_bytes = 0;
    if (bri == 0) {
        h->frame_bytes = 0;
        return 0;
    }
    h->frame_bytes = (144 * h->bitrate) / h->sample_rate + h->padding;
    if (h->frame_bytes < 4 + (h->crc ? 2 : 0)) return -1;
    return 0;
}

/* Free format Layer II. base to bajty bez paddingu. Kandydat jest dowolnym
   odstępem w bajtach (slot ma 1 B). Potwierdza go trzeci nagłówek, koniec
   bufora albo 128-bajtowy TAG. Sama jedna ramka wraca jako 0. */
static int discover_free_l2(const uint8_t *data, size_t n, size_t off, const Hdr *h, int *base_out) {
    int minb = l2_free_min_bytes(h);
    int maxb = l2_free_max_bytes(h);
    int d, lim;
    size_t room;
    if (minb < 8 || maxb < minb || off >= n) return 0;
    room = n - off;
    lim = maxb;
    if ((size_t)lim > room) lim = (int)room;
    for (d = minb; d <= lim; d++) {
        Hdr nxt, n3;
        int base, d2;
        size_t off2, off3;
        if (off + (size_t)d + 4 > n) break;
        if (parse_layer2(data + off + (size_t)d, n - off - (size_t)d, &nxt) != 0) continue;
        if (nxt.band != h->band || nxt.bitrate != 0) continue;
        base = d - h->padding;
        if (base < 4 || base + 1 > maxb) continue;
        d2 = base + nxt.padding;
        if (d2 < l2_free_min_bytes(&nxt) || d2 > maxb) continue;
        off2 = off + (size_t)d;
        off3 = off2 + (size_t)d2;
        if (off3 > n) continue;
        if (off3 == n || (n - off3 == 128 && memcmp(data + off3, "TAG", 3) == 0) ||
            (off3 + 4 <= n && parse_layer2(data + off3, n - off3, &n3) == 0 && n3.band == h->band && n3.bitrate == 0)) {
            *base_out = base;
            return d;
        }
    }
    return 0;
}

static int resolve_free_l2(const uint8_t *data, size_t n, size_t off, int *base, Hdr *h) {
    int fb, minb, maxb;
    if (!h || h->bitrate != 0) return h && h->bitrate != 0;
    minb = l2_free_min_bytes(h);
    maxb = l2_free_max_bytes(h);
    if (*base > 0) {
        fb = *base + h->padding;
        if (fb < minb || fb > maxb) return 0;
        h->frame_bytes = fb;
        return 1;
    }
    fb = discover_free_l2(data, n, off, h, base);
    if (fb < minb || fb > maxb) return 0;
    h->frame_bytes = fb;
    return 1;
}

static int l2_width(int need) {
    int nb = 0;
    while ((1u << nb) < (unsigned)need) {
        nb++;
        if (nb > 16) return -1;
    }
    return nb;
}

static int l2_code_bits(int nlevels, int *grouped) {
    *grouped = nlevels == 3 || nlevels == 5 || nlevels == 9;
    if (*grouped) return l2_width(nlevels * nlevels * nlevels);
    return l2_width(nlevels);
}

/* Szerokość próbki to nb z 2^nb >= nlevels, nie szerokość słowa grupowego.
   s''' = ułamek dwójkowy po odwróceniu MSB, s'' = C*(s'''+D). C i D z liczby
   poziomów: dla 3, 5 i 9 D = 1/2, w pozostałych D = 2/(n+1). */
static float l2_requant(int code, int nlevels) {
    int nb = l2_width(nlevels);
    int signbit, v, pow2;
    double C, D, s;
    signbit = 1 << (nb - 1);
    v = code ^ signbit;
    if (v & signbit) v -= 1 << nb;
    s = (double)v / (double)signbit;
    if (nlevels == 3 || nlevels == 5 || nlevels == 9) {
        pow2 = 1;
        while (pow2 < nlevels) pow2 <<= 1;
        C = (double)pow2 / (double)nlevels;
        D = 0.5;
    } else {
        C = (double)(nlevels + 1) / (double)nlevels;
        D = 2.0 / (double)(nlevels + 1);
    }
    return (float)(C * (s + D));
}

static int l2_read_samples(Br *b, int nlevels, float out[3]) {
    int grouped = 0;
    int bits = l2_code_bits(nlevels, &grouped);
    int i;
    if (bits < 1) return -1;
    if (grouped) {
        int c = br_get(b, bits);
        if (c < 0) return -1;
        for (i = 0; i < 3; i++) {
            out[i] = l2_requant(c % nlevels, nlevels);
            c /= nlevels;
        }
        return c == 0 ? 0 : -1;
    }
    for (i = 0; i < 3; i++) {
        int s = br_get(b, bits);
        if (s < 0 || s >= nlevels) return -1;
        out[i] = l2_requant(s, nlevels);
    }
    return 0;
}

static int l2_scf_at(int scfsi, int part, const int scf[3]) {
    if (scfsi == 2) return scf[0];
    if (scfsi == 1) return part == 2 ? scf[2] : scf[0];
    if (scfsi == 3) return part == 0 ? scf[0] : scf[2];
    return scf[part];
}

/* Bity [bit0, bit1) strumienia, po dwóch bajtach CRC. Kolejność jak w br_get. */
static int l2_crc_ok(const uint8_t *frame, size_t bit0, size_t bit1) {
    uint16_t c = 0xFFFFu;
    size_t pos;
    crc16_byte(&c, frame[2]);
    crc16_byte(&c, frame[3]);
    for (pos = bit0; pos < bit1; pos++) {
        unsigned bit = ((unsigned)frame[pos >> 3] >> (7 - (int)(pos & 7))) & 1u;
        crc16_bit(&c, bit);
    }
    return c == (uint16_t)((frame[4] << 8) | frame[5]);
}

/* Cisza przez ten sam filtr. Pamięć fifo zostaje: zerowe widmo ją wygasza. */
static void l2_silence(SautiMp3 *m, int channels, float *dst) {
    int gr, s, t, ch;
    for (gr = 0; gr < 12; gr++) {
        for (s = 0; s < 3; s++) {
            float pcm[2][32];
            for (ch = 0; ch < channels; ch++) {
                float sbv[32];
                memset(sbv, 0, sizeof sbv);
                synth_slot(m, m->fifo[ch], sbv, pcm[ch]);
            }
            for (t = 0; t < 32; t++) {
                for (ch = 0; ch < channels; ch++) *dst++ = pcm[ch][t];
            }
        }
    }
}

/* 0 = próbki w base, czytnik na początku ancillary. 1 = zła suma MPEG
   (base nietknięte). -1 = składnia. */
static int l2_read_base(const uint8_t *frame, const Hdr *h, const float scale[64], float base[2][32][36], Br *b) {
    int table = h->bitrate == 0 ? l2_free_table(h) : (h->lsf ? 4 : l2_table(h->sr_index, (h->bitrate / 1000) / h->channels));
    int sblimit, bound, sb, ch, gr, s;
    int nlev[2][32];
    int scfsi[2][32];
    int scf[2][32][3];
    if (table < 0) return -1;
    sblimit = L2_SBLIMIT[table];
    bound = sblimit;
    if (h->mode == 1) {
        bound = (h->mode_ext + 1) * 4;
        if (bound > sblimit) bound = sblimit;
    }
    b->p = frame;
    b->bit = (size_t)(4 + (h->crc ? 2 : 0)) * 8u;
    b->nbits = (size_t)h->frame_bytes * 8u;
    if (b->bit > b->nbits) return -1;
    memset(nlev, 0, sizeof nlev);
    memset(scfsi, 0, sizeof scfsi);
    memset(scf, 0, sizeof scf);
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < h->channels; ch++) {
            int cls = L2_CLASS[table][sb];
            int idx = br_get(b, (int)L2_NBAL[cls]);
            if (idx < 0 || (idx > 0 && idx > (int)L2_NLEV[cls])) return -1;
            if (idx > 0) nlev[ch][sb] = (int)L2_LEVELS[cls][idx - 1];
        }
    }
    for (sb = bound; sb < sblimit; sb++) {
        int cls = L2_CLASS[table][sb];
        int idx = br_get(b, (int)L2_NBAL[cls]);
        if (idx < 0 || (idx > 0 && idx > (int)L2_NLEV[cls])) return -1;
        if (idx > 0) {
            nlev[0][sb] = (int)L2_LEVELS[cls][idx - 1];
            if (h->channels == 2) nlev[1][sb] = nlev[0][sb];
        }
    }
    for (sb = 0; sb < sblimit; sb++) {
        for (ch = 0; ch < h->channels; ch++) {
            if (!nlev[ch][sb]) continue;
            scfsi[ch][sb] = br_get(b, 2);
            if (scfsi[ch][sb] < 0) return -1;
        }
    }
    /* Zła suma nie kończy pliku. Chronione: bajty 3–4 nagłówka, alokacja, scfsi. */
    if (h->crc && !l2_crc_ok(frame, (size_t)(4 + 2) * 8u, b->bit)) return 1;
    for (sb = 0; sb < sblimit; sb++) {
        for (ch = 0; ch < h->channels; ch++) {
            int si;
            if (!nlev[ch][sb]) continue;
            si = scfsi[ch][sb];
            if (si == 2) {
                scf[ch][sb][0] = br_get(b, 6);
                if (scf[ch][sb][0] < 0) return -1;
            } else if (si == 1 || si == 3) {
                scf[ch][sb][0] = br_get(b, 6);
                scf[ch][sb][2] = br_get(b, 6);
                if (scf[ch][sb][0] < 0 || scf[ch][sb][2] < 0) return -1;
            } else {
                scf[ch][sb][0] = br_get(b, 6);
                scf[ch][sb][1] = br_get(b, 6);
                scf[ch][sb][2] = br_get(b, 6);
                if (scf[ch][sb][0] < 0 || scf[ch][sb][1] < 0 || scf[ch][sb][2] < 0) return -1;
            }
        }
    }
    memset(base, 0, sizeof(float) * 2u * 32u * 36u);
    for (gr = 0; gr < 12; gr++) {
        float frac[2][32][3];
        int part = gr / 4;
        memset(frac, 0, sizeof frac);
        for (sb = 0; sb < bound; sb++) {
            for (ch = 0; ch < h->channels; ch++) {
                if (!nlev[ch][sb]) continue;
                if (l2_read_samples(b, nlev[ch][sb], frac[ch][sb]) != 0) return -1;
            }
        }
        for (sb = bound; sb < sblimit; sb++) {
            if (!nlev[0][sb]) continue;
            if (l2_read_samples(b, nlev[0][sb], frac[0][sb]) != 0) return -1;
            if (h->channels == 2) memcpy(frac[1][sb], frac[0][sb], sizeof frac[0][sb]);
        }
        for (s = 0; s < 3; s++) {
            for (ch = 0; ch < h->channels; ch++) {
                for (sb = 0; sb < 32; sb++) {
                    if (!nlev[ch][sb]) continue;
                    base[ch][sb][gr * 3 + s] = frac[ch][sb][s] * scale[l2_scf_at(scfsi[ch][sb], part, scf[ch][sb])];
                }
            }
        }
    }
    return 0;
}

static void l2_emit_base(SautiMp3 *m, const Hdr *h, const float base[2][32][36], float *dst) {
    int ti, ch, sb, t;
    for (ti = 0; ti < 36; ti++) {
        float pcm[2][32];
        for (ch = 0; ch < h->channels; ch++) {
            float sbv[32];
            for (sb = 0; sb < 32; sb++) sbv[sb] = base[ch][sb][ti];
            synth_slot(m, m->fifo[ch], sbv, pcm[ch]);
        }
        for (t = 0; t < 32; t++) {
            for (ch = 0; ch < h->channels; ch++) *dst++ = pcm[ch][t];
        }
    }
}

static int br_crc_get(Br *b, int n, uint16_t *crc) {
    int v = 0;
    int i;
    if (n < 0 || b->bit + (size_t)n > b->nbits) return -1;
    for (i = 0; i < n; i++) {
        size_t pos = b->bit++;
        unsigned bit = ((unsigned)b->p[pos >> 3] >> (7 - (int)(pos & 7))) & 1u;
        crc16_bit(crc, bit);
        v = (v << 1) | (int)bit;
    }
    return v;
}

static int l2_sbgr(int sb) {
    if (sb < 8) return sb;
    if (sb < 10) return 8;
    if (sb < 12) return 9;
    if (sb < 16) return 10;
    return 11;
}

/* Szerokość tc_allocation z zakresu wartości w 13818-3 2.5.2.10, nie z cudzego dekodera.
   3/2 ma 0..7, 3/1 ma 0..4 (3 bity). 3/0, 2/2 i 2/1 mieszczą się w 2 bitach. */
static int l2_tc_bits(int centre, int surround) {
    if (centre == 1 && (surround == 1 || surround == 2)) return 3;
    return 2;
}

static int l2_tc_max(int centre, int surround) {
    if (centre == 1 && surround == 2) return 7;
    if (centre == 1 && surround == 1) return 4;
    if (centre == 1) return 2;
    if (surround == 2) return 3;
    return 2;
}

static int l2_out_nch(int centre, int surround) {
    int n = 2;
    if (centre == 1) n++;
    if (surround == 1) n++;
    else if (surround == 2) n += 2;
    return n;
}

typedef struct {
    int centre;
    int surround;
    int proc;
    int nch;
    int tc[12];
} L2Mc;

/* Równania 2.5.3.2.1 dla procedur 0 i 1. Procedura 3 jest tożsamością
   (aneks C.2.1.5: Lo=Lw, Ro=Rw). Sygnał liczony po prawej jest już
   policzony, zanim wejdzie w następne odejmowanie. */
static void l2_dematrix(int centre, int surround, int proc, int tc, float lo, float ro, float t2, float t3, float t4, float *L, float *R, float *C, float *S, float *LS, float *RS) {
    float cw, sw;
    *L = *R = *C = *S = *LS = *RS = 0.0f;
    if (proc == 3) {
        *L = lo;
        *R = ro;
        if (centre && surround == 2) {
            *C = t2;
            *LS = t3;
            *RS = t4;
        } else if (centre && surround == 1) {
            *C = t2;
            *S = t3;
        } else if (centre) {
            *C = t2;
        } else if (surround == 2) {
            *LS = t2;
            *RS = t3;
        } else {
            *S = t2;
        }
        return;
    }
    if (centre && surround == 2) {
        switch (tc) {
        case 0:
            *L = lo - t2 - t3;
            *R = ro - t2 - t4;
            *C = t2;
            *LS = t3;
            *RS = t4;
            break;
        case 1:
            cw = lo - t2 - t3;
            *C = cw;
            *R = ro - cw - t4;
            *L = t2;
            *LS = t3;
            *RS = t4;
            break;
        case 2:
            cw = ro - t2 - t4;
            *C = cw;
            *L = lo - cw - t3;
            *R = t2;
            *LS = t3;
            *RS = t4;
            break;
        case 3:
            *LS = lo - t3 - t2;
            *R = ro - t2 - t4;
            *C = t2;
            *L = t3;
            *RS = t4;
            break;
        case 4:
            *L = lo - t2 - t3;
            *RS = ro - t4 - t2;
            *C = t2;
            *LS = t3;
            *R = t4;
            break;
        case 5:
            *LS = lo - t3 - t2;
            *RS = ro - t4 - t2;
            *C = t2;
            *L = t3;
            *R = t4;
            break;
        case 6:
            cw = ro - t2 - t4;
            *C = cw;
            *LS = lo - t3 - cw;
            *R = t2;
            *L = t3;
            *RS = t4;
            break;
        default:
            cw = lo - t2 - t3;
            *C = cw;
            *RS = ro - t4 - cw;
            *L = t2;
            *LS = t3;
            *R = t4;
            break;
        }
    } else if (centre && surround == 1) {
        switch (tc) {
        case 0:
            *L = lo - t2 - t3;
            *R = ro - t2 - t3;
            *C = t2;
            *S = t3;
            break;
        case 1:
            cw = lo - t2 - t3;
            *C = cw;
            *R = ro - cw - t3;
            *L = t2;
            *S = t3;
            break;
        case 2:
            cw = ro - t2 - t3;
            *C = cw;
            *L = lo - cw - t3;
            *R = t2;
            *S = t3;
            break;
        case 3:
            sw = lo - t2 - t3;
            *S = sw;
            *R = ro - t2 - sw;
            *C = t2;
            *L = t3;
            break;
        default:
            sw = ro - t2 - t3;
            *S = sw;
            *L = lo - t2 - sw;
            *C = t2;
            *R = t3;
            break;
        }
    } else if (centre) {
        switch (tc) {
        case 0:
            *L = lo - t2;
            *R = ro - t2;
            *C = t2;
            break;
        case 1:
            cw = lo - t2;
            *C = cw;
            *R = ro - cw;
            *L = t2;
            break;
        default:
            cw = ro - t2;
            *C = cw;
            *L = lo - cw;
            *R = t2;
            break;
        }
    } else if (surround == 2) {
        switch (tc) {
        case 0:
            *L = lo - t2;
            *R = ro - t3;
            *LS = t2;
            *RS = t3;
            break;
        case 1:
            *R = ro - t3;
            *LS = lo - t2;
            *L = t2;
            *RS = t3;
            break;
        case 2:
            *L = lo - t2;
            *RS = ro - t3;
            *LS = t2;
            *R = t3;
            break;
        default:
            *LS = lo - t2;
            *RS = ro - t3;
            *L = t2;
            *R = t3;
            break;
        }
    } else {
        switch (tc) {
        case 0:
            *L = lo - t2;
            *R = ro - t2;
            *S = t2;
            break;
        case 1:
            sw = lo - t2;
            *S = sw;
            *R = ro - sw;
            *L = t2;
            break;
        default:
            sw = ro - t2;
            *S = sw;
            *L = lo - sw;
            *R = t2;
            break;
        }
    }
}

static void l2_gains(int proc, float *gf, float *gc, float *gs) {
    double r2 = sqrt(2.0);
    if (proc == 0) {
        double d = 1.0 + r2;
        *gf = (float)d;
        *gc = (float)(r2 * d);
        *gs = *gc;
    } else if (proc == 1) {
        double d = 1.5 + 0.5 * r2;
        *gf = (float)d;
        *gc = (float)(r2 * d);
        *gs = (float)(2.0 * d);
    } else {
        *gf = *gc = *gs = 1.0f;
    }
}

/* Przeplot: L, R, potem C, potem S albo LS, RS. To układ tego dekodera.
   ITU-R BS.775 nie jest tu stosowane. */
static void l2_emit_mc(SautiMp3 *m, const float base[2][32][36], const float ext[3][32][36], const L2Mc *mc, float *dst) {
    float gf, gc, gs;
    int ti, sb, t, ch, w;
    l2_gains(mc->proc, &gf, &gc, &gs);
    for (ti = 0; ti < 36; ti++) {
        float sbv[L2_OUT_MAX][32];
        float pcm[L2_OUT_MAX][32];
        memset(sbv, 0, sizeof sbv);
        for (sb = 0; sb < 32; sb++) {
            float L, R, C, S, LS, RS;
            float oL, oR, oC, oS, oLS, oRS;
            l2_dematrix(mc->centre, mc->surround, mc->proc, mc->tc[l2_sbgr(sb)], base[0][sb][ti], base[1][sb][ti], ext[0][sb][ti], ext[1][sb][ti], ext[2][sb][ti], &L, &R, &C, &S, &LS, &RS);
            if (mc->proc == 3) {
                oL = L;
                oR = R;
                oC = C;
                oS = S;
                oLS = LS;
                oRS = RS;
            } else {
                oL = L * gf;
                oR = R * gf;
                oC = C * gc;
                oS = S * gs;
                oLS = LS * gs;
                oRS = RS * gs;
            }
            sbv[0][sb] = oL;
            sbv[1][sb] = oR;
            w = 2;
            if (mc->centre) sbv[w++][sb] = oC;
            if (mc->surround == 1) sbv[w++][sb] = oS;
            else if (mc->surround == 2) {
                sbv[w++][sb] = oLS;
                sbv[w++][sb] = oRS;
            }
        }
        for (ch = 0; ch < mc->nch; ch++) synth_slot(m, m->fifo[ch], sbv[ch], pcm[ch]);
        for (t = 0; t < 32; t++) {
            for (ch = 0; ch < mc->nch; ch++) *dst++ = pcm[ch][t];
        }
    }
}

/* Rozszerzenie w ancillary. 0 = przyjęte. -1 = nie ten wycinek; bit wraca
   na początek ancillary. Suma CRC-16 (0x8005, 0xFFFF) idzie od pierwszego
   bitu mc_header do ostatniego bitu scfsi i omija samo słowo CRC.
   Alokacja rozszerzenia: B.2a przy 48 kHz, B.2b przy 44,1 i 32 kHz. */
static int l2_mc_read(Br *b, const Hdr *h, const float scale[64], float ext[3][32][36], L2Mc *mc) {
    size_t start = b->bit;
    uint16_t crc = 0xFFFFu;
    int extb, centre, surround, lfe, proc, nml, stored;
    int select, dyn, pred, sbgr, sb, ch, gr, s;
    int table, msblimit, tbits, tmax;
    int nlev[3][32];
    int scfsi[3][32];
    int scf[3][32][3];
    if (h->lsf || h->channels != 2) return -1;
    table = h->sr_index == 1 ? 0 : ((h->sr_index == 0 || h->sr_index == 2) ? 1 : -1);
    if (table < 0) return -1;
    extb = br_crc_get(b, 1, &crc);
    if (extb != 0) goto fail;
    centre = br_crc_get(b, 2, &crc);
    surround = br_crc_get(b, 2, &crc);
    lfe = br_crc_get(b, 1, &crc);
    if (br_crc_get(b, 1, &crc) < 0) goto fail;
    proc = br_crc_get(b, 2, &crc);
    nml = br_crc_get(b, 3, &crc);
    if (br_crc_get(b, 1, &crc) < 0 || br_crc_get(b, 1, &crc) < 0 || br_crc_get(b, 1, &crc) < 0 || br_crc_get(b, 1, &crc) < 0) goto fail;
    if (centre < 0 || surround < 0 || lfe < 0 || proc < 0 || nml < 0) goto fail;
    if (centre == 0 && surround == 0) goto fail;
    if (centre > 1 || surround > 2 || lfe != 0 || nml != 0 || proc == 2 || proc > 3) goto fail;
    stored = br_get(b, 16);
    if (stored < 0) goto fail;
    select = br_crc_get(b, 1, &crc);
    dyn = br_crc_get(b, 1, &crc);
    pred = br_crc_get(b, 1, &crc);
    if (select < 0 || dyn != 0 || pred != 0) goto fail;
    tbits = l2_tc_bits(centre, surround);
    tmax = l2_tc_max(centre, surround);
    if (select == 1) {
        int tc = br_crc_get(b, tbits, &crc);
        if (tc < 0 || tc > tmax) goto fail;
        for (sbgr = 0; sbgr < 12; sbgr++) mc->tc[sbgr] = tc;
    } else {
        for (sbgr = 0; sbgr < 12; sbgr++) {
            int tc = br_crc_get(b, tbits, &crc);
            if (tc < 0 || tc > tmax) goto fail;
            mc->tc[sbgr] = tc;
        }
    }
    if (proc == 3) {
        for (sbgr = 0; sbgr < 12; sbgr++)
            if (mc->tc[sbgr] != 0) goto fail;
    }
    msblimit = L2_SBLIMIT[table];
    memset(nlev, 0, sizeof nlev);
    memset(scfsi, 0, sizeof scfsi);
    memset(scf, 0, sizeof scf);
    memset(ext, 0, sizeof(float) * 3u * 32u * 36u);
    for (sb = 0; sb < msblimit; sb++) {
        for (ch = 0; ch < l2_out_nch(centre, surround) - 2; ch++) {
            int cls = L2_CLASS[table][sb];
            int idx = br_crc_get(b, (int)L2_NBAL[cls], &crc);
            if (idx < 0 || (idx > 0 && idx > (int)L2_NLEV[cls])) goto fail;
            if (idx > 0) nlev[ch][sb] = (int)L2_LEVELS[cls][idx - 1];
        }
    }
    for (sb = 0; sb < msblimit; sb++) {
        for (ch = 0; ch < l2_out_nch(centre, surround) - 2; ch++) {
            if (!nlev[ch][sb]) continue;
            scfsi[ch][sb] = br_crc_get(b, 2, &crc);
            if (scfsi[ch][sb] < 0) goto fail;
        }
    }
    if ((uint16_t)stored != crc) goto fail;
    for (sb = 0; sb < msblimit; sb++) {
        for (ch = 0; ch < l2_out_nch(centre, surround) - 2; ch++) {
            int si;
            if (!nlev[ch][sb]) continue;
            si = scfsi[ch][sb];
            if (si == 2) {
                scf[ch][sb][0] = br_get(b, 6);
                if (scf[ch][sb][0] < 0) goto fail;
            } else if (si == 1 || si == 3) {
                scf[ch][sb][0] = br_get(b, 6);
                scf[ch][sb][2] = br_get(b, 6);
                if (scf[ch][sb][0] < 0 || scf[ch][sb][2] < 0) goto fail;
            } else {
                scf[ch][sb][0] = br_get(b, 6);
                scf[ch][sb][1] = br_get(b, 6);
                scf[ch][sb][2] = br_get(b, 6);
                if (scf[ch][sb][0] < 0 || scf[ch][sb][1] < 0 || scf[ch][sb][2] < 0) goto fail;
            }
        }
    }
    for (gr = 0; gr < 12; gr++) {
        int part = gr / 4;
        for (sb = 0; sb < msblimit; sb++) {
            for (ch = 0; ch < l2_out_nch(centre, surround) - 2; ch++) {
                float samp[3];
                if (!nlev[ch][sb]) continue;
                if (l2_read_samples(b, nlev[ch][sb], samp) != 0) goto fail;
                for (s = 0; s < 3; s++) ext[ch][sb][gr * 3 + s] = samp[s] * scale[l2_scf_at(scfsi[ch][sb], part, scf[ch][sb])];
            }
        }
    }
    mc->centre = centre;
    mc->surround = surround;
    mc->proc = proc;
    mc->nch = l2_out_nch(centre, surround);
    return 0;
fail:
    b->bit = start;
    return -1;
}

static int l2_present_channels(const uint8_t *frame, const Hdr *h, const float scale[64]) {
    float base[2][32][36];
    float ext[3][32][36];
    L2Mc mc;
    Br b;
    int st;
    if (!frame || !h || !scale) return -1;
    st = l2_read_base(frame, h, scale, base, &b);
    if (st < 0) return -1;
    if (st > 0) return h->channels;
    if (l2_mc_read(&b, h, scale, ext, &mc) == 0) return mc.nch;
    return h->channels;
}

static int decode_layer2_frame(SautiMp3 *m, const uint8_t *frame, const Hdr *h, const float scale[64], float *dst, int *out_ch) {
    float base[2][32][36];
    float ext[3][32][36];
    L2Mc mc;
    Br b;
    int st;
    if (!m || !frame || !h || !scale || !dst || !out_ch) return -1;
    *out_ch = h->channels;
    st = l2_read_base(frame, h, scale, base, &b);
    if (st < 0) return -1;
    if (st > 0) {
        l2_silence(m, h->channels, dst);
        return 0;
    }
    if (l2_mc_read(&b, h, scale, ext, &mc) == 0) {
        l2_emit_mc(m, base, ext, &mc, dst);
        *out_ch = mc.nch;
        return 0;
    }
    l2_emit_base(m, h, base, dst);
    return 0;
}

int sauti_mp3_decode_layer2(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels) {
    SautiMp3 *m;
    float *out = NULL;
    float scale[64];
    float scratch[1152 * L2_OUT_MAX];
    size_t cap = 0, got = 0, off;
    int sr = 0, ch = 0, base_ch = 0, any = 0, i, free_base = 0;
    if (!pcm || !frames || !sample_rate || !channels) return -1;
    *pcm = NULL;
    *frames = 0;
    *sample_rate = 0;
    *channels = 0;
    if (!data || n < 4 || !l2_tables_ok()) return -1;
    n = audio_limit(data, n);
    m = sauti_mp3_new();
    if (!m) return -1;
    for (i = 0; i < 64; i++) scale[i] = (float)exp2((3.0 - (double)i) / 3.0);
    off = skip_id3v2(data, n);
    while (off + 4 <= n) {
        Hdr h, nxt;
        size_t need;
        float *frame;
        int learned;
        if (parse_layer2(data + off, n - off, &h) != 0) {
            if (any) break;
            off++;
            continue;
        }
        learned = free_base;
        if (h.bitrate == 0 && !resolve_free_l2(data, n, off, &learned, &h)) {
            if (any) break;
            off++;
            continue;
        }
        if (h.frame_bytes < 4 || off + (size_t)h.frame_bytes > n) {
            if (any) break;
            off++;
            continue;
        }
        if (off + (size_t)h.frame_bytes + 4 <= n &&
            (parse_layer2(data + off + (size_t)h.frame_bytes, n - off - (size_t)h.frame_bytes, &nxt) != 0 ||
             nxt.sample_rate != h.sample_rate) &&
            !any) {
            off++;
            continue;
        }
        if (any && (h.sample_rate != sr || h.channels != base_ch)) break;
        free_base = learned;
        {
            int och = 0;
            if (decode_layer2_frame(m, data + off, &h, scale, scratch, &och) != 0 || och < 1 || och > L2_OUT_MAX) {
                free(out);
                sauti_mp3_free(m);
                return -1;
            }
            if (!any) {
                sr = h.sample_rate;
                base_ch = h.channels;
                ch = och;
            } else if (och != ch) {
                break;
            }
        }
        need = (got + (size_t)h.spf) * (size_t)ch;
        if (need > cap) {
            size_t ncap = cap ? cap * 2u : (size_t)h.spf * (size_t)ch * 8u;
            float *p;
            while (ncap < need) ncap *= 2u;
            p = (float *)realloc(out, ncap * sizeof(float));
            if (!p) {
                free(out);
                sauti_mp3_free(m);
                return -1;
            }
            out = p;
            cap = ncap;
        }
        frame = out + got * (size_t)ch;
        memcpy(frame, scratch, (size_t)h.spf * (size_t)ch * sizeof(float));
        apply_emphasis(m, frame, h.spf, ch, h.sample_rate, h.emphasis);
        got += (size_t)h.spf;
        any = 1;
        off += (size_t)h.frame_bytes;
    }
    sauti_mp3_free(m);
    if (!any) {
        free(out);
        return -1;
    }
    *pcm = out;
    *frames = got;
    *sample_rate = sr;
    *channels = ch;
    return 0;
}

/* Indeks 0: brak próbek. 1..14: 2..15 bitów. 15 zabronione (11172-3). */
static int l1_nb(int idx) {
    if (idx < 0 || idx > 14) return -1;
    return idx == 0 ? 0 : idx + 1;
}

/* Bity, które muszą się zmieścić: nagłówek, ewentualne CRC i alokacja.
   Przy CRC chroniony przedrostek bywa dłuższy niż sama alokacja. */
static int l1_need_bits(const Hdr *h) {
    int bound = 32;
    int alloc_bits, need;
    if (h->mode == 1) bound = (h->mode_ext + 1) * 4;
    if (bound > 32) bound = 32;
    if (h->channels == 1) alloc_bits = 128;
    else if (h->mode == 1) alloc_bits = 4 * bound + 128;
    else alloc_bits = 256;
    need = alloc_bits;
    if (h->crc) {
        int prot = h->channels == 1 ? 128 : 256;
        if (prot > need) need = prot;
    }
    return 32 + (h->crc ? 16 : 0) + need;
}

/* Slot warstwy I ma 4 bajty. Ramka jest całkowitą liczbą slotów. */
static int l1_min_frame_bytes(const Hdr *h) {
    int bits = l1_need_bits(h);
    return (bits + 31) / 32 * 4;
}

/* Najwyższy bitrate tabeli, plus jeden slot na bit paddingu.
   MPEG-1: 448 kb/s. MPEG-2 i 2.5: 256 kb/s (13818-3 nie wymaga więcej przy ID=0;
   2.5 bierze ten sam sufit). Free format to bitrate poniżej tego maksimum. */
static int l1_free_max_bytes(const Hdr *h) {
    unsigned kbps = h->version == 0 ? 448u : 256u;
    if (h->sample_rate <= 0) return 0;
    return (int)(((12u * kbps * 1000u) / (unsigned)h->sample_rate + 1u) * 4u);
}

static int parse_layer1(const uint8_t *p, size_t n, Hdr *h) {
    static const int br_m1[16] = {0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0};
    static const int br_m2[16] = {0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0};
    static const int srs[3][3] = {
        {44100, 48000, 32000},
        {22050, 24000, 16000},
        {11025, 12000, 8000},
    };
    uint32_t w;
    int id, ver, bri, sr, kbps, ch;
    if (n < 4) return -1;
    w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if ((w >> 21) != 0x7FFu) return -1;
    if (((w >> 17) & 3u) != 3u) return -1;
    id = (int)((w >> 19) & 3u);
    if (id == 3) ver = 0;
    else if (id == 2) ver = 1;
    else if (id == 0) ver = 2;
    else return -1;
    bri = (int)((w >> 12) & 0xFu);
    sr = (int)((w >> 10) & 3u);
    if (bri == 15 || sr > 2) return -1;
    kbps = bri == 0 ? 0 : (ver ? br_m2[bri] : br_m1[bri]);
    ch = ((w >> 6) & 3u) == 3u ? 1 : 2;
    h->crc = ((w >> 16) & 1u) == 0;
    h->version = ver;
    h->lsf = ver != 0;
    h->sample_rate = srs[ver][sr];
    h->sr_index = sr;
    h->band = ver * 3 + sr;
    h->bitrate = kbps * 1000;
    h->padding = (int)((w >> 9) & 1u);
    h->mode = (int)((w >> 6) & 3u);
    h->mode_ext = (int)((w >> 4) & 3u);
    h->channels = ch;
    h->emphasis = (int)(w & 3u);
    h->spf = 384;
    h->layer = 1;
    h->side_bytes = 0;
    if (bri == 0) {
        h->frame_bytes = 0;
        return 0;
    }
    h->frame_bytes = (int)(((12u * (unsigned)h->bitrate) / (unsigned)h->sample_rate + (unsigned)h->padding) * 4u);
    if (h->frame_bytes < l1_min_frame_bytes(h)) return -1;
    return 0;
}

/* Free format warstwy I: długości nie ma w nagłówku. base to bajty bez paddingu.
   Kandydat jest wielokrotnością slotu (4 B). Potwierdza go trzeci nagłówek,
   koniec bufora albo 128-bajtowy TAG. Sama jedna ramka wraca jako 0. */
static int discover_free_l1(const uint8_t *data, size_t n, size_t off, const Hdr *h, int *base_out) {
    int minb = l1_min_frame_bytes(h);
    int maxb = l1_free_max_bytes(h);
    int d, lim;
    size_t room;
    if (minb < 8 || maxb < minb || off >= n) return 0;
    room = n - off;
    lim = maxb;
    if ((size_t)lim > room) lim = (int)room;
    for (d = minb; d <= lim; d += 4) {
        Hdr nxt, n3;
        int base, d2;
        size_t off2, off3;
        if (off + (size_t)d + 4 > n) break;
        if (parse_layer1(data + off + (size_t)d, n - off - (size_t)d, &nxt) != 0) continue;
        if (nxt.band != h->band || nxt.bitrate != 0) continue;
        base = d - h->padding * 4;
        if (base < 4 || (base & 3) || base + 4 > maxb) continue;
        d2 = base + nxt.padding * 4;
        if (d2 < l1_min_frame_bytes(&nxt) || d2 > maxb) continue;
        off2 = off + (size_t)d;
        off3 = off2 + (size_t)d2;
        if (off3 > n) continue;
        if (off3 == n || (n - off3 == 128 && memcmp(data + off3, "TAG", 3) == 0) ||
            (off3 + 4 <= n && parse_layer1(data + off3, n - off3, &n3) == 0 && n3.band == h->band && n3.bitrate == 0)) {
            *base_out = base;
            return d;
        }
    }
    return 0;
}

static int resolve_free_l1(const uint8_t *data, size_t n, size_t off, int *base, Hdr *h) {
    int fb, minb, maxb;
    if (!h || h->bitrate != 0) return h && h->bitrate != 0;
    minb = l1_min_frame_bytes(h);
    maxb = l1_free_max_bytes(h);
    if (*base > 0) {
        fb = *base + h->padding * 4;
        if (fb < minb || (fb & 3) || fb > maxb) return 0;
        h->frame_bytes = fb;
        return 1;
    }
    fb = discover_free_l1(data, n, off, h, base);
    if (fb < minb || fb > maxb) return 0;
    h->frame_bytes = fb;
    return 1;
}

/* Dwanaście slotów, nie trzydzieści sześć. Pamięć fifo zostaje. */
static void l1_silence(SautiMp3 *m, int channels, float *dst) {
    int s, t, ch;
    for (s = 0; s < 12; s++) {
        float pcm[2][32];
        for (ch = 0; ch < channels; ch++) {
            float sbv[32];
            memset(sbv, 0, sizeof sbv);
            synth_slot(m, m->fifo[ch], sbv, pcm[ch]);
        }
        for (t = 0; t < 32; t++) {
            for (ch = 0; ch < channels; ch++) *dst++ = pcm[ch][t];
        }
    }
}

static int l1_sample(Br *b, int nb, float *out) {
    int code;
    if (nb == 0) {
        *out = 0.0f;
        return 0;
    }
    code = br_get(b, nb);
    if (code < 0) return -1;
    *out = l2_requant(code, (1 << nb) - 1);
    return 0;
}

static int decode_layer1_frame(SautiMp3 *m, const uint8_t *frame, const Hdr *h, const float scale[64], float *dst) {
    int bound, sb, ch, s, t, nb;
    int nbit[2][32];
    int scf[2][32];
    Br b;
    bound = 32;
    if (h->mode == 1) {
        bound = (h->mode_ext + 1) * 4;
        if (bound > 32) bound = 32;
    }
    b.p = frame;
    b.bit = (size_t)(4 + (h->crc ? 2 : 0)) * 8u;
    b.nbits = (size_t)h->frame_bytes * 8u;
    if (b.bit > b.nbits) return -1;
    /* Stały przedrostek audio_data: 128 bitów przy mono, 256 przy pozostałych. */
    if (h->crc) {
        int prot = h->channels == 1 ? 128 : 256;
        if (b.bit + (size_t)prot > b.nbits) return -1;
        if (!l2_crc_ok(frame, b.bit, b.bit + (size_t)prot)) {
            l1_silence(m, h->channels, dst);
            return 0;
        }
    }
    memset(nbit, 0, sizeof nbit);
    memset(scf, 0, sizeof scf);
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < h->channels; ch++) {
            int idx = br_get(&b, 4);
            if (idx < 0) return -1;
            nb = l1_nb(idx);
            if (nb < 0) return -1;
            nbit[ch][sb] = nb;
        }
    }
    for (sb = bound; sb < 32; sb++) {
        int idx = br_get(&b, 4);
        if (idx < 0) return -1;
        nb = l1_nb(idx);
        if (nb < 0) return -1;
        nbit[0][sb] = nb;
        if (h->channels == 2) nbit[1][sb] = nb;
    }
    for (sb = 0; sb < bound; sb++) {
        for (ch = 0; ch < h->channels; ch++) {
            if (!nbit[ch][sb]) continue;
            scf[ch][sb] = br_get(&b, 6);
            if (scf[ch][sb] < 0) return -1;
        }
    }
    for (sb = bound; sb < 32; sb++) {
        if (!nbit[0][sb]) continue;
        for (ch = 0; ch < h->channels; ch++) {
            scf[ch][sb] = br_get(&b, 6);
            if (scf[ch][sb] < 0) return -1;
        }
    }
    for (s = 0; s < 12; s++) {
        float frac[2][32];
        float pcm[2][32];
        memset(frac, 0, sizeof frac);
        for (sb = 0; sb < bound; sb++) {
            for (ch = 0; ch < h->channels; ch++) {
                if (l1_sample(&b, nbit[ch][sb], &frac[ch][sb]) != 0) return -1;
            }
        }
        for (sb = bound; sb < 32; sb++) {
            if (l1_sample(&b, nbit[0][sb], &frac[0][sb]) != 0) return -1;
            if (h->channels == 2) frac[1][sb] = frac[0][sb];
        }
        for (ch = 0; ch < h->channels; ch++) {
            float sbv[32];
            for (sb = 0; sb < 32; sb++) {
                sbv[sb] = 0.0f;
                if (!nbit[ch][sb]) continue;
                sbv[sb] = frac[ch][sb] * scale[scf[ch][sb]];
            }
            synth_slot(m, m->fifo[ch], sbv, pcm[ch]);
        }
        for (t = 0; t < 32; t++) {
            for (ch = 0; ch < h->channels; ch++) *dst++ = pcm[ch][t];
        }
    }
    return 0;
}

int sauti_mp3_decode_layer1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels) {
    SautiMp3 *m;
    float *out = NULL;
    float scale[64];
    size_t cap = 0, got = 0, off;
    int sr = 0, ch = 0, any = 0, i, free_base = 0;
    if (!pcm || !frames || !sample_rate || !channels) return -1;
    *pcm = NULL;
    *frames = 0;
    *sample_rate = 0;
    *channels = 0;
    if (!data || n < 4) return -1;
    n = audio_limit(data, n);
    m = sauti_mp3_new();
    if (!m) return -1;
    for (i = 0; i < 64; i++) scale[i] = (float)exp2((3.0 - (double)i) / 3.0);
    off = skip_id3v2(data, n);
    while (off + 4 <= n) {
        Hdr h, nxt;
        size_t need;
        float *frame;
        int learned;
        if (parse_layer1(data + off, n - off, &h) != 0) {
            if (any) break;
            off++;
            continue;
        }
        learned = free_base;
        if (h.bitrate == 0 && !resolve_free_l1(data, n, off, &learned, &h)) {
            if (any) break;
            off++;
            continue;
        }
        if (h.frame_bytes < 4 || off + (size_t)h.frame_bytes > n) {
            if (any) break;
            off++;
            continue;
        }
        if (off + (size_t)h.frame_bytes + 4 <= n &&
            (parse_layer1(data + off + (size_t)h.frame_bytes, n - off - (size_t)h.frame_bytes, &nxt) != 0 ||
             nxt.sample_rate != h.sample_rate) &&
            !any) {
            off++;
            continue;
        }
        if (any && (h.sample_rate != sr || h.channels != ch)) break;
        free_base = learned;
        need = (got + (size_t)h.spf) * (size_t)h.channels;
        if (need > cap) {
            size_t ncap = cap ? cap * 2u : (size_t)h.spf * (size_t)h.channels * 8u;
            float *p;
            while (ncap < need) ncap *= 2u;
            p = (float *)realloc(out, ncap * sizeof(float));
            if (!p) {
                free(out);
                sauti_mp3_free(m);
                return -1;
            }
            out = p;
            cap = ncap;
        }
        frame = out + got * (size_t)h.channels;
        if (decode_layer1_frame(m, data + off, &h, scale, frame) != 0) {
            free(out);
            sauti_mp3_free(m);
            return -1;
        }
        apply_emphasis(m, frame, h.spf, h.channels, h.sample_rate, h.emphasis);
        sr = h.sample_rate;
        ch = h.channels;
        got += (size_t)h.spf;
        any = 1;
        off += (size_t)h.frame_bytes;
    }
    sauti_mp3_free(m);
    if (!any) {
        free(out);
        return -1;
    }
    *pcm = out;
    *frames = got;
    *sample_rate = sr;
    *channels = ch;
    return 0;
}
