/* Odpowiednik sauti_mp3_synth.asm. Kolejność bez FMA: float jak addss/mulss,
   wiersz IMDCT jak cvtss2sd + mulsd + addsd, potem rzut na float.
   Nakładanie okna długiego: z0 i z1 to mulss, t[i] to addss, ov[i] dostaje z1.
   Antyaliasing: hi = bu*cs - bd*ca, lo = bd*cs + bu*ca, zapis hi potem lo. */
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
