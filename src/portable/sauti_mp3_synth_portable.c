/* Odpowiednik sauti_mp3_synth.asm. Kolejność bez FMA: float jak addss/mulss,
   wiersz IMDCT jak cvtss2sd + mulsd + addsd, potem rzut na float.
   Nakładanie okna długiego: z0 i z1 to mulss, t[i] to addss, ov[i] dostaje z1.
   Okno krótkie: t[i] = ov[i], t[6+i] = ov[6+i] + y0[i], t[12+i] = y0[6+i] + y1[i],
   ov[i] = y1[6+i] + y2[i], ov[6+i] = y2[6+i], ov[12+i] = 0.
   Nieparzyste podpasmo: znak próbek 1, 3, …, 17 (xor bitu znaku). Parzyste zostaje.
   Iloczyn okna: dst[i] = a[i] * b[i] (mulss). Najpierw a, potem b.
   Antyaliasing: hi = bu*cs - bd*ca, lo = bd*cs + bu*ca, zapis hi potem lo.
   Huffman: najpierw bit (albo -1 bez ruchu wskaźnika), potem dziecko.
   Wielkość: najpierw bity liniowe (albo -1 bez ruchu), potem zakres, potem znak.
   2^(q/4): dzielenie ku zeru, reszta 0..3, potem ldexp z zaokrągleniem do parzystej.
   Okno polifazowe: z każdego bloku 128 linii bierze próbki 0..31 i 96..127.
   MS: L = M+S, R = M-S. Wskaźnik skali mnoży oba wyniki.
   Intensity: L = M*a, R = M*b. Stare R nie wchodzi do iloczynu.
   Przeplot krótkich: kopia 576, potem xr[(f/6)*18 + w*6 + f%6] = kopia[pos++]. */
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
float sauti_mp3_qexp_asm(const float *qtab, int q) {
    int e, r, exp;
    int64_t ne, shift;
    uint32_t u, sign, frac, odd, roundbit, sticky;
    float x;
    if (!qtab) return 0.0f;
    e = q / 4;
    r = q - e * 4;
    if (r < 0) {
        r += 4;
        e -= 1;
    }
    x = qtab[r];
    memcpy(&u, &x, 4);
    sign = u & 0x80000000u;
    exp = (int)((u >> 23) & 0xffu);
    frac = u & 0x7fffffu;
    if (exp == 0 || exp == 255) return x;
    ne = (int64_t)exp + (int64_t)e;
    if (ne >= 255) {
        u = sign | 0x7f800000u;
        memcpy(&x, &u, 4);
        return x;
    }
    if (ne > 0) {
        u = sign | ((uint32_t)ne << 23) | frac;
        memcpy(&x, &u, 4);
        return x;
    }
    frac |= 0x800000u;
    shift = 1 - ne;
    if (shift > 24) {
        u = sign;
        memcpy(&x, &u, 4);
        return x;
    }
    odd = (frac >> shift) & 1u;
    roundbit = (frac >> (shift - 1)) & 1u;
    sticky = shift >= 2 ? (frac & ((1u << (shift - 1)) - 1u)) : 0u;
    frac >>= shift;
    if (roundbit && (sticky || odd)) frac += 1u;
    if (frac >= 0x800000u) u = sign | (1u << 23);
    else u = sign | frac;
    memcpy(&x, &u, 4);
    return x;
}
void sauti_mp3_gather_asm(float *u, const float *fifo) {
    int i, j;
    if (!u || !fifo) return;
    for (i = 0; i < 8; i++) {
        for (j = 0; j < 32; j++) {
            u[i * 64 + j] = fifo[i * 128 + j];
            u[i * 64 + 32 + j] = fifo[i * 128 + 96 + j];
        }
    }
}
void sauti_mp3_ms_asm(float *L, float *R, size_t n, const float *scale) {
    size_t i;
    if (!L || !R) return;
    for (i = 0; i < n; i++) {
        float mid = L[i], side = R[i];
        float a = mid + side;
        float b = mid - side;
        if (scale) {
            a *= *scale;
            b *= *scale;
        }
        L[i] = a;
        R[i] = b;
    }
}
void sauti_mp3_is_asm(float *L, float *R, size_t n, float a, float b) {
    size_t i;
    if (!L || !R) return;
    for (i = 0; i < n; i++) {
        float mid = L[i];
        L[i] = mid * a;
        R[i] = mid * b;
    }
}
int sauti_mp3_reorder_asm(float *xr, const int16_t *bands, int switch_samples, int short_start) {
    float tmp[576];
    int sfb, w, k, pos;
    if (!xr || !bands) return -1;
    memcpy(tmp, xr, sizeof tmp);
    pos = switch_samples;
    for (sfb = short_start; sfb < 13; sfb++) {
        int width = (int)bands[sfb + 1] - (int)bands[sfb];
        for (w = 0; w < 3; w++) {
            for (k = 0; k < width; k++) {
                int freq = (int)bands[sfb] + k;
                xr[(freq / 6) * 18 + w * 6 + (freq % 6)] = tmp[pos++];
            }
        }
    }
    return pos == 576 ? 0 : -1;
}
