/* Odpowiednik sauti_mp3_synth.asm. Kolejność bez FMA: float jak addss/mulss,
   wiersz IMDCT jak cvtss2sd + mulsd + addsd, potem rzut na float.
   Nakładanie okna długiego: z0 i z1 to mulss, t[i] to addss, ov[i] dostaje z1.
   Okno krótkie: t[i] = ov[i], t[6+i] = ov[6+i] + y0[i], t[12+i] = y0[6+i] + y1[i],
   ov[i] = y1[6+i] + y2[i], ov[6+i] = y2[6+i], ov[12+i] = 0.
   Nieparzyste podpasmo: znak próbek 1, 3, …, 17 (xor bitu znaku). Parzyste zostaje.
   Iloczyn okna: dst[i] = a[i] * b[i] (mulss). Najpierw a, potem b.
   Antyaliasing: hi = bu*cs - bd*ca, lo = bd*cs + bu*ca, zapis hi potem lo.
   Huffman: najpierw bit (albo -1 bez ruchu wskaźnika), potem dziecko.
   Wielkość: najpierw bity liniowe (albo -1 bez ruchu), potem zakres, potem znak. */
#include "sauti_portable.h"
#include "sauti_mp3.h"
float sauti_mp3_dot_asm(const float *a, const float *b, size_t n) {
    float acc = 0.0f;
    size_t i;
    if (!a || !b) return 0.0f;
    for (i = 0; i < n; i++) acc += a[i] * b[i];
    return acc;
}
float sauti_mp3_stride_sum_asm(const float *p, size_t stride, size_t n) {
    float acc = 0.0f;
    size_t i;
    if (!p) return 0.0f;
    for (i = 0; i < n; i++) acc += p[i * stride];
    return acc;
}
float sauti_mp3_imdct_row_asm(const float *x, const float *coef, size_t n) {
    double acc = 0.0;
    size_t i;
    if (!x || !coef) return 0.0f;
    for (i = 0; i < n; i++) acc += (double)x[i] * (double)coef[i];
    return (float)acc;
}
void sauti_mp3_overlap18_asm(float *ov, const float *y, const float *win, float *t) {
    int i;
    if (!ov || !y || !win || !t) return;
    for (i = 0; i < 18; i++) {
        float z0 = y[i] * win[i];
        float z1 = y[18 + i] * win[18 + i];
        t[i] = ov[i] + z0;
        ov[i] = z1;
    }
}
void sauti_mp3_overlap_short_asm(float *ov, const float *y0, const float *y1,
                                 const float *y2, float *t) {
    int i;
    if (!ov || !y0 || !y1 || !y2 || !t) return;
    for (i = 0; i < 6; i++) {
        t[i] = ov[i];
        t[6 + i] = ov[6 + i] + y0[i];
        t[12 + i] = y0[6 + i] + y1[i];
        ov[i] = y1[6 + i] + y2[i];
        ov[6 + i] = y2[6 + i];
        ov[12 + i] = 0.0f;
    }
}
void sauti_mp3_freq_invert_asm(float *t, int sb) {
    int i;
    if (!t || (sb & 1) == 0) return;
    for (i = 1; i < 18; i += 2) t[i] = -t[i];
}
void sauti_mp3_scale_asm(float *dst, const float *a, const float *b, size_t n) {
    size_t i;
    if (!dst || !a || !b) return;
    for (i = 0; i < n; i++) dst[i] = a[i] * b[i];
}
void sauti_mp3_antialias_asm(float *xr, const float *cs, const float *ca, int nsb) {
    int sb, i;
    if (!xr || !cs || !ca) return;
    for (sb = 0; sb < nsb; sb++) {
        for (i = 0; i < 8; i++) {
            float bu = xr[sb * 18 + 17 - i];
            float bd = xr[sb * 18 + 18 + i];
            float hi = bu * cs[i] - bd * ca[i];
            float lo = bd * cs[i] + bu * ca[i];
            xr[sb * 18 + 17 - i] = hi;
            xr[sb * 18 + 18 + i] = lo;
        }
    }
}
int sauti_mp3_huff_walk_asm(const uint8_t *p, size_t *bit, size_t nbits, size_t end,
                            const uint16_t *base, unsigned nn, int *sym) {
    unsigned node = 0;
    int step;
    if (!p || !bit || !base || !sym) return -1;
    for (step = 0; step < 19; step++) {
        size_t pos;
        unsigned b;
        uint16_t c;
        if (*bit + 1 > end || *bit + 1 > nbits) return -1;
        pos = (*bit)++;
        b = (p[pos >> 3] >> (7 - (int)(pos & 7))) & 1;
        if (node >= nn) return -1;
        c = base[node * 2u + b];
        if (c == 0) return -1;
        if (c & 0x8000u) {
            *sym = (int)(c & 0x7fffu);
            return 0;
        }
        node = c;
    }
    return -1;
}
int sauti_mp3_huff_magnitude_asm(const uint8_t *p, size_t *bit, size_t nbits, size_t end,
                                 int v, int linbits, int *out) {
    if (!p || !bit || !out) return -1;
    if (v == 15 && linbits > 0) {
        int extra = 0;
        int i;
        if (*bit + (size_t)linbits > end || *bit + (size_t)linbits > nbits) return -1;
        for (i = 0; i < linbits; i++) {
            size_t pos = (*bit)++;
            int b = (p[pos >> 3] >> (7 - (int)(pos & 7))) & 1;
            extra = (extra << 1) | b;
        }
        v += extra;
    }
    if (v < 0 || v > 8206) return -1;
    if (v != 0) {
        size_t pos;
        int sign;
        if (*bit + 1 > end || *bit + 1 > nbits) return -1;
        pos = (*bit)++;
        sign = (p[pos >> 3] >> (7 - (int)(pos & 7))) & 1;
        if (sign) v = -v;
    }
    *out = v;
    return 0;
}
