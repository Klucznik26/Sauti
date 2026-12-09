/* Rownowaznosc przenosnych jader w C (src/portable) z jadrami NASM: te same losowe i brzegowe wejscia, wyniki IDENTYCZNE bit w bit (kod zwrotu, bufory wyjsciowe, parametry wskaznikowe).
 * Wejscia sa deterministyczne (xorshift); kazdy przypadek wykonuje obie wersje na kopiach tych samych danych. */
#include "sauti_mp3.h"
#include "sauti_aac_dequant.h"
#include "sauti_aac_headers.h"
#include "sauti_aac_huffman.h"
#include "sauti_aac_imdct.h"
#include "sauti_aac_spectral.h"
#include "sauti_aac_syntax.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAIR(ret, name, args) ret name args; ret name##_c args;
#define CONLY(ret, name, args) ret name##_c args;                    /* wersja asemblerowa jest zadeklarowana w naglowku projektu */
CONLY(int, sauti_aac_huffman_decode_asm, (const uint8_t *, size_t, size_t *, const SautiAacHuffNode *, size_t, int32_t *))
CONLY(int, sauti_aac_dequant_scale_asm, (const int32_t *, const float *, const float *, float *, size_t))
CONLY(int, sauti_aac_adts_parse_asm, (const uint8_t *, size_t, SautiAacAdts *))
CONLY(int, sauti_aac_bits_read_asm, (const uint8_t *, size_t, size_t *, unsigned, uint32_t *))
CONLY(double, sauti_aac_imdct_dot_asm, (const float *, const float *, size_t))
CONLY(int, sauti_aac_spectral_index_asm, (uint32_t, uint32_t, int16_t[4]))
CONLY(int, sauti_aac_window_overlap_asm, (const float *, const float *, float *, float *, size_t))
PAIR(void, sauti_aac_ps_mix_strided_asm, (const void *, const void *, void *, void *, const void *, size_t, size_t))
PAIR(void, sauti_aac_ps_mix_complex_strided_asm, (const void *, const void *, void *, void *, const void *, size_t, size_t))
PAIR(int, sauti_avr_parse_asm, (const uint8_t *, size_t, void *))
PAIR(void, sauti_avr_pcm_to_f32_asm, (const uint8_t *, float *, size_t, uint32_t, uint32_t))
PAIR(void, sauti_dvsm_pcm_f32_asm, (const uint8_t *, float *, size_t, uint32_t))
PAIR(void, sauti_dvsm_delta_mono_asm, (const uint8_t *, float *, size_t, const int16_t *))
PAIR(void, sauti_dvsm_delta_stereo_block_asm, (const uint8_t *, float *, size_t, const int16_t *))
PAIR(void, sauti_dvsm_voice_mono_asm, (const uint8_t *, float *, size_t, const int16_t *))
PAIR(void, sauti_dvsm_voice_stereo_block_asm, (const uint8_t *, float *, size_t, const int16_t *))
PAIR(void, sauti_ym_tone_step_asm, (const uint8_t *, uint32_t *, uint32_t, float *, uint32_t, uint32_t))
PAIR(void, sauti_ym_tone_counter_asm, (const uint8_t *, uint32_t *, uint32_t))
PAIR(uint32_t, sauti_ym_mix_levels_asm, (uint32_t, uint32_t, uint32_t))
PAIR(uint32_t, sauti_ym_mix_node_asm, (const uint8_t *, const uint32_t *, uint32_t, uint32_t))
PAIR(float, sauti_ym_dc_block_asm, (double *, uint32_t))
PAIR(double, sauti_ym_fir_dot_asm, (const double *, const float *, size_t))
PAIR(uint32_t, sauti_ym_noise_step_asm, (uint32_t *, uint32_t *, uint32_t, uint32_t))
PAIR(void, sauti_ym_env_init_asm, (void *, uint32_t))
PAIR(uint32_t, sauti_ym_env_step_asm, (void *, uint32_t, uint32_t))
PAIR(uint32_t, sauti_ym_env_counter_asm, (void *, uint32_t, uint32_t))
PAIR(float, sauti_ym_drum_sample_asm, (const uint8_t *, uint32_t))
CONLY(float, sauti_mp3_dot_asm, (const float *, const float *, size_t))
CONLY(float, sauti_mp3_stride_sum_asm, (const float *, size_t, size_t))
CONLY(float, sauti_mp3_imdct_row_asm, (const float *, const float *, size_t))
CONLY(void, sauti_mp3_overlap18_asm, (float *, const float *, const float *, float *))
CONLY(void, sauti_mp3_overlap_short_asm, (float *, const float *, const float *, const float *, float *))
CONLY(void, sauti_mp3_freq_invert_asm, (float *, int))
CONLY(void, sauti_mp3_scale_asm, (float *, const float *, const float *, size_t))
CONLY(void, sauti_mp3_antialias_asm, (float *, const float *, const float *, int))
CONLY(int, sauti_mp3_huff_walk_asm, (const uint8_t *, size_t *, size_t, size_t, const uint16_t *, unsigned, int *))
CONLY(int, sauti_mp3_huff_magnitude_asm, (const uint8_t *, size_t *, size_t, size_t, int, int, int *))
CONLY(float, sauti_mp3_qexp_asm, (const float *, int))
CONLY(void, sauti_mp3_gather_asm, (float *, const float *))
CONLY(void, sauti_mp3_ms_asm, (float *, float *, size_t, const float *))
CONLY(void, sauti_mp3_is_asm, (float *, float *, size_t, float, float))
CONLY(int, sauti_mp3_reorder_asm, (float *, const int16_t *, int, int))

static int g_fail;
static long g_cases;
#define CHECK(c, ...) do { g_cases++; if (!(c)) { if (g_fail < 40) { fprintf(stderr, "FAIL %s:%d: %s -- ", __FILE__, __LINE__, #c); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } g_fail++; } } while (0)

static uint64_t rs = 0x9e3779b97f4a7c15ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static uint32_t rn(uint32_t n) { return n ? rnd() % n : 0; }
/* losowa liczba zmiennoprzecinkowa: skonczona, z rzadkimi zerami, denormalami i duzymi wartosciami (bez NaN: kolejnosc operandow nie jest okreslona dla dwoch NaN) */
static float rf(void) {
    const uint32_t k = rn(16); uint32_t u = rnd();
    if (k == 0) return 0.0f;
    if (k == 1) return -0.0f;
    if (k == 2) u &= 0x807fffffu;                                                    /* denormal */
    else if (k == 3) u = (u & 0x80000000u) | 0x7f000000u | (u & 0x7fffffu);       /* bardzo duza */
    else u = (u & 0x80000000u) | (0x30000000u + (u & 0x0fffffffu));               /* typowy zakres */
    { float f; memcpy(&f, &u, 4); return f; }
}
static int feq(float a, float b) { return memcmp(&a, &b, 4) == 0; }
static void fill(float *p, size_t n) { size_t i; for (i = 0; i < n; i++) p[i] = rf(); }
static void fillb(uint8_t *p, size_t n) { size_t i; for (i = 0; i < n; i++) p[i] = (uint8_t)rnd(); }

static void t_huffman(void) {
    int it;
    for (it = 0; it < 20000; it++) {
        SautiAacHuffNode nodes[48]; uint8_t data[12]; size_t cnt = rn(10) == 0 ? (rn(2) ? 4097u + rn(10) : rn(2)) : 2u + rn(40), len = rn(10), o1, o2; size_t i; int32_t s1 = 0x55555, s2 = 0x55555; int r1, r2;
        for (i = 0; i < 48; i++) { nodes[i].child_zero = rn(8) == 0 ? 0xffffu : (uint16_t)rn((uint32_t)cnt + 3u); nodes[i].child_one = rn(8) == 0 ? 0xffffu : (uint16_t)rn((uint32_t)cnt + 3u); nodes[i].symbol = (int16_t)rnd(); nodes[i].is_terminal = rn(4) == 0 ? (uint16_t)rn(4) : 0; }
        fillb(data, sizeof data);
        o1 = o2 = rn(10) == 0 ? (len * 8u + rn(3)) : rn((uint32_t)len * 8u + 1u);
        r1 = sauti_aac_huffman_decode_asm(data, len, &o1, nodes, cnt > 48 ? cnt : cnt, &s1);
        r2 = sauti_aac_huffman_decode_asm_c(data, len, &o2, nodes, cnt, &s2);
        CHECK(r1 == r2 && o1 == o2 && s1 == s2, "huffman cnt=%zu len=%zu: asm %d/%zu/%d c %d/%zu/%d", cnt, len, r1, o1, s1, r2, o2, s2);
    }
    {   size_t o = 0; int32_t s = 0; uint8_t d[1] = { 0 };
        CHECK(sauti_aac_huffman_decode_asm(NULL, 1, &o, NULL, 2, &s) == sauti_aac_huffman_decode_asm_c(NULL, 1, &o, NULL, 2, &s), "huffman null");
        CHECK(sauti_aac_huffman_decode_asm(d, ~(size_t)0 / 8u, &o, (const SautiAacHuffNode *)d, 0, &s) == sauti_aac_huffman_decode_asm_c(d, ~(size_t)0 / 8u, &o, (const SautiAacHuffNode *)d, 0, &s), "huffman huge length"); }
}
static void t_dequant(void) {
    int it;
    for (it = 0; it < 3000; it++) {
        static int32_t q[1100]; static float p[1100], d1[1100], d2[1100]; float sc; size_t n = rn(8) == 0 ? rn(1090) : 1u + rn(1024), i; int r1, r2;
        for (i = 0; i < n + 4; i++) { q[i] = rn(3) == 0 ? (int32_t)rn(5) - 2 : (int32_t)rnd(); p[i] = rf(); if (p[i] < 0) p[i] = -p[i]; d1[i] = d2[i] = -1.0f; }
        sc = rf();
        r1 = sauti_aac_dequant_scale_asm(q, p, &sc, d1, n); r2 = sauti_aac_dequant_scale_asm_c(q, p, &sc, d2, n);
        CHECK(r1 == r2 && memcmp(d1, d2, (n + 4) * 4) == 0, "dequant n=%zu ret %d/%d", n, r1, r2);
    }
    {   float a[4] = { 1, 2, 3, 4 }, b[4] = { 0 }; int32_t q[4] = { 1, -1, 2, -2 }; float sc = 2.0f;
        CHECK(sauti_aac_dequant_scale_asm(NULL, a, &sc, b, 4) == sauti_aac_dequant_scale_asm_c(NULL, a, &sc, b, 4), "dequant null q");
        CHECK(sauti_aac_dequant_scale_asm(q, a, &sc, b, 0) == sauti_aac_dequant_scale_asm_c(q, a, &sc, b, 0), "dequant n=0");
        CHECK(sauti_aac_dequant_scale_asm(q, a, &sc, b, 1025) == sauti_aac_dequant_scale_asm_c(q, a, &sc, b, 1025), "dequant n=1025"); }
}
static void t_window(void) {
    static const size_t ns[] = { 128, 1024, 120, 960, 0, 1, 127, 129, 119, 121, 959, 961, 256, 2048 }; int it;     /* 120 / 960: AAC-LC with 960-sample frames */
    for (it = 0; it < 400; it++) {
        static float im[2048], w[2048], h1[1024], h2[1024], o1[1024], o2[1024]; size_t n = ns[rn(14)], i; int r1, r2;
        fill(im, 2048); fill(w, 2048); fill(h1, 1024); memcpy(h2, h1, sizeof h1); for (i = 0; i < 1024; i++) o1[i] = o2[i] = 7.0f;
        r1 = sauti_aac_window_overlap_asm(im, w, h1, o1, n); r2 = sauti_aac_window_overlap_asm_c(im, w, h2, o2, n);
        CHECK(r1 == r2 && memcmp(h1, h2, sizeof h1) == 0 && memcmp(o1, o2, sizeof o1) == 0, "window n=%zu ret %d/%d", n, r1, r2);
    }
}
static void t_imdct(void) {
    int it;
    for (it = 0; it < 3000; it++) {
        static float a[2100], b[2100]; size_t n = rn(10) == 0 ? rn(3) : 1u + rn(2048); double r1, r2;
        fill(a, n); fill(b, n);
        r1 = sauti_aac_imdct_dot_asm(a, b, n); r2 = sauti_aac_imdct_dot_asm_c(a, b, n);
        CHECK(memcmp(&r1, &r2, 8) == 0, "imdct dot n=%zu %.17g vs %.17g", n, r1, r2);
    }
    CHECK(sauti_aac_imdct_dot_asm(NULL, NULL, 5) == sauti_aac_imdct_dot_asm_c(NULL, NULL, 5), "imdct null");
}
static void t_spectral(void) {
    uint32_t cb, idx;
    for (cb = 0; cb < 15; cb++) for (idx = 0; idx < 400; idx++) {
        int16_t a[4] = { 111, 222, 333, 444 }, b[4] = { 111, 222, 333, 444 }; int r1 = sauti_aac_spectral_index_asm(cb, idx, a), r2 = sauti_aac_spectral_index_asm_c(cb, idx, b);
        CHECK(r1 == r2 && memcmp(a, b, sizeof a) == 0, "spectral cb=%u idx=%u: %d/%d", cb, idx, r1, r2);
    }
    CHECK(sauti_aac_spectral_index_asm(1, 0, NULL) == sauti_aac_spectral_index_asm_c(1, 0, NULL), "spectral null");
    CHECK(sauti_aac_spectral_index_asm(11, 0xffffffffu, (int16_t[4]){ 0 }) == sauti_aac_spectral_index_asm_c(11, 0xffffffffu, (int16_t[4]){ 0 }), "spectral huge index");
}
static void t_headers(void) {
    int it;
    for (it = 0; it < 40000; it++) {
        uint8_t d[16]; size_t n = rn(14); SautiAacAdts a, b; int r1, r2;
        fillb(d, sizeof d);
        if (rn(3)) { d[0] = 0xff; d[1] = (uint8_t)(0xf0u | (rnd() & 9u)); }
        if (rn(3)) d[2] = (uint8_t)((1u << 6) | ((rnd() % 13u) << 2) | (rnd() & 1u));
        if (rn(3)) { const unsigned len = 7u + rn(12); d[3] = (uint8_t)((d[3] & 0xfcu) | ((len >> 11) & 3u)); d[4] = (uint8_t)(len >> 3); d[5] = (uint8_t)((len & 7u) << 5 | (d[5] & 0x1fu)); }
        memset(&a, 0xaa, sizeof a); memset(&b, 0xaa, sizeof b);
        r1 = sauti_aac_adts_parse_asm(d, n, &a); r2 = sauti_aac_adts_parse_asm_c(d, n, &b);
        CHECK(r1 == r2 && memcmp(&a, &b, sizeof a) == 0, "adts n=%zu: %d/%d", n, r1, r2);
    }
    for (it = 0; it < 40000; it++) {
        uint8_t d[10]; size_t bytes = rn(11), o1, o2; unsigned cnt = rn(10) == 0 ? rn(40) : 1u + rn(32); uint32_t v1 = 0x1234, v2 = 0x1234; int r1, r2;
        fillb(d, sizeof d); o1 = o2 = rn(bytes * 8u + 3u);
        r1 = sauti_aac_bits_read_asm(d, bytes, &o1, cnt, &v1); r2 = sauti_aac_bits_read_asm_c(d, bytes, &o2, cnt, &v2);
        CHECK(r1 == r2 && o1 == o2 && v1 == v2, "bits n=%zu cnt=%u: %d/%d", bytes, cnt, r1, r2);
    }
}
static void t_psmix(void) {
    int it;
    for (it = 0; it < 4000; it++) {
        static uint8_t d[4096], e[4096], l1[4096], r1[4096], l2[4096], r2[4096]; float h[8]; size_t samples = rn(24), stride = 8u * (1u + rn(4)), i; const int cplx = (int)rn(2);
        fillb(d, sizeof d); fillb(e, sizeof e);
        for (i = 0; i < 4096; i += 4) { const float f = rf(); memcpy(d + i, &f, 4); const float g = rf(); memcpy(e + i, &g, 4); }
        fill(h, 8); memset(l1, 0x5a, sizeof l1); memcpy(l2, l1, sizeof l1); memcpy(r1, l1, sizeof l1); memcpy(r2, l1, sizeof l1);
        if (cplx) { sauti_aac_ps_mix_complex_strided_asm(d, e, l1, r1, h, samples, stride); sauti_aac_ps_mix_complex_strided_asm_c(d, e, l2, r2, h, samples, stride); }
        else { sauti_aac_ps_mix_strided_asm(d, e, l1, r1, h, samples, stride); sauti_aac_ps_mix_strided_asm_c(d, e, l2, r2, h, samples, stride); }
        CHECK(memcmp(l1, l2, sizeof l1) == 0 && memcmp(r1, r2, sizeof r1) == 0, "ps_mix %s samples=%zu stride=%zu", cplx ? "complex" : "real", samples, stride);
    }
}
static void t_avr(void) {
    int it;
    for (it = 0; it < 40000; it++) {
        uint8_t buf[200]; size_t len = rn(10) == 0 ? rn(200) : 128u + rn(72); struct { uint32_t a, b, c, d; uint64_t f; const uint8_t *p; } m1, m2; int r1, r2; uint32_t units;
        fillb(buf, sizeof buf); memcpy(buf, "2BIT", 4);
        if (rn(8)) { buf[12] = rn(2) ? 0xff : 0; buf[13] = buf[12]; if (rn(10) == 0) buf[13] = 1; }
        if (rn(8)) { buf[14] = 0; buf[15] = rn(2) ? 8 : 16; if (rn(12) == 0) buf[15] = 12; }
        if (rn(8)) { buf[16] = rn(2) ? 0xff : 0; buf[17] = buf[16]; }
        if (rn(8)) buf[40] = buf[41] = 0;
        units = rn(4) == 0 ? rnd() : (rn(6) * 2u);
        buf[26] = (uint8_t)(units >> 24); buf[27] = (uint8_t)(units >> 16); buf[28] = (uint8_t)(units >> 8); buf[29] = (uint8_t)units;
        if (rn(10) == 0) buf[0] = 'X';
        memset(&m1, 0, sizeof m1); memset(&m2, 0, sizeof m2);
        r1 = sauti_avr_parse_asm(buf, len, &m1); r2 = sauti_avr_parse_asm_c(buf, len, &m2);
        CHECK(r1 == r2 && (!r1 || (m1.a == m2.a && m1.b == m2.b && m1.c == m2.c && m1.d == m2.d && m1.f == m2.f && m1.p == m2.p)), "avr parse len=%zu: %d/%d", len, r1, r2);
    }
    for (it = 0; it < 2000; it++) {
        uint8_t src[600]; float d1[300], d2[300]; size_t n = rn(300); const uint32_t bits = rn(4) == 0 ? rnd() % 33u : (rn(2) ? 8u : 16u), sg = rn(3) ? rn(2) : rnd();
        fillb(src, sizeof src); memset(d1, 0x33, sizeof d1); memset(d2, 0x33, sizeof d2);
        sauti_avr_pcm_to_f32_asm(src, d1, n, bits, sg); sauti_avr_pcm_to_f32_asm_c(src, d2, n, bits, sg);
        CHECK(memcmp(d1, d2, sizeof d1) == 0, "avr convert n=%zu bits=%u sg=%u", n, bits, sg);
    }
}
static void t_dvsm(void) {
    int it;
    for (it = 0; it < 6000; it++) {
        uint8_t in[2200]; int16_t steps[256]; float o1[1100], o2[1100]; size_t i, frames = rn(8) == 0 ? rn(2) : 1u + rn(500); const unsigned kind = rn(6);
        fillb(in, sizeof in); for (i = 0; i < 256; i++) steps[i] = (int16_t)(rn(3) ? (int)rn(2000) - 1000 : (int)rnd());
        memset(o1, 0x44, sizeof o1); memset(o2, 0x44, sizeof o2);
        switch (kind) {
        case 0: { const uint32_t depth = rn(4) == 0 ? rnd() % 33u : (rn(2) ? 8u : 16u); sauti_dvsm_pcm_f32_asm(in, o1, frames, depth); sauti_dvsm_pcm_f32_asm_c(in, o2, frames, depth); break; }
        case 1: sauti_dvsm_delta_mono_asm(in, o1, frames, steps); sauti_dvsm_delta_mono_asm_c(in, o2, frames, steps); break;
        case 2: sauti_dvsm_delta_stereo_block_asm(in, o1, frames, steps); sauti_dvsm_delta_stereo_block_asm_c(in, o2, frames, steps); break;
        case 3: sauti_dvsm_voice_mono_asm(in, o1, frames, steps); sauti_dvsm_voice_mono_asm_c(in, o2, frames, steps); break;
        default: sauti_dvsm_voice_stereo_block_asm(in, o1, frames, steps); sauti_dvsm_voice_stereo_block_asm_c(in, o2, frames, steps); break;
        }
        CHECK(memcmp(o1, o2, sizeof o1) == 0, "dvsm kind=%u frames=%zu", kind, frames);
    }
}
typedef struct { uint32_t phase, index, attack, alternate, hold, holding; } Env;
static void t_ym(void) {
    int it; uint32_t shape, attr, b;
    for (it = 0; it < 40000; it++) {
        uint32_t p1 = rnd(), p2, l1 = rn(4) == 0 ? rnd() : (rnd() & 0x3ffffu), l2, step = rn(4) == 0 ? rnd() : rn(1u << 22), period = rn(40), r1, r2;
        p2 = p1; l2 = l1;
        r1 = sauti_ym_noise_step_asm(&p1, &l1, step, period); r2 = sauti_ym_noise_step_asm_c(&p2, &l2, step, period);
        CHECK(r1 == r2 && p1 == p2 && l1 == l2, "noise step=%u period=%u: %u/%u %u/%u %u/%u", step, period, r1, r2, p1, p2, l1, l2);
    }
    for (it = 0; it < 60000; it++) {
        uint8_t regs[16]; uint32_t ph1[3], ph2[3], step = rn(4) == 0 ? rnd() : rn(1u << 24), nb = rn(3) == 0 ? rnd() : rn(2), lv = rnd() & 63u; float o1 = 9.0f, o2 = 9.0f; size_t i;
        fillb(regs, sizeof regs); if (rn(4) == 0) regs[0] = regs[1] = 0; if (rn(3)) { regs[8] &= 31; regs[9] &= 31; regs[10] &= 31; }
        for (i = 0; i < 3; i++) ph1[i] = ph2[i] = rnd();
        sauti_ym_tone_step_asm(regs, ph1, step, &o1, nb, lv); sauti_ym_tone_step_asm_c(regs, ph2, step, &o2, nb, lv);
        CHECK(feq(o1, o2) && memcmp(ph1, ph2, sizeof ph1) == 0, "tone step=%u: %.9g/%.9g", step, (double)o1, (double)o2);
    }
    for (it = 0; it < 60000; it++) {
        uint8_t regs[16]; uint32_t a[3], b[3], ticks=rn(5)==0?rnd():rn(65);
        fillb(regs,sizeof regs);
        if(rn(4)==0)regs[0]=regs[1]=0;
        for(unsigned i=0;i<3;i++)a[i]=b[i]=rnd()&0x80000fffu;
        sauti_ym_tone_counter_asm(regs,a,ticks);
        sauti_ym_tone_counter_asm_c(regs,b,ticks);
        CHECK(memcmp(a,b,sizeof a)==0,"tone counter ticks=%u",ticks);
    }
    for(uint32_t a=0;a<32;a++)for(uint32_t b=0;b<32;b++)for(uint32_t c=0;c<32;c++){
        CHECK(sauti_ym_mix_levels_asm(a,b,c)==sauti_ym_mix_levels_asm_c(a,b,c),"YM node levels %u/%u/%u",a,b,c);
    }
    for(it=0;it<60000;it++){
        uint8_t regs[16]; uint32_t ph[3],noise=rn(2),env=rnd();
        fillb(regs,sizeof regs);
        for(unsigned i=0;i<3;i++)ph[i]=rnd();
        CHECK(sauti_ym_mix_node_asm(regs,ph,noise,env)==sauti_ym_mix_node_asm_c(regs,ph,noise,env),"YM node gate");
    }
    {
        double a=0.0,b=0.0;
        for(it=0;it<60000;it++){
            uint32_t node=rn(65536);
            float x=sauti_ym_dc_block_asm(&a,node),y=sauti_ym_dc_block_asm_c(&b,node);
            CHECK(memcmp(&x,&y,sizeof x)==0 && memcmp(&a,&b,sizeof a)==0,"YM DC blocker");
        }
    }
    {
        double coeff[1027];
        float samples[1027];
        for(it=0;it<8192;it++){
            size_t count=it<1026?(size_t)it:rn(1026);
            unsigned offset=(unsigned)it&1u;
            for(size_t j=0;j<count+offset;j++){
                coeff[j]=(double)(int32_t)rnd()/2147483648.0;
                samples[j]=(float)(int32_t)rnd()/2147483648.0f;
            }
            double x=sauti_ym_fir_dot_asm(coeff+offset,samples+offset,count);
            double y=sauti_ym_fir_dot_asm_c(coeff+offset,samples+offset,count);
            CHECK(memcmp(&x,&y,sizeof x)==0,"YM FIR count=%zu offset=%u",count,offset);
        }
    }
    for(shape=0;shape<16;shape++){
        Env a,b; sauti_ym_env_init_asm(&a,shape);sauti_ym_env_init_asm_c(&b,shape);
        for(it=0;it<4096;it++){
            if(it%257==0){sauti_ym_env_init_asm(&a,shape);sauti_ym_env_init_asm_c(&b,shape);}
            uint32_t ticks=rn(65),p=rn(4)?rn(40):rn(65536);
            uint32_t x=sauti_ym_env_counter_asm(&a,ticks,p),y=sauti_ym_env_counter_asm_c(&b,ticks,p);
            CHECK(x==y && memcmp(&a,&b,sizeof a)==0,"envelope counter shape=%u ticks=%u period=%u",shape,ticks,p);
        }
    }
    for (shape = 0; shape < 32; shape++) for (it = 0; it < 300; it++) {
        Env a, b2; uint32_t s, k; memset(&a, 0xcc, sizeof a); memset(&b2, 0xcc, sizeof b2);
        sauti_ym_env_init_asm(&a, shape); sauti_ym_env_init_asm_c(&b2, shape);
        CHECK(memcmp(&a, &b2, sizeof a) == 0, "env init shape=%u", shape);
        for (k = 0; k < 40; k++) {
            const uint32_t st = rn(3) == 0 ? rn(1u << 20) : rn(1u << 24), pe = rn(40); s = sauti_ym_env_step_asm(&a, st, pe); b = sauti_ym_env_step_asm_c(&b2, st, pe);
            CHECK(s == b && memcmp(&a, &b2, sizeof a) == 0, "env step shape=%u st=%u pe=%u: %u/%u", shape, st, pe, s, b);
        }
    }
    for (b = 0; b < 256; b++) for (attr = 0; attr < 8; attr++) { uint8_t v = (uint8_t)b; const float x = sauti_ym_drum_sample_asm(&v, attr), y = sauti_ym_drum_sample_asm_c(&v, attr); CHECK(feq(x, y), "drum byte=%u attr=%u: %.9g/%.9g", b, attr, (double)x, (double)y); }
}
/* 2^(q/4) tak jak ldexpf: dzielenie ku zeru, reszta 0..3. */
static float mp3_qexp_ref(const float *qtab, int q) {
    int e = q / 4;
    int r = q - e * 4;
    if (r < 0) {
        r += 4;
        e -= 1;
    }
    return ldexpf(qtab[r], e);
}

static void t_mp3(void) {
    int it;
    for (it = 0; it < 2000; it++) {
        float a[64], b[64];
        size_t n = rn(5) == 0 ? rn(3) : rn(65);
        size_t stride = 1u + rn(8);
        size_t ns = rn(5) == 0 ? 0u : 1u + rn(8);
        float r1, r2;
        fill(a, 64);
        fill(b, 64);
        r1 = sauti_mp3_dot_asm(a, b, n);
        r2 = sauti_mp3_dot_asm_c(a, b, n);
        CHECK(feq(r1, r2), "mp3 dot n=%zu", n);
        r1 = sauti_mp3_stride_sum_asm(a, stride, ns);
        r2 = sauti_mp3_stride_sum_asm_c(a, stride, ns);
        CHECK(feq(r1, r2), "mp3 stride n=%zu st=%zu", ns, stride);
    }
    CHECK(feq(sauti_mp3_dot_asm(NULL, NULL, 4), sauti_mp3_dot_asm_c(NULL, NULL, 4)), "mp3 dot null");
    CHECK(feq(sauti_mp3_stride_sum_asm(NULL, 1, 4), sauti_mp3_stride_sum_asm_c(NULL, 1, 4)), "mp3 sum null");
    {
        float z[4] = {1.0f, 2.0f, 3.0f, 4.0f};
        CHECK(feq(sauti_mp3_dot_asm(z, z, 0), sauti_mp3_dot_asm_c(z, z, 0)), "mp3 dot n0");
        CHECK(feq(sauti_mp3_stride_sum_asm(z, 2, 0), sauti_mp3_stride_sum_asm_c(z, 2, 0)), "mp3 sum n0");
    }
    for (it = 0; it < 2000; it++) {
        float x[64], c[64];
        size_t n = rn(6) == 0 ? (size_t)rn(4) : (rn(3) == 0 ? 18u : (rn(2) ? 6u : 1u + rn(36)));
        float r1, r2;
        fill(x, 64);
        fill(c, 64);
        r1 = sauti_mp3_imdct_row_asm(x, c, n);
        r2 = sauti_mp3_imdct_row_asm_c(x, c, n);
        CHECK(feq(r1, r2), "mp3 imdct n=%zu", n);
    }
    CHECK(feq(sauti_mp3_imdct_row_asm(NULL, NULL, 18), sauti_mp3_imdct_row_asm_c(NULL, NULL, 18)), "mp3 imdct null");
    {
        float z[4] = {1.0f, -2.0f, 0.5f, 0.25f};
        CHECK(feq(sauti_mp3_imdct_row_asm(z, z, 0), sauti_mp3_imdct_row_asm_c(z, z, 0)), "mp3 imdct n0");
        CHECK(feq(sauti_mp3_imdct_row_asm(z, z, 4), sauti_mp3_imdct_row_asm_c(z, z, 4)), "mp3 imdct n4");
    }
    for (it = 0; it < 2000; it++) {
        float ov1[18], ov2[18], y[36], win[36], t1[18], t2[18];
        fill(ov1, 18);
        memcpy(ov2, ov1, sizeof ov1);
        fill(y, 36);
        fill(win, 36);
        fill(t1, 18);
        memcpy(t2, t1, sizeof t1);
        sauti_mp3_overlap18_asm(ov1, y, win, t1);
        sauti_mp3_overlap18_asm_c(ov2, y, win, t2);
        CHECK(memcmp(ov1, ov2, sizeof ov1) == 0 && memcmp(t1, t2, sizeof t1) == 0, "mp3 overlap");
    }
    {
        float ov[18], y[36], win[36], t[18];
        float ov0[18], y0[36], win0[36], t0[18];
        fill(ov, 18);
        fill(y, 36);
        fill(win, 36);
        fill(t, 18);
        memcpy(ov0, ov, sizeof ov);
        memcpy(y0, y, sizeof y);
        memcpy(win0, win, sizeof win);
        memcpy(t0, t, sizeof t);
        sauti_mp3_overlap18_asm(NULL, y, win, t);
        sauti_mp3_overlap18_asm(ov, NULL, win, t);
        sauti_mp3_overlap18_asm(ov, y, NULL, t);
        sauti_mp3_overlap18_asm(ov, y, win, NULL);
        sauti_mp3_overlap18_asm(NULL, NULL, NULL, NULL);
        sauti_mp3_overlap18_asm_c(NULL, y, win, t);
        sauti_mp3_overlap18_asm_c(ov, NULL, win, t);
        sauti_mp3_overlap18_asm_c(ov, y, NULL, t);
        sauti_mp3_overlap18_asm_c(ov, y, win, NULL);
        sauti_mp3_overlap18_asm_c(NULL, NULL, NULL, NULL);
        CHECK(memcmp(ov, ov0, sizeof ov) == 0 && memcmp(y, y0, sizeof y) == 0 &&
              memcmp(win, win0, sizeof win) == 0 && memcmp(t, t0, sizeof t) == 0,
              "mp3 overlap null");
    }
    for (it = 0; it < 2000; it++) {
        float xr1[576], xr2[576], cs[8], ca[8];
        int nsb = (int)rn(32);
        fill(xr1, 576);
        memcpy(xr2, xr1, sizeof xr1);
        fill(cs, 8);
        fill(ca, 8);
        sauti_mp3_antialias_asm(xr1, cs, ca, nsb);
        sauti_mp3_antialias_asm_c(xr2, cs, ca, nsb);
        CHECK(memcmp(xr1, xr2, sizeof xr1) == 0, "mp3 aa nsb=%d", nsb);
    }
    {
        float xr[576], xr0[576], cs[8], ca[8];
        fill(xr, 576);
        memcpy(xr0, xr, sizeof xr);
        fill(cs, 8);
        fill(ca, 8);
        sauti_mp3_antialias_asm(xr, cs, ca, 0);
        sauti_mp3_antialias_asm(xr, cs, ca, -1);
        sauti_mp3_antialias_asm_c(xr, cs, ca, 0);
        sauti_mp3_antialias_asm_c(xr, cs, ca, -5);
        CHECK(memcmp(xr, xr0, sizeof xr) == 0, "mp3 aa nsb<=0");
    }
    {
        float xr[576], xr0[576], cs[8], ca[8], cs0[8], ca0[8];
        fill(xr, 576);
        fill(cs, 8);
        fill(ca, 8);
        memcpy(xr0, xr, sizeof xr);
        memcpy(cs0, cs, sizeof cs);
        memcpy(ca0, ca, sizeof ca);
        sauti_mp3_antialias_asm(NULL, cs, ca, 31);
        sauti_mp3_antialias_asm(xr, NULL, ca, 31);
        sauti_mp3_antialias_asm(xr, cs, NULL, 31);
        sauti_mp3_antialias_asm(NULL, NULL, NULL, 31);
        sauti_mp3_antialias_asm_c(NULL, cs, ca, 31);
        sauti_mp3_antialias_asm_c(xr, NULL, ca, 31);
        sauti_mp3_antialias_asm_c(xr, cs, NULL, 31);
        sauti_mp3_antialias_asm_c(NULL, NULL, NULL, 1);
        CHECK(memcmp(xr, xr0, sizeof xr) == 0 && memcmp(cs, cs0, sizeof cs) == 0 &&
              memcmp(ca, ca0, sizeof ca) == 0, "mp3 aa null");
    }
    for (it = 0; it < 2000; it++) {
        uint16_t nodes[32];
        uint8_t buf[32];
        unsigned nn = 1u + rn(16);
        size_t nbits = sizeof buf * 8u;
        size_t bit1 = rn((uint32_t)nbits + 1u);
        size_t bit2, end = rn(3) == 0 ? bit1 : bit1 + rn(48);
        int s1 = 0x11111111, s2 = 0x11111111;
        int r1, r2;
        unsigned i;
        fillb(buf, sizeof buf);
        for (i = 0; i < nn * 2u; i++) {
            uint32_t k = rn(10);
            if (k < 5) nodes[i] = (uint16_t)(0x8000u | (rnd() & 0x7fffu));
            else if (k < 8) nodes[i] = (uint16_t)(1u + rn(nn));
            else nodes[i] = 0;
        }
        bit2 = bit1;
        r1 = sauti_mp3_huff_walk_asm(buf, &bit1, nbits, end, nodes, nn, &s1);
        r2 = sauti_mp3_huff_walk_asm_c(buf, &bit2, nbits, end, nodes, nn, &s2);
        CHECK(r1 == r2 && bit1 == bit2 && s1 == s2, "mp3 huff nn=%u bit=%zu", nn, bit2);
    }
    {
        uint8_t buf[4] = {0x00, 0x00, 0x00, 0x00};
        uint16_t leaf[2] = {0x8005u, 0x8007u};
        uint16_t deep[4] = {1u, 1u, 1u, 1u};
        size_t bit = 3, bitc = 3;
        int s = 0x11111111, sc = 0x11111111;
        int r, rc;
        r = sauti_mp3_huff_walk_asm(buf, &bit, 32, 3, leaf, 1, &s);
        rc = sauti_mp3_huff_walk_asm_c(buf, &bitc, 32, 3, leaf, 1, &sc);
        CHECK(r == -1 && rc == -1 && bit == 3 && bitc == 3 && s == 0x11111111 && sc == 0x11111111, "mp3 huff end");
        bit = bitc = 0;
        s = sc = 0x11111111;
        r = sauti_mp3_huff_walk_asm(buf, &bit, 32, 32, leaf, 1, &s);
        rc = sauti_mp3_huff_walk_asm_c(buf, &bitc, 32, 32, leaf, 1, &sc);
        CHECK(r == 0 && rc == 0 && bit == 1 && bitc == 1 && s == 5 && sc == 5, "mp3 huff leaf");
        bit = bitc = 0;
        s = sc = 0x11111111;
        r = sauti_mp3_huff_walk_asm(buf, &bit, 32, 32, deep, 2, &s);
        rc = sauti_mp3_huff_walk_asm_c(buf, &bitc, 32, 32, deep, 2, &sc);
        CHECK(r == -1 && rc == -1 && bit == 19 && bitc == 19 && s == 0x11111111 && sc == 0x11111111, "mp3 huff 19");
        bit = 4;
        s = 0x11111111;
        r = sauti_mp3_huff_walk_asm(NULL, &bit, 32, 32, leaf, 1, &s);
        rc = sauti_mp3_huff_walk_asm_c(NULL, &bit, 32, 32, leaf, 1, &s);
        CHECK(r == -1 && rc == -1 && bit == 4 && s == 0x11111111, "mp3 huff null");
        CHECK(sauti_mp3_huff_walk_asm(buf, NULL, 32, 32, leaf, 1, &s) == -1 &&
              sauti_mp3_huff_walk_asm_c(buf, NULL, 32, 32, leaf, 1, &s) == -1, "mp3 huff null bit");
    }
    for (it = 0; it < 2000; it++) {
        float ov1[18], ov2[18], y0[12], y1[12], y2[12], t1[18], t2[18];
        float y0s[12], y1s[12], y2s[12];
        fill(ov1, 18);
        memcpy(ov2, ov1, sizeof ov1);
        fill(y0, 12);
        fill(y1, 12);
        fill(y2, 12);
        memcpy(y0s, y0, sizeof y0);
        memcpy(y1s, y1, sizeof y1);
        memcpy(y2s, y2, sizeof y2);
        fill(t1, 18);
        memcpy(t2, t1, sizeof t1);
        sauti_mp3_overlap_short_asm(ov1, y0, y1, y2, t1);
        sauti_mp3_overlap_short_asm_c(ov2, y0, y1, y2, t2);
        CHECK(memcmp(ov1, ov2, sizeof ov1) == 0 && memcmp(t1, t2, sizeof t1) == 0 &&
              memcmp(y0, y0s, sizeof y0) == 0 && memcmp(y1, y1s, sizeof y1) == 0 &&
              memcmp(y2, y2s, sizeof y2) == 0, "mp3 short overlap");
    }
    {
        float ov[18], y0[12], y1[12], y2[12], t[18];
        float exp_ov[18], exp_t[18];
        int i;
        for (i = 0; i < 18; i++) ov[i] = (float)(i + 1);
        for (i = 0; i < 12; i++) {
            y0[i] = 0.5f;
            y1[i] = -1.0f;
            y2[i] = 2.0f;
        }
        for (i = 0; i < 6; i++) {
            exp_t[i] = (float)(i + 1);
            exp_t[6 + i] = (float)(i + 7) + 0.5f;
            exp_t[12 + i] = -0.5f;
            exp_ov[i] = 1.0f;
            exp_ov[6 + i] = 2.0f;
            exp_ov[12 + i] = 0.0f;
        }
        sauti_mp3_overlap_short_asm(ov, y0, y1, y2, t);
        CHECK(memcmp(t, exp_t, sizeof t) == 0 && memcmp(ov, exp_ov, sizeof ov) == 0, "mp3 short overlap literal");
        for (i = 0; i < 18; i++) ov[i] = (float)(i + 1);
        sauti_mp3_overlap_short_asm_c(ov, y0, y1, y2, t);
        CHECK(memcmp(t, exp_t, sizeof t) == 0 && memcmp(ov, exp_ov, sizeof ov) == 0, "mp3 short overlap literal c");
    }
    {
        float ov[18], ov0[18], y0[12], y1[12], y2[12], t[18], t0[18];
        float y0s[12], y1s[12], y2s[12];
        fill(ov, 18);
        fill(y0, 12);
        fill(y1, 12);
        fill(y2, 12);
        fill(t, 18);
        memcpy(ov0, ov, sizeof ov);
        memcpy(y0s, y0, sizeof y0);
        memcpy(y1s, y1, sizeof y1);
        memcpy(y2s, y2, sizeof y2);
        memcpy(t0, t, sizeof t);
        sauti_mp3_overlap_short_asm(NULL, y0, y1, y2, t);
        sauti_mp3_overlap_short_asm(ov, NULL, y1, y2, t);
        sauti_mp3_overlap_short_asm(ov, y0, NULL, y2, t);
        sauti_mp3_overlap_short_asm(ov, y0, y1, NULL, t);
        sauti_mp3_overlap_short_asm(ov, y0, y1, y2, NULL);
        sauti_mp3_overlap_short_asm(NULL, NULL, NULL, NULL, NULL);
        sauti_mp3_overlap_short_asm_c(NULL, y0, y1, y2, t);
        sauti_mp3_overlap_short_asm_c(ov, NULL, y1, y2, t);
        sauti_mp3_overlap_short_asm_c(ov, y0, NULL, y2, t);
        sauti_mp3_overlap_short_asm_c(ov, y0, y1, NULL, t);
        sauti_mp3_overlap_short_asm_c(ov, y0, y1, y2, NULL);
        sauti_mp3_overlap_short_asm_c(NULL, NULL, NULL, NULL, NULL);
        CHECK(memcmp(ov, ov0, sizeof ov) == 0 && memcmp(t, t0, sizeof t) == 0 &&
              memcmp(y0, y0s, sizeof y0) == 0 && memcmp(y1, y1s, sizeof y1) == 0 &&
              memcmp(y2, y2s, sizeof y2) == 0, "mp3 short overlap null");
    }
    for (it = 0; it < 2000; it++) {
        float a[18], b[18], orig[18];
        int sb = (int)rn(64) - 16;
        fill(a, 18);
        memcpy(b, a, sizeof a);
        memcpy(orig, a, sizeof a);
        sauti_mp3_freq_invert_asm(a, sb);
        sauti_mp3_freq_invert_asm_c(b, sb);
        CHECK(memcmp(a, b, sizeof a) == 0 && ((sb & 1) == 0 ? memcmp(a, orig, sizeof a) == 0 : 1),
              "mp3 freq invert sb=%d", sb);
    }
    {
        float t[18], exp[18], u[18];
        int i;
        for (i = 0; i < 18; i++) t[i] = (float)(i + 1);
        t[1] = 0.0f;
        t[3] = -0.0f;
        for (i = 0; i < 18; i++) exp[i] = (i & 1) ? -t[i] : t[i];
        memcpy(u, t, sizeof t);
        sauti_mp3_freq_invert_asm(t, 1);
        CHECK(memcmp(t, exp, sizeof t) == 0, "mp3 freq invert literal");
        sauti_mp3_freq_invert_asm_c(u, -1);
        CHECK(memcmp(u, exp, sizeof u) == 0, "mp3 freq invert literal c");
    }
    {
        float t[18], t0[18];
        fill(t, 18);
        memcpy(t0, t, sizeof t);
        sauti_mp3_freq_invert_asm(NULL, 1);
        sauti_mp3_freq_invert_asm(t, 0);
        sauti_mp3_freq_invert_asm(t, 2);
        sauti_mp3_freq_invert_asm(t, -2);
        sauti_mp3_freq_invert_asm(t, -4);
        sauti_mp3_freq_invert_asm_c(NULL, 31);
        sauti_mp3_freq_invert_asm_c(t, 0);
        sauti_mp3_freq_invert_asm_c(t, 2);
        sauti_mp3_freq_invert_asm_c(t, -2);
        sauti_mp3_freq_invert_asm_c(t, -4);
        CHECK(memcmp(t, t0, sizeof t) == 0, "mp3 freq invert even/null");
    }
    for (it = 0; it < 2000; it++) {
        float a[64], b[64], d1[64], d2[64], as[64], bs[64];
        size_t n = rn(8) == 0 ? 0u : (rn(5) == 0 ? 12u : (rn(5) == 0 ? 64u : 1u + rn(64)));
        int inplace = rn(2);
        int src_ok = 1;
        fill(a, 64);
        fill(b, 64);
        memcpy(as, a, sizeof a);
        memcpy(bs, b, sizeof b);
        if (inplace) {
            memcpy(d1, a, sizeof a);
            memcpy(d2, a, sizeof a);
            sauti_mp3_scale_asm(d1, d1, b, n);
            sauti_mp3_scale_asm_c(d2, d2, b, n);
        } else {
            fill(d1, 64);
            memcpy(d2, d1, sizeof d1);
            sauti_mp3_scale_asm(d1, a, b, n);
            sauti_mp3_scale_asm_c(d2, a, b, n);
            src_ok = memcmp(a, as, sizeof a) == 0;
        }
        CHECK(src_ok && memcmp(d1, d2, sizeof d1) == 0 && memcmp(b, bs, sizeof b) == 0,
              "mp3 scale n=%zu", n);
    }
    {
        float a[4] = {1.5f, 0.0f, -0.0f, -2.0f};
        float b[4] = {2.0f, -1.0f, 2.0f, -0.5f};
        float exp[4], d[4], u[4];
        exp[0] = 1.5f * 2.0f;
        exp[1] = 0.0f * -1.0f;
        exp[2] = -0.0f * 2.0f;
        exp[3] = -2.0f * -0.5f;
        sauti_mp3_scale_asm(d, a, b, 4);
        CHECK(memcmp(d, exp, sizeof d) == 0, "mp3 scale literal");
        sauti_mp3_scale_asm_c(u, a, b, 4);
        CHECK(memcmp(u, exp, sizeof u) == 0, "mp3 scale literal c");
    }
    {
        float a[8], b[8], d[8], a0[8], b0[8], d0[8];
        fill(a, 8);
        fill(b, 8);
        fill(d, 8);
        memcpy(a0, a, sizeof a);
        memcpy(b0, b, sizeof b);
        memcpy(d0, d, sizeof d);
        sauti_mp3_scale_asm(NULL, a, b, 4);
        sauti_mp3_scale_asm(d, NULL, b, 4);
        sauti_mp3_scale_asm(d, a, NULL, 4);
        sauti_mp3_scale_asm(d, a, b, 0);
        sauti_mp3_scale_asm(NULL, NULL, NULL, 4);
        sauti_mp3_scale_asm_c(NULL, a, b, 4);
        sauti_mp3_scale_asm_c(d, NULL, b, 4);
        sauti_mp3_scale_asm_c(d, a, NULL, 4);
        sauti_mp3_scale_asm_c(d, a, b, 0);
        sauti_mp3_scale_asm_c(NULL, NULL, NULL, 4);
        CHECK(memcmp(a, a0, sizeof a) == 0 && memcmp(b, b0, sizeof b) == 0 &&
              memcmp(d, d0, sizeof d) == 0, "mp3 scale null");
    }
    for (it = 0; it < 2000; it++) {
        uint8_t buf[32];
        size_t nbits = sizeof buf * 8u;
        size_t bit1 = rn((uint32_t)nbits + 1u);
        size_t bit2, end = rn(4) == 0 ? bit1 : bit1 + rn(40);
        int v = rn(6) == 0 ? (rn(2) ? -1 - (int)rn(3) : 8207 + (int)rn(4)) : (rn(3) == 0 ? 15 : (int)rn(16));
        int lin = rn(5) == 0 ? -1 - (int)rn(3) : (int)rn(15);
        int o1 = 0x11111111, o2 = 0x11111111;
        int r1, r2;
        fillb(buf, sizeof buf);
        bit2 = bit1;
        r1 = sauti_mp3_huff_magnitude_asm(buf, &bit1, nbits, end, v, lin, &o1);
        r2 = sauti_mp3_huff_magnitude_asm_c(buf, &bit2, nbits, end, v, lin, &o2);
        CHECK(r1 == r2 && bit1 == bit2 && o1 == o2, "mp3 mag v=%d lin=%d", v, lin);
    }
    {
        uint8_t z[2] = {0x00, 0x00};
        uint8_t neg[1] = {0x80};
        uint8_t lin[2] = {0xB0, 0x00};
        uint8_t big[2] = {0xFF, 0xF8};
        uint8_t over[2] = {0xFF, 0xFE};
        uint8_t part[1] = {0xE0};
        size_t bit = 0, bitc = 0;
        int o = 0x11111111, oc = 0x11111111;
        int r, rc;
        r = sauti_mp3_huff_magnitude_asm(z, &bit, 16, 0, 0, 13, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(z, &bitc, 16, 0, 0, 13, &oc);
        CHECK(r == 0 && rc == 0 && bit == 0 && bitc == 0 && o == 0 && oc == 0, "mp3 mag zero");
        bit = bitc = 0;
        o = oc = 0x11111111;
        r = sauti_mp3_huff_magnitude_asm(z, &bit, 16, 16, 1, 0, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(z, &bitc, 16, 16, 1, 0, &oc);
        CHECK(r == 0 && rc == 0 && bit == 1 && bitc == 1 && o == 1 && oc == 1, "mp3 mag sign0");
        bit = bitc = 0;
        r = sauti_mp3_huff_magnitude_asm(neg, &bit, 16, 16, 1, 0, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(neg, &bitc, 16, 16, 1, 0, &oc);
        CHECK(r == 0 && rc == 0 && bit == 1 && bitc == 1 && o == -1 && oc == -1, "mp3 mag sign1");
        bit = bitc = 0;
        r = sauti_mp3_huff_magnitude_asm(lin, &bit, 16, 16, 15, 3, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(lin, &bitc, 16, 16, 15, 3, &oc);
        CHECK(r == 0 && rc == 0 && bit == 4 && bitc == 4 && o == -20 && oc == -20, "mp3 mag linbits");
        bit = bitc = 5;
        o = oc = 0x11111111;
        r = sauti_mp3_huff_magnitude_asm(lin, &bit, 16, 5, 15, 3, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(lin, &bitc, 16, 5, 15, 3, &oc);
        CHECK(r == -1 && rc == -1 && bit == 5 && bitc == 5 && o == 0x11111111 && oc == 0x11111111, "mp3 mag no lin");
        bit = bitc = 0;
        r = sauti_mp3_huff_magnitude_asm(part, &bit, 16, 3, 15, 3, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(part, &bitc, 16, 3, 15, 3, &oc);
        CHECK(r == -1 && rc == -1 && bit == 3 && bitc == 3 && o == 0x11111111 && oc == 0x11111111, "mp3 mag no sign");
        bit = bitc = 2;
        r = sauti_mp3_huff_magnitude_asm(z, &bit, 16, 16, 8207, 4, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(z, &bitc, 16, 16, 8207, 4, &oc);
        CHECK(r == -1 && rc == -1 && bit == 2 && bitc == 2 && o == 0x11111111 && oc == 0x11111111, "mp3 mag range");
        r = sauti_mp3_huff_magnitude_asm(z, &bit, 16, 16, -1, 4, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(z, &bitc, 16, 16, -1, 4, &oc);
        CHECK(r == -1 && rc == -1 && bit == 2 && bitc == 2 && o == 0x11111111 && oc == 0x11111111, "mp3 mag neg");
        bit = bitc = 0;
        r = sauti_mp3_huff_magnitude_asm(neg, &bit, 16, 16, 15, -1, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(neg, &bitc, 16, 16, 15, -1, &oc);
        CHECK(r == 0 && rc == 0 && bit == 1 && bitc == 1 && o == -15 && oc == -15, "mp3 mag nolin");
        bit = bitc = 0;
        r = sauti_mp3_huff_magnitude_asm(big, &bit, 16, 16, 15, 13, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(big, &bitc, 16, 16, 15, 13, &oc);
        CHECK(r == 0 && rc == 0 && bit == 14 && bitc == 14 && o == 8206 && oc == 8206, "mp3 mag 8206");
        bit = bitc = 0;
        o = oc = 0x11111111;
        r = sauti_mp3_huff_magnitude_asm(over, &bit, 32, 32, 15, 14, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(over, &bitc, 32, 32, 15, 14, &oc);
        CHECK(r == -1 && rc == -1 && bit == 14 && bitc == 14 && o == 0x11111111 && oc == 0x11111111, "mp3 mag over");
        bit = 4;
        o = 0x11111111;
        r = sauti_mp3_huff_magnitude_asm(NULL, &bit, 16, 16, 15, 3, &o);
        rc = sauti_mp3_huff_magnitude_asm_c(NULL, &bit, 16, 16, 15, 3, &o);
        CHECK(r == -1 && rc == -1 && bit == 4 && o == 0x11111111, "mp3 mag null");
        CHECK(sauti_mp3_huff_magnitude_asm(z, NULL, 16, 16, 1, 0, &o) == -1 &&
              sauti_mp3_huff_magnitude_asm_c(z, NULL, 16, 16, 1, 0, &o) == -1 &&
              sauti_mp3_huff_magnitude_asm(z, &bit, 16, 16, 1, 0, NULL) == -1 &&
              sauti_mp3_huff_magnitude_asm_c(z, &bit, 16, 16, 1, 0, NULL) == -1 &&
              bit == 4, "mp3 mag null bit");
    }
    for (it = 0; it < 2000; it++) {
        float tab[4];
        int mode = (int)rn(4);
        int q;
        float a, c;
        fill(tab, 4);
        if (mode == 0) q = (int)rn(801) - 400;
        else if (mode == 1) q = (int)rnd();
        else if (mode == 2) q = (-2147483647 - 1) + (int)rn(32);
        else q = 2147483647 - (int)rn(32);
        a = sauti_mp3_qexp_asm(tab, q);
        c = sauti_mp3_qexp_asm_c(tab, q);
        CHECK(feq(a, c), "mp3 qexp q=%d", q);
    }
    {
        static const float qtab[4] = {
            1.0f,
            1.1892071150027210f,
            1.4142135623730951f,
            1.6817928305074290f
        };
        float ntab[4];
        int q;
        int i;
        for (i = 0; i < 4; i++) ntab[i] = -qtab[i];
        for (q = -1200; q <= 1203; q++) {
            float a = sauti_mp3_qexp_asm(qtab, q);
            float c = sauti_mp3_qexp_asm_c(qtab, q);
            float g = mp3_qexp_ref(qtab, q);
            float an = sauti_mp3_qexp_asm(ntab, q);
            float cn = sauti_mp3_qexp_asm_c(ntab, q);
            float gn = mp3_qexp_ref(ntab, q);
            CHECK(feq(a, c) && feq(a, g) && feq(an, cn) && feq(an, gn), "mp3 qexp q=%d", q);
        }
        q = -2147483647 - 1;
        CHECK(feq(sauti_mp3_qexp_asm(qtab, q), mp3_qexp_ref(qtab, q)) &&
              feq(sauti_mp3_qexp_asm_c(qtab, q), mp3_qexp_ref(qtab, q)) &&
              feq(sauti_mp3_qexp_asm(ntab, q), mp3_qexp_ref(ntab, q)) &&
              feq(sauti_mp3_qexp_asm_c(ntab, q), mp3_qexp_ref(ntab, q)) &&
              feq(sauti_mp3_qexp_asm(qtab, 2147483647), mp3_qexp_ref(qtab, 2147483647)) &&
              feq(sauti_mp3_qexp_asm_c(qtab, 2147483647), mp3_qexp_ref(qtab, 2147483647)) &&
              feq(sauti_mp3_qexp_asm(ntab, 2147483647), mp3_qexp_ref(ntab, 2147483647)) &&
              feq(sauti_mp3_qexp_asm_c(ntab, 2147483647), mp3_qexp_ref(ntab, 2147483647)),
              "mp3 qexp extremes");
        CHECK(feq(sauti_mp3_qexp_asm(NULL, 5), 0.0f) &&
              feq(sauti_mp3_qexp_asm_c(NULL, -7), 0.0f), "mp3 qexp null");
        {
            float spec[4];
            uint32_t bits[3] = { 0u, 0x7f800000u, 1u };
            memcpy(&spec[0], &bits[0], 4);
            memcpy(&spec[1], &bits[1], 4);
            memcpy(&spec[2], &bits[2], 4);
            spec[3] = 1.0f;
            CHECK(feq(sauti_mp3_qexp_asm(spec, 0), spec[0]) &&
                  feq(sauti_mp3_qexp_asm_c(spec, 0), spec[0]) &&
                  feq(sauti_mp3_qexp_asm(spec + 1, 0), spec[1]) &&
                  feq(sauti_mp3_qexp_asm_c(spec + 1, 0), spec[1]) &&
                  feq(sauti_mp3_qexp_asm(spec + 2, 0), spec[2]) &&
                  feq(sauti_mp3_qexp_asm_c(spec + 2, 0), spec[2]),
                  "mp3 qexp passthrough");
        }
    }
    for (it = 0; it < 2000; it++) {
        float fifo[1024], u1[512], u2[512], saved[1024];
        fill(fifo, 1024);
        memcpy(saved, fifo, sizeof fifo);
        fill(u1, 512);
        memcpy(u2, u1, sizeof u1);
        sauti_mp3_gather_asm(u1, fifo);
        sauti_mp3_gather_asm_c(u2, fifo);
        CHECK(memcmp(u1, u2, sizeof u1) == 0 && memcmp(fifo, saved, sizeof fifo) == 0,
              "mp3 gather");
    }
    {
        float fifo[1024], u1[512], u2[512], exp[512];
        float keep[512], line[1024], line0[1024];
        int i, j;
        for (i = 0; i < 1024; i++) fifo[i] = (float)(i + 1);
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 32; j++) {
                exp[i * 64 + j] = fifo[i * 128 + j];
                exp[i * 64 + 32 + j] = fifo[i * 128 + 96 + j];
            }
        }
        sauti_mp3_gather_asm(u1, fifo);
        sauti_mp3_gather_asm_c(u2, fifo);
        CHECK(memcmp(u1, exp, sizeof exp) == 0 && memcmp(u2, exp, sizeof exp) == 0,
              "mp3 gather literal");
        fill(keep, 512);
        fill(line, 1024);
        memcpy(line0, line, sizeof line);
        memcpy(u1, keep, sizeof keep);
        memcpy(u2, keep, sizeof keep);
        sauti_mp3_gather_asm(NULL, line);
        sauti_mp3_gather_asm(u1, NULL);
        sauti_mp3_gather_asm(NULL, NULL);
        sauti_mp3_gather_asm_c(NULL, line);
        sauti_mp3_gather_asm_c(u2, NULL);
        sauti_mp3_gather_asm_c(NULL, NULL);
        CHECK(memcmp(u1, keep, sizeof keep) == 0 && memcmp(u2, keep, sizeof keep) == 0 &&
              memcmp(line, line0, sizeof line) == 0, "mp3 gather null");
    }
    for (it = 0; it < 2000; it++) {
        float L1[64], R1[64], L2[64], R2[64], s, s0;
        size_t n = rn(5) == 0 ? 0u : 1u + rn(64);
        int scaled = (int)rn(2);
        const float *sp;
        fill(L1, 64);
        fill(R1, 64);
        memcpy(L2, L1, sizeof L1);
        memcpy(R2, R1, sizeof R1);
        s = rf();
        s0 = s;
        sp = scaled ? &s : NULL;
        sauti_mp3_ms_asm(L1, R1, n, sp);
        sauti_mp3_ms_asm_c(L2, R2, n, sp);
        CHECK(memcmp(L1, L2, sizeof L1) == 0 && memcmp(R1, R2, sizeof R1) == 0 &&
              (!scaled || memcmp(&s, &s0, 4) == 0), "mp3 ms n=%zu", n);
    }
    {
        float L0[4] = {1.5f, 0.0f, -0.0f, -2.0f};
        float R0[4] = {-0.5f, -0.0f, 0.0f, 3.0f};
        float L[4], R[4], Ls[4], Rs[4], Lc[4], Rc[4], Le[4], Re[4];
        float s = 0.7071067811865476f;
        float bigL[576], bigR[576], bigL2[576], bigR2[576];
        float keepL[4], keepR[4];
        int i;
        for (i = 0; i < 4; i++) {
            float mid = L0[i], side = R0[i];
            Le[i] = mid + side;
            Re[i] = mid - side;
        }
        memcpy(L, L0, sizeof L0);
        memcpy(R, R0, sizeof R0);
        memcpy(Lc, L0, sizeof L0);
        memcpy(Rc, R0, sizeof R0);
        sauti_mp3_ms_asm(L, R, 4, NULL);
        sauti_mp3_ms_asm_c(Lc, Rc, 4, NULL);
        CHECK(memcmp(L, Le, sizeof L) == 0 && memcmp(R, Re, sizeof R) == 0 &&
              memcmp(Lc, Le, sizeof L) == 0 && memcmp(Rc, Re, sizeof R) == 0,
              "mp3 ms literal");
        for (i = 0; i < 4; i++) {
            float mid = L0[i], side = R0[i];
            Le[i] = (mid + side) * s;
            Re[i] = (mid - side) * s;
        }
        memcpy(Ls, L0, sizeof L0);
        memcpy(Rs, R0, sizeof R0);
        memcpy(Lc, L0, sizeof L0);
        memcpy(Rc, R0, sizeof R0);
        sauti_mp3_ms_asm(Ls, Rs, 4, &s);
        sauti_mp3_ms_asm_c(Lc, Rc, 4, &s);
        CHECK(memcmp(Ls, Le, sizeof Le) == 0 && memcmp(Rs, Re, sizeof Re) == 0 &&
              memcmp(Lc, Le, sizeof Le) == 0 && memcmp(Rc, Re, sizeof Re) == 0,
              "mp3 ms scale");
        fill(bigL, 576);
        fill(bigR, 576);
        memcpy(bigL2, bigL, sizeof bigL);
        memcpy(bigR2, bigR, sizeof bigR);
        sauti_mp3_ms_asm(bigL, bigR, 576, NULL);
        sauti_mp3_ms_asm_c(bigL2, bigR2, 576, NULL);
        CHECK(memcmp(bigL, bigL2, sizeof bigL) == 0 && memcmp(bigR, bigR2, sizeof bigR) == 0,
              "mp3 ms 576");
        memcpy(keepL, L, sizeof L);
        memcpy(keepR, R, sizeof R);
        sauti_mp3_ms_asm(NULL, R, 4, NULL);
        sauti_mp3_ms_asm(L, NULL, 4, &s);
        sauti_mp3_ms_asm(L, R, 0, &s);
        sauti_mp3_ms_asm(NULL, NULL, 4, NULL);
        sauti_mp3_ms_asm_c(NULL, R, 4, NULL);
        sauti_mp3_ms_asm_c(L, NULL, 4, &s);
        sauti_mp3_ms_asm_c(L, R, 0, &s);
        sauti_mp3_ms_asm_c(NULL, NULL, 4, NULL);
        CHECK(memcmp(L, keepL, sizeof L) == 0 && memcmp(R, keepR, sizeof R) == 0,
              "mp3 ms null");
    }
    for (it = 0; it < 2000; it++) {
        float L1[64], R1[64], L2[64], R2[64];
        size_t n = rn(5) == 0 ? 0u : 1u + rn(64);
        float a = rf(), b = rf();
        fill(L1, 64);
        fill(R1, 64);
        memcpy(L2, L1, sizeof L1);
        memcpy(R2, R1, sizeof R1);
        sauti_mp3_is_asm(L1, R1, n, a, b);
        sauti_mp3_is_asm_c(L2, R2, n, a, b);
        CHECK(memcmp(L1, L2, sizeof L1) == 0 && memcmp(R1, R2, sizeof R1) == 0,
              "mp3 is n=%zu", n);
    }
    {
        float L0[4] = {2.0f, -0.0f, 1.5f, -4.0f};
        float R0[4] = {99.0f, 1.0f, -0.0f, 0.0f};
        float a = 0.5f, b = -2.0f;
        float L[4], R[4], Lc[4], Rc[4], Le[4], Re[4];
        float keepL[4], keepR[4];
        int i;
        for (i = 0; i < 4; i++) {
            Le[i] = L0[i] * a;
            Re[i] = L0[i] * b;
        }
        memcpy(L, L0, sizeof L0);
        memcpy(R, R0, sizeof R0);
        memcpy(Lc, L0, sizeof L0);
        memcpy(Rc, R0, sizeof R0);
        sauti_mp3_is_asm(L, R, 4, a, b);
        sauti_mp3_is_asm_c(Lc, Rc, 4, a, b);
        CHECK(memcmp(L, Le, sizeof L) == 0 && memcmp(R, Re, sizeof R) == 0 &&
              memcmp(Lc, Le, sizeof L) == 0 && memcmp(Rc, Re, sizeof R) == 0,
              "mp3 is literal");
        memcpy(keepL, L, sizeof L);
        memcpy(keepR, R, sizeof R);
        sauti_mp3_is_asm(NULL, R, 4, a, b);
        sauti_mp3_is_asm(L, NULL, 4, a, b);
        sauti_mp3_is_asm(L, R, 0, a, b);
        sauti_mp3_is_asm_c(NULL, R, 4, a, b);
        sauti_mp3_is_asm_c(L, NULL, 4, a, b);
        sauti_mp3_is_asm_c(L, R, 0, a, b);
        CHECK(memcmp(L, keepL, sizeof L) == 0 && memcmp(R, keepR, sizeof R) == 0,
              "mp3 is null");
    }
    for (it = 0; it < 2000; it++) {
        int16_t bands[14];
        int widths[13];
        float a[576], b[576];
        int mode = (int)rn(3);
        int target = mode == 0 ? 192 : (int)rn(193);
        int sum = 0;
        int i, short_start, sw, r1, r2;
        for (i = 0; i < 12; i++) {
            int room = target - sum;
            int w = room == 0 ? 0 : (int)rn((unsigned)room + 1);
            widths[i] = w;
            sum += w;
        }
        widths[12] = target - sum;
        bands[0] = 0;
        for (i = 0; i < 13; i++) bands[i + 1] = (int16_t)(bands[i] + widths[i]);
        if (mode == 2) {
            short_start = 13;
            sw = rn(2) ? 576 : (int)rn(577);
        } else if (mode == 0 && rn(2)) {
            short_start = 3;
            sw = 3 * (int)bands[3];
        } else {
            short_start = 0;
            sw = 0;
        }
        fill(a, 576);
        memcpy(b, a, sizeof a);
        r1 = sauti_mp3_reorder_asm(a, bands, sw, short_start);
        r2 = sauti_mp3_reorder_asm_c(b, bands, sw, short_start);
        CHECK(r1 == r2 && memcmp(a, b, sizeof a) == 0, "mp3 reorder sw=%d", sw);
    }
    {
        int16_t bands[14], down[14];
        float orig[576], xr[576], xc[576], exp[576], keep[576];
        int i, sfb, w, k, pos, r1, r2;
        for (i = 0; i < 576; i++) orig[i] = (float)(i + 1);
        bands[0] = 0;
        bands[1] = 6;
        for (i = 2; i <= 13; i++) bands[i] = 192;
        memcpy(exp, orig, sizeof orig);
        pos = 0;
        for (sfb = 0; sfb < 13; sfb++) {
            int width = (int)bands[sfb + 1] - (int)bands[sfb];
            for (w = 0; w < 3; w++) {
                for (k = 0; k < width; k++) {
                    int freq = (int)bands[sfb] + k;
                    exp[(freq / 6) * 18 + w * 6 + (freq % 6)] = orig[pos++];
                }
            }
        }
        memcpy(xr, orig, sizeof orig);
        memcpy(xc, orig, sizeof orig);
        r1 = sauti_mp3_reorder_asm(xr, bands, 0, 0);
        r2 = sauti_mp3_reorder_asm_c(xc, bands, 0, 0);
        CHECK(r1 == 0 && r2 == 0 && pos == 576 && memcmp(xr, exp, sizeof exp) == 0 &&
              memcmp(xc, exp, sizeof exp) == 0, "mp3 reorder literal");
        for (i = 0; i < 14; i++) down[i] = (int16_t)(20 - i);
        memcpy(keep, orig, sizeof orig);
        memcpy(xr, orig, sizeof orig);
        memcpy(xc, orig, sizeof orig);
        r1 = sauti_mp3_reorder_asm(xr, down, 0, 0);
        r2 = sauti_mp3_reorder_asm_c(xc, down, 0, 0);
        CHECK(r1 == -1 && r2 == -1 && memcmp(xr, keep, sizeof keep) == 0 &&
              memcmp(xc, keep, sizeof keep) == 0, "mp3 reorder down");
        r1 = sauti_mp3_reorder_asm(NULL, bands, 0, 0);
        r2 = sauti_mp3_reorder_asm_c(NULL, bands, 0, 0);
        CHECK(r1 == -1 && r2 == -1 &&
              sauti_mp3_reorder_asm(keep, NULL, 0, 0) == -1 &&
              sauti_mp3_reorder_asm_c(keep, NULL, 576, 13) == -1 &&
              memcmp(keep, orig, sizeof orig) == 0, "mp3 reorder null");
    }
}
int main(void) {
    t_huffman(); t_dequant(); t_window(); t_imdct(); t_spectral(); t_headers(); t_psmix(); t_avr(); t_dvsm(); t_ym(); t_mp3();
    printf("portable kernels vs NASM: %s (%ld cases, %d differences)\n", g_fail ? "FAIL" : "PASS", g_cases, g_fail);
    return g_fail ? 1 : 0;
}
