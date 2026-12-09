/* Własny dekoder MPEG-1 Layer III (ISO/IEC 11172-3).
   minimp3 nie jest źródłem i nie jest linkowany. Nie podpina sauti_decoder_mp3_ops.
   Gorące sumy syntezy: sauti_mp3_dot_asm i sauti_mp3_stride_sum_asm. */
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

enum { POW43_N = 8207, RES_MAX = 2048, RES_KEEP = 511 };

static const int16_t SFB_LONG[3][23] = {
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 52, 62, 74, 90, 110, 134, 162, 196, 238, 288, 342, 418, 576},
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 42, 50, 60, 72, 88, 106, 128, 156, 190, 230, 276, 330, 384, 576},
    {0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 54, 66, 82, 102, 126, 156, 194, 240, 296, 364, 448, 550, 576},
};
static const int16_t SFB_SHORT[3][14] = {
    {0, 4, 8, 12, 16, 22, 30, 40, 52, 66, 84, 106, 136, 192},
    {0, 4, 8, 12, 16, 22, 28, 38, 50, 64, 80, 100, 126, 192},
    {0, 4, 8, 12, 16, 22, 30, 42, 58, 78, 104, 138, 180, 192},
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
} Gr;

typedef struct {
    int crc;
    int sample_rate;
    int sr_index;
    int bitrate;
    int padding;
    int mode;
    int mode_ext;
    int channels;
    int frame_bytes;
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
    float fifo[2][1024];
    uint8_t res[RES_MAX];
    int res_len;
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
    for (sr = 0; sr < 3; sr++) {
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
    static const int brs[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const int srs[3] = {44100, 48000, 32000};
    uint32_t w;
    int br, sr;
    if (n < 4) return -1;
    w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    if ((w >> 20) != 0xFFFu) return -1;
    if (((w >> 17) & 3u) != 1u) return -1;
    br = (int)((w >> 12) & 0xFu);
    sr = (int)((w >> 10) & 3u);
    if (br == 0 || br == 15 || sr > 2) return -1;
    h->crc = ((w >> 16) & 1u) == 0;
    h->bitrate = brs[br] * 1000;
    h->sample_rate = srs[sr];
    h->sr_index = sr;
    h->padding = (int)((w >> 9) & 1u);
    h->mode = (int)((w >> 6) & 3u);
    h->mode_ext = (int)((w >> 4) & 3u);
    h->channels = h->mode == 3 ? 1 : 2;
    h->frame_bytes = (144 * h->bitrate) / h->sample_rate + h->padding;
    if (h->frame_bytes < 4) return -1;
    return 0;
}

static int region_sizes(Gr *g, int sr) {
    int cum0, cum1, prev, i;
    int cum[3];
    if (g->window_switch) {
        cum0 = 18;
        cum1 = 288;
    } else {
        int a = g->region0 + 1;
        int b = g->region0 + g->region1 + 2;
        if (a > 22) a = 22;
        if (b > 22) b = 22;
        cum0 = SFB_LONG[sr][a] / 2;
        cum1 = SFB_LONG[sr][b] / 2;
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
            g->long_end = 8;
            g->short_start = 3;
        } else {
            g->long_end = 0;
            g->short_start = 0;
        }
    } else {
        g->long_end = 22;
        g->short_start = 13;
    }
    return 0;
}

static int read_side(Br *b, Gr g[2][2], int *scfsi1, int channels, int joint_ms_only, int sr) {
    int main_begin, ch, gr, i;
    main_begin = br_get(b, 9);
    if (main_begin < 0) return -1;
    if (br_get(b, channels == 1 ? 5 : 3) < 0) return -1;
    for (ch = 0; ch < channels; ch++) {
        scfsi1[ch] = br_get(b, 4);
        if (scfsi1[ch] < 0) return -1;
    }
    for (gr = 0; gr < 2; gr++) {
        for (ch = 0; ch < channels; ch++) {
            Gr *s = &g[gr][ch];
            memset(s, 0, sizeof *s);
            s->part2_3 = br_get(b, 12);
            s->big_values = br_get(b, 9);
            s->global_gain = br_get(b, 8);
            s->scalefac_compress = br_get(b, 4);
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
            s->preflag = br_get(b, 1);
            s->scalefac_scale = br_get(b, 1);
            s->count1table = br_get(b, 1);
            if (s->preflag < 0 || s->scalefac_scale < 0 || s->count1table < 0) return -1;
            if (region_sizes(s, sr) != 0) return -1;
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
        for (sfb = 0; sfb < 8; sfb++) {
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
                    sfi = sfb < 12 ? 8 + (sfb - 3) * 3 + w : 35 + w;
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
    if (g->mixed) return 8 + (sfb - 3) * 3 + w;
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

static void ms_or_is(const SautiMp3 *m, float *L, float *R, int n, int sf, int ms, int *nz) {
    int j;
    if (!*nz) {
        for (j = 0; j < n; j++) {
            if (R[j] != 0.0f) {
                *nz = 1;
                break;
            }
        }
        if (!*nz && sf >= 0 && sf < 7) {
            float a = m->is_kl[sf], b = m->is_kr[sf];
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

static void stereo(const SautiMp3 *m, float *L, float *R, const Gr *g1, int sr, int ms, int is) {
    if (is) {
        int nz_s[3] = {0, 0, 0};
        int sfb, w;
        if (g1->short_start < 13) {
            for (sfb = 12; sfb >= g1->short_start; sfb--) {
                for (w = 0; w < 3; w++) {
                    int width, pos = short_origin(g1, sr, sfb, w, &width);
                    int sf = g1->scalefac[is_sf(g1, sfb, w)];
                    ms_or_is(m, L + pos, R + pos, width, sf, ms, &nz_s[w]);
                }
            }
        }
        {
            int nz = nz_s[0] | nz_s[1] | nz_s[2];
            const int16_t *Lb = SFB_LONG[sr];
            for (sfb = g1->long_end - 1; sfb >= 0; sfb--) {
                int width = Lb[sfb + 1] - Lb[sfb];
                int sf = g1->scalefac[is_sf(g1, sfb, 0)];
                ms_or_is(m, L + Lb[sfb], R + Lb[sfb], width, sf, ms, &nz);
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

static int reorder_short(float *xr, int sr, int mixed) {
    const int16_t *S = SFB_SHORT[sr];
    float tmp[576];
    int sfb, w, k, pos = mixed ? 36 : 0;
    int short_start = mixed ? 3 : 0;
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
    int sb, i;
    for (sb = 0; sb < nsb; sb++) {
        for (i = 0; i < 8; i++) {
            float bu = xr[sb * 18 + 17 - i];
            float bd = xr[sb * 18 + 18 + i];
            xr[sb * 18 + 17 - i] = bu * m->cs[i] - bd * m->ca[i];
            xr[sb * 18 + 18 + i] = bd * m->cs[i] + bu * m->ca[i];
        }
    }
}

static void imdct36(const SautiMp3 *m, const float *X, float *y) {
    int i, k;
    for (i = 0; i < 36; i++) {
        double a = 0.0;
        for (k = 0; k < 18; k++) a += (double)X[k] * (double)m->c36[i][k];
        y[i] = (float)a;
    }
}

static void overlap18(float *ov, const float *y, const float *win, float *t) {
    int i;
    for (i = 0; i < 18; i++) {
        float z0 = y[i] * win[i];
        float z1 = y[18 + i] * win[18 + i];
        t[i] = ov[i] + z0;
        ov[i] = z1;
    }
}

static void imdct_short_sb(const SautiMp3 *m, const float *X, float *ov, float *t) {
    float y[3][12];
    int w, i, k;
    /* Trzy okna co 6 próbek. Pierwsze 6 wyjść to sam poprzedni ogon (okno start
       ma tam zera). Górne 6 poprzedniego ogona zastępuje ten blok, nie dodaje się. */
    for (w = 0; w < 3; w++) {
        for (i = 0; i < 12; i++) {
            double a = 0.0;
            for (k = 0; k < 6; k++) a += (double)X[w * 6 + k] * (double)m->c12[i][k];
            y[w][i] = (float)a * m->win12[i];
        }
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

static int decode_body(SautiMp3 *m, Br *b, Gr g[2][2], const int *scfsi1, int channels, int sr, int ms, int is, float *dst) {
    float xr[2][576];
    int gr, ch;
    for (gr = 0; gr < 2; gr++) {
        float slots[2][18][32];
        for (ch = 0; ch < channels; ch++) {
            Gr *s = &g[gr][ch];
            size_t start = b->bit;
            size_t end = start + (size_t)s->part2_3;
            int scfsi = gr == 0 ? 0 : scfsi1[ch];
            if (end > b->nbits) return -1;
            if (read_scalefacs(b, s, &g[0][ch], scfsi, end) != 0) return -1;
            if (huffman_channel(m, b, s, sr, xr[ch], end) != 0) return -1;
        }
        if (channels == 2 && (ms || is)) stereo(m, xr[0], xr[1], &g[gr][1], sr, ms, is);
        for (ch = 0; ch < channels; ch++) {
            Gr *s = &g[gr][ch];
            if (s->block_type == 2 && reorder_short(xr[ch], sr, s->mixed) != 0) return -1;
            imdct_channel(m, s, xr[ch], m->overlap[ch], slots[ch]);
        }
        synth_granule(m, slots, channels, dst + (size_t)gr * 576u * (size_t)channels);
    }
    return 0;
}

static void silence_frame(SautiMp3 *m, Gr g[2][2], int channels, float *dst) {
    int gr, ch;
    for (gr = 0; gr < 2; gr++) {
        float slots[2][18][32];
        float xr[576];
        memset(xr, 0, sizeof xr);
        for (ch = 0; ch < channels; ch++) imdct_channel(m, &g[gr][ch], xr, m->overlap[ch], slots[ch]);
        synth_granule(m, slots, channels, dst + (size_t)gr * 576u * (size_t)channels);
    }
}

static int take_frame(SautiMp3 *m, const uint8_t *frame, const Hdr *h, float *dst) {
    int side_bytes = h->channels == 1 ? 17 : 32;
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
    side.p = frame + hdr_bytes;
    side.nbits = (size_t)side_bytes * 8u;
    side.bit = 0;
    main_begin = read_side(&side, g, scfsi1, h->channels, ms && !is, h->sr_index);
    if (main_begin < 0) return -1;
    main_len = h->frame_bytes - hdr_bytes - side_bytes;
    if (main_len < 0) return -1;
    main_ptr = frame + hdr_bytes + side_bytes;
    if (m->res_len > RES_KEEP) {
        memmove(m->res, m->res + m->res_len - RES_KEEP, (size_t)RES_KEEP);
        m->res_len = RES_KEEP;
    }
    if (m->res_len + main_len > RES_MAX) return -1;
    if (main_len) memcpy(m->res + m->res_len, main_ptr, (size_t)main_len);
    m->res_len += main_len;
    pos = m->res_len - main_len - main_begin;
    if (pos < 0) {
        silence_frame(m, g, h->channels, dst);
        return 0;
    }
    body.p = m->res;
    body.nbits = (size_t)m->res_len * 8u;
    body.bit = (size_t)pos * 8u;
    return decode_body(m, &body, g, scfsi1, h->channels, h->sr_index, ms, is, dst);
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

int sauti_mp3_decode_mpeg1(const uint8_t *data, size_t n, float **pcm, size_t *frames, int *sample_rate, int *channels) {
    SautiMp3 *m;
    float *out = NULL;
    size_t cap = 0, got = 0, off;
    int sr = 0, ch = 0, any = 0;
    if (!pcm || !frames || !sample_rate || !channels) return -1;
    *pcm = NULL;
    *frames = 0;
    *sample_rate = 0;
    *channels = 0;
    if (!data || n == 0) return -1;
    m = sauti_mp3_new();
    if (!m) return -1;
    off = skip_id3v2(data, n);
    while (off + 4 <= n) {
        Hdr h;
        float *frame;
        size_t need;
        if (parse_header(data + off, n - off, &h) != 0) {
            if (any) break;
            off += 1;
            continue;
        }
        if (off + (size_t)h.frame_bytes > n) {
            if (any) break;
            off += 1;
            continue;
        }
        if (off + (size_t)h.frame_bytes + 4 <= n) {
            Hdr nxt;
            if (parse_header(data + off + (size_t)h.frame_bytes, n - off - (size_t)h.frame_bytes, &nxt) != 0 || nxt.sr_index != h.sr_index) {
                if (!any) {
                    off += 1;
                    continue;
                }
            }
        }
        if (any && (h.sample_rate != sr || h.channels != ch)) break;
        need = (got + 1152u) * (size_t)h.channels;
        if (need > cap) {
            size_t ncap = cap ? cap * 2u : 1152u * (size_t)h.channels * 8u;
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
        sr = h.sample_rate;
        ch = h.channels;
        got += 1152u;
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
