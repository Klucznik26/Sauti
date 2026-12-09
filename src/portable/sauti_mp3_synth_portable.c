/* Odpowiednik sauti_mp3_synth.asm. Kolejność float bez FMA, jak addss/mulss. */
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
