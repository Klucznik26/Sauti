#include "sauti_aac_cpe.h"
#include "sauti_aac_lc_frame.h"
#include "sauti_aac_scalable.h"
#include "sauti_aac_tables.h"
#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

typedef struct { uint8_t bytes[256]; size_t bits; } Bits;
static void put(Bits *b, unsigned n, uint32_t value) {
    assert(n <= 32u && b->bits + n <= sizeof(b->bytes) * 8u);
    for (unsigned j = n; j > 0u; j--) {
        b->bytes[b->bits / 8u] |= (uint8_t)(((value >> (j - 1u)) & 1u) << (7u - b->bits % 8u));
        b->bits++;
    }
}
static void codeword(Bits *b, unsigned book, unsigned symbol) {
    uint32_t value;
    uint8_t n;
    assert(sauti_aac_standard_codeword(book, symbol, &value, &n));
    put(b, n, value);
}
static void window_bits(Bits *b, unsigned sequence, unsigned max_sfb, unsigned grouping) {
    put(b, 1, 0);
    put(b, 2, sequence);
    put(b, 1, 0);
    if (sequence == 2u) {
        put(b, 4, max_sfb);
        put(b, 7, grouping);
    } else put(b, 6, max_sfb);
}
static void side_and_spectrum(Bits *b, unsigned sequence, unsigned quads) {
    if (!quads) return;
    put(b, 4, 1);
    put(b, sequence == 2u ? 3u : 5u, 1);
    codeword(b, 0, 60);
    for (unsigned i = 0; i < quads; i++) codeword(b, 1, 0);
}
static void scalable_channel_head(Bits *b, int tns) {
    put(b, 1, tns ? 1u : 0u);
    if (tns) {
        put(b, 2, 1);
        put(b, 1, 1);
        put(b, 6, 1);
        put(b, 5, 0);
    }
    put(b, 1, 0);
}
/* Long-window tns_data(): one filter, 3-bit coefficients, upward, uncompressed.
 * length 49 reaches band 0 at 44100 (49 scalefactor bands). */
static void tns_long(Bits *b, unsigned length, unsigned coef) {
    put(b, 2, 1);
    put(b, 1, 0);
    put(b, 6, length);
    put(b, 5, 1);
    put(b, 1, 0);
    put(b, 1, 0);
    put(b, 3, coef);
}
static void head_tns(Bits *b, int on, unsigned length, unsigned coef) {
    put(b, 1, on ? 1u : 0u);
    if (on) tns_long(b, length, coef);
    put(b, 1, 0);
}
static void scalable_body(Bits *b, unsigned sequence, unsigned quads, unsigned gain) {
    put(b, 8, gain);
    side_and_spectrum(b, sequence, quads);
}
static void lc_mono(Bits *b, unsigned sequence, unsigned max_sfb, unsigned grouping,
                    unsigned quads, int tns, unsigned gain) {
    put(b, 3, 0);
    put(b, 4, 0);
    put(b, 8, gain);
    window_bits(b, sequence, max_sfb, grouping);
    if (sequence != 2u) put(b, 1, 0);
    if (quads) {
        put(b, 4, 1);
        put(b, sequence == 2u ? 3u : 5u, 1);
        codeword(b, 0, 60);
    }
    put(b, 1, 0);
    put(b, 1, tns ? 1u : 0u);
    if (tns) {
        put(b, 2, 1);
        put(b, 1, 1);
        put(b, 6, 1);
        put(b, 5, 0);
    }
    put(b, 1, 0);
    for (unsigned i = 0; i < quads; i++) codeword(b, 1, 0);
}
static size_t nbytes(const Bits *b) { return (b->bits + 7u) / 8u; }
static void lc_decode(const Bits *raw, SautiAacLcSynthesis *st, float *pcm) {
    SautiAacLcMonoData parsed;
    float internal[1024];
    size_t pos = 0;
    memset(&parsed, 0, sizeof parsed);
    assert(sauti_aac_lc_mono_parse(raw->bytes, nbytes(raw), &pos, 4, &parsed) == 1);
    assert(sauti_aac_lc_synthesis_frame_tns(st, 4, &parsed.ics, &parsed.sections, &parsed.factors, parsed.quant,
                                           parsed.tns_present ? &parsed.tns : NULL, internal));
    for (unsigned i = 0; i < 1024u; i++) pcm[i] = ldexpf(internal[i], -16);
}
static int any_nonzero(const float *pcm, unsigned n) {
    for (unsigned i = 0; i < n; i++)
        if (pcm[i] != 0.0f) return 1;
    return 0;
}
static void fill18(float *pcm, unsigned n) {
    for (unsigned i = 0; i < n; i++) pcm[i] = 18.0f;
}
static int near_pcm(const float *a, const float *b, unsigned n) {
    double err = 0.0, peak = 0.0;
    for (unsigned i = 0; i < n; i++) {
        double d = fabs((double)a[i] - (double)b[i]);
        double m = fabs((double)a[i]);
        if (d > err) err = d;
        if (m > peak) peak = m;
    }
    /* Separate filterbanks of a linear sum land a few float32 ulps apart. */
    return err <= peak * 1e-6 + 1e-20;
}
static int all18(const float *pcm, unsigned n) {
    for (unsigned i = 0; i < n; i++)
        if (pcm[i] != 18.0f) return 0;
    return 1;
}
static void asc_cases(void) {
    Bits b = {0};
    SautiAacScalableConfig cfg;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    memset(&cfg, 0, sizeof cfg);
    cfg.rate_index = 99;
    put(&b, 5, 2);
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == 0);
    assert(cfg.rate_index == 99);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 1);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 3, 0);
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == 1);
    assert(why == SAUTI_AAC_SCALABLE_OK && cfg.rate_index == 4 && cfg.channels == 1 && cfg.bits == 19);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 1);
    put(&b, 1, 0);
    put(&b, 1, 1);
    cfg.rate_index = 99;
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == -1);
    assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED && cfg.rate_index == 99);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 1);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 3, 1);
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == -1);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 1);
    put(&b, 1, 1);
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == -1);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 2);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 1, 1);
    put(&b, 3, 0);
    put(&b, 1, 0);
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == 1);
    assert(cfg.channels == 2 && cfg.bits == 20);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 1);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 1, 1);
    put(&b, 3, 0);
    put(&b, 1, 1);
    cfg.rate_index = 99;
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == -1);
    assert(cfg.rate_index == 99);
}
static SautiAacScalableConfig mono_cfg(void) {
    SautiAacScalableConfig cfg;
    cfg.rate_index = 4;
    cfg.channels = 1;
    cfg.bits = 19;
    return cfg;
}
static void match_mono(unsigned sequence, unsigned grouping, unsigned quads, int tns, unsigned frames) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st;
    SautiAacLcSynthesis lc;
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_lc_synthesis_init(&lc, 0));
    for (unsigned frame = 0; frame < frames; frame++) {
        unsigned use = frame == 0u ? quads : 0u;
        Bits sc = {0}, raw = {0};
        float got[1024], want[1024], sentinel[1024];
        SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
        window_bits(&sc, sequence, use ? 1u : 0u, grouping);
        scalable_channel_head(&sc, use ? tns : 0);
        scalable_body(&sc, sequence, use, 100);
        lc_mono(&raw, sequence, use ? 1u : 0u, grouping, use, use ? tns : 0, 100);
        lc_decode(&raw, &lc, want);
        assert(sauti_aac_scalable_decode(&st, sc.bytes, nbytes(&sc), &cfg, got, &why) == 1);
        assert(why == SAUTI_AAC_SCALABLE_OK);
        assert(memcmp(got, want, sizeof got) == 0);
        if (frame == 0u && quads) assert(any_nonzero(got, 1024));
        if (frame == 1u && quads) assert(any_nonzero(got, 1024));
        fill18(sentinel, 1024);
        {
            SautiAacScalableState saved = st;
            Bits cut = sc;
            assert(sauti_aac_scalable_decode(&st, cut.bytes, 1, &cfg, sentinel, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
            assert(memcmp(&st, &saved, sizeof st) == 0);
            assert(all18(sentinel, 1024));
        }
    }
}
static void rejects(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st, saved;
    float pcm[1024];
    Bits b = {0};
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    fill18(pcm, 1024);
    put(&b, 1, 0);
    put(&b, 2, 0);
    put(&b, 1, 0);
    put(&b, 6, 0);
    put(&b, 1, 0);
    put(&b, 1, 1);
    saved = st;
    assert(sauti_aac_scalable_decode(&st, b.bytes, nbytes(&b), &cfg, pcm, &why) == -1);
    assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && pcm[0] == 18.0f);
    memset(&b, 0, sizeof b);
    put(&b, 1, 1);
    assert(sauti_aac_scalable_decode(&st, b.bytes, nbytes(&b), &cfg, pcm, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_BAD && pcm[0] == 18.0f);
    cfg.channels = 2;
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    memset(&b, 0, sizeof b);
    window_bits(&b, 0, 0, 0);
    put(&b, 2, 3);
    saved = st;
    fill18(pcm, 1024);
    assert(sauti_aac_scalable_decode(&st, b.bytes, nbytes(&b), &cfg, pcm, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_BAD);
    assert(memcmp(&st, &saved, sizeof st) == 0 && pcm[0] == 18.0f);
}
static void extensions(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st, saved;
    Bits base = {0}, ext = {0};
    float plain[1024], got[1024], sentinel[1024];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    window_bits(&base, 0, 1, 0);
    scalable_channel_head(&base, 0);
    scalable_body(&base, 0, 1, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, base.bytes, nbytes(&base), &cfg, plain, &why) == 1);
    ext = base;
    put(&ext, 4, 0);
    put(&ext, 4, 0);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, ext.bytes, nbytes(&ext), &cfg, got, &why) == 1);
    assert(memcmp(plain, got, sizeof plain) == 0);
    ext = base;
    put(&ext, 4, 1);
    put(&ext, 4, 0);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, ext.bytes, nbytes(&ext), &cfg, got, &why) == 1);
    assert(memcmp(plain, got, sizeof plain) == 0);
    ext = base;
    put(&ext, 4, 1);
    put(&ext, 4, 1);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    saved = st;
    fill18(sentinel, 1024);
    assert(sauti_aac_scalable_decode(&st, ext.bytes, nbytes(&ext), &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_BAD);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    ext = base;
    put(&ext, 4, 13);
    put(&ext, 4, 0);
    assert(sauti_aac_scalable_decode(&st, ext.bytes, nbytes(&ext), &cfg, sentinel, &why) == -1);
    assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED && memcmp(&st, &saved, sizeof st) == 0);
}
static void stereo(void) {
    SautiAacScalableConfig cfg;
    SautiAacScalableState st;
    SautiAacLcSynthesis lc[2];
    Bits sc = {0}, raw[2] = {0};
    float got[2048], want[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 19;
    window_bits(&sc, 0, 1, 0);
    put(&sc, 2, 0);
    scalable_channel_head(&sc, 0);
    scalable_channel_head(&sc, 0);
    scalable_body(&sc, 0, 1, 100);
    scalable_body(&sc, 0, 1, 90);
    lc_mono(&raw[0], 0, 1, 0, 1, 0, 100);
    lc_mono(&raw[1], 0, 1, 0, 1, 0, 90);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_lc_synthesis_init(&lc[0], 0));
    assert(sauti_aac_lc_synthesis_init(&lc[1], 0));
    lc_decode(&raw[0], &lc[0], want);
    lc_decode(&raw[1], &lc[1], want + 1024);
    assert(sauti_aac_scalable_decode(&st, sc.bytes, nbytes(&sc), &cfg, got, &why) == 1);
    assert(memcmp(got, want, 1024u * sizeof(float)) == 0);
    assert(memcmp(got + 1024, want + 1024, 1024u * sizeof(float)) == 0);
    assert(memcmp(got, got + 1024, 1024u * sizeof(float)) != 0);
    assert(any_nonzero(got, 1024));
}
static void section_bits(Bits *b, unsigned sequence, unsigned bands) {
    put(b, 4, 1);
    put(b, sequence == 2u ? 3u : 5u, bands);
}
static void scalable_pair(Bits *b, unsigned sequence, unsigned max_sfb, unsigned grouping,
                          unsigned ms, uint32_t ms_bits, unsigned ms_n,
                          unsigned groups, unsigned quads_per_group, int tns) {
    const unsigned bands = groups * max_sfb;
    const unsigned quads = groups * quads_per_group;
    window_bits(b, sequence, max_sfb, grouping);
    put(b, 2, ms);
    for (unsigned i = 0; i < ms_n; i++) put(b, 1, (ms_bits >> (ms_n - 1u - i)) & 1u);
    scalable_channel_head(b, tns);
    scalable_channel_head(b, tns);
    for (unsigned ch = 0; ch < 2u; ch++) {
        put(b, 8, ch == 0u ? 100u : 70u);
        for (unsigned g = 0; g < groups; g++) section_bits(b, sequence, max_sfb);
        for (unsigned i = 0; i < bands; i++) codeword(b, 0, 60);
        for (unsigned i = 0; i < quads; i++) codeword(b, 1, 0);
    }
}
static void cpe_pair(Bits *b, unsigned sequence, unsigned max_sfb, unsigned grouping,
                     unsigned ms, uint32_t ms_bits, unsigned ms_n,
                     unsigned groups, unsigned quads_per_group, int tns) {
    const unsigned bands = groups * max_sfb;
    const unsigned quads = groups * quads_per_group;
    put(b, 3, 1);
    put(b, 4, 0);
    put(b, 1, 1);
    window_bits(b, sequence, max_sfb, grouping);
    if (sequence != 2u) put(b, 1, 0);
    put(b, 2, ms);
    for (unsigned i = 0; i < ms_n; i++) put(b, 1, (ms_bits >> (ms_n - 1u - i)) & 1u);
    for (unsigned ch = 0; ch < 2u; ch++) {
        put(b, 8, ch == 0u ? 100u : 70u);
        for (unsigned g = 0; g < groups; g++) section_bits(b, sequence, max_sfb);
        for (unsigned i = 0; i < bands; i++) codeword(b, 0, 60);
        put(b, 1, 0);
        put(b, 1, tns ? 1u : 0u);
        if (tns) {
            put(b, 2, 1);
            put(b, 1, 1);
            put(b, 6, 1);
            put(b, 5, 0);
        }
        put(b, 1, 0);
        for (unsigned i = 0; i < quads; i++) codeword(b, 1, 0);
    }
}
static void expect_ms(unsigned sequence, unsigned max_sfb, unsigned grouping,
                      unsigned ms, uint32_t ms_bits, unsigned ms_n,
                      unsigned groups, unsigned quads_per_group, int tns, unsigned frames) {
    Bits sc = {0}, raw = {0}, plain_bits = {0};
    SautiAacScalableConfig cfg;
    SautiAacScalableState st;
    SautiAacLcSynthesis lc[2];
    float got[2048], want[2048], plain[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 0;
    scalable_pair(&sc, sequence, max_sfb, grouping, ms, ms_bits, ms_n, groups, quads_per_group, tns);
    cpe_pair(&raw, sequence, max_sfb, grouping, ms, ms_bits, ms_n, groups, quads_per_group, tns);
    scalable_pair(&plain_bits, sequence, max_sfb, grouping, 0, 0, 0, groups, quads_per_group, tns);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_lc_synthesis_init(&lc[0], 0));
    assert(sauti_aac_lc_synthesis_init(&lc[1], 0));
    for (unsigned frame = 0; frame < frames; frame++) {
        SautiAacCpeData parsed;
        SautiAacReason reason = SAUTI_AAC_REASON_OK;
        float interleaved[2048];
        size_t pos = 0;
        assert(sauti_aac_lc_cpe_parse(raw.bytes, nbytes(&raw), &pos, 4, &parsed, &reason) == 1);
        assert(sauti_aac_lc_cpe_synthesize(&parsed, 4, lc, interleaved, &reason) == 1);
        for (unsigned i = 0; i < 1024u; i++) {
            want[i] = interleaved[2u * i];
            want[1024u + i] = interleaved[2u * i + 1u];
        }
        assert(sauti_aac_scalable_decode(&st, sc.bytes, nbytes(&sc), &cfg, got, &why) == 1);
        assert(why == SAUTI_AAC_SCALABLE_OK);
        assert(memcmp(got, want, sizeof got) == 0);
        assert(any_nonzero(got, 2048));
    }
    {
        SautiAacScalableState alone;
        assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&alone, plain_bits.bytes, nbytes(&plain_bits), &cfg, plain, &why) == 1);
        assert(memcmp(got, plain, sizeof got) != 0);
    }
}
static void mid_side(void) {
    SautiAacScalableConfig cfg;
    SautiAacScalableState st, saved;
    Bits cut = {0};
    float pcm[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    expect_ms(0, 1, 0, 2, 0, 0, 1, 1, 0, 2);
    expect_ms(0, 1, 0, 2, 0, 0, 1, 1, 1, 1);
    expect_ms(0, 2, 0, 1, 0x2u, 2, 1, 2, 0, 1);
    expect_ms(0, 2, 0, 1, 0x3u, 2, 1, 2, 0, 1);
    expect_ms(2, 1, 0x7fu, 2, 0, 0, 1, 8, 0, 1);
    expect_ms(2, 1, 0x77u, 1, 0x2u, 2, 2, 4, 0, 1);
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 0;
    window_bits(&cut, 0, 2, 0);
    put(&cut, 2, 1);
    put(&cut, 1, 1);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    saved = st;
    fill18(pcm, 2048);
    assert(sauti_aac_scalable_decode(&st, cut.bytes, nbytes(&cut), &cfg, pcm, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(pcm, 2048));
}
static void extension_body(Bits *b, unsigned sequence, unsigned max_sfb, unsigned gain, unsigned quads) {
    put(b, sequence == 2u ? 4u : 6u, max_sfb);
    scalable_body(b, sequence, quads, gain);
}
static void high_band(Bits *b, unsigned sequence, unsigned gain, int extension) {
    unsigned width = sequence == 2u ? 3u : 5u;
    unsigned quads = sequence == 2u ? 8u : 1u;
    if (extension) put(b, sequence == 2u ? 4u : 6u, 2);
    else {
        window_bits(b, sequence, 2, sequence == 2u ? 0x7fu : 0u);
        scalable_channel_head(b, 0);
    }
    put(b, 8, gain);
    put(b, 4, 0);
    put(b, width, 1);
    put(b, 4, 1);
    put(b, width, 1);
    codeword(b, 0, 60);
    for (unsigned i = 0; i < quads; i++) codeword(b, 1, 0);
}
static void mono_layers(void) {
    SautiAacScalableConfig cfg;
    SautiAacScalableState st, alone, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits low = {0}, high = {0}, ext = {0}, zero = {0}, low_ext = {0}, zero_ext = {0}, many[8], pns = {0};
    const uint8_t *au[8];
    size_t len[8];
    float got[1024], pair[1024], low_pcm[1024], high_pcm[1024], sum[1024], sentinel[1024];
    cfg.rate_index = 4;
    cfg.channels = 1;
    cfg.bits = 0;
    window_bits(&low, 0, 1, 0);
    scalable_channel_head(&low, 0);
    scalable_body(&low, 0, 1, 100);
    high_band(&high, 0, 80, 0);
    high_band(&ext, 0, 80, 1);
    window_bits(&zero, 0, 0, 0);
    scalable_channel_head(&zero, 0);
    scalable_body(&zero, 0, 0, 0);
    extension_body(&low_ext, 0, 1, 100, 1);
    put(&zero_ext, 6, 0);
    scalable_body(&zero_ext, 0, 0, 0);
    au[0] = low.bytes;
    au[1] = ext.bytes;
    len[0] = nbytes(&low);
    len[1] = nbytes(&ext);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&alone, 1, 4, 0));
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
    assert(sauti_aac_scalable_decode(&alone, low.bytes, len[0], &cfg, low_pcm, &why) == 1);
    assert(sauti_aac_scalable_init(&alone, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&alone, high.bytes, nbytes(&high), &cfg, high_pcm, &why) == 1);
    for (unsigned i = 0; i < 1024u; i++) sum[i] = low_pcm[i] + high_pcm[i];
    memcpy(pair, got, sizeof pair);
    assert(memcmp(got, low_pcm, sizeof got) != 0);
    assert(memcmp(got, high_pcm, sizeof got) != 0);
    assert(near_pcm(got, sum, 1024));
    /* A silent extension leaves the base, including the second frame's overlap. */
    {
        Bits silent_ext = {0};
        float one[1024], two[1024];
        put(&silent_ext, 6, 0);
        scalable_body(&silent_ext, 0, 0, 0);
        au[1] = silent_ext.bytes;
        len[1] = nbytes(&silent_ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&alone, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, two, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, low.bytes, len[0], &cfg, one, &why) == 1);
            assert(memcmp(one, two, sizeof one) == 0);
            assert(any_nonzero(two, 1024));
        }
    }
    /* Three mono layers: the third is silent, so the sum stays the two-layer sum. */
    {
        Bits silent_ext = {0};
        float three[1024];
        put(&silent_ext, 6, 0);
        scalable_body(&silent_ext, 0, 0, 0);
        au[0] = low.bytes;
        au[1] = ext.bytes;
        au[2] = silent_ext.bytes;
        len[0] = nbytes(&low);
        len[1] = nbytes(&ext);
        len[2] = nbytes(&silent_ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 3, &cfg, three, &why) == 1);
        assert(memcmp(three, pair, sizeof three) == 0);
    }
    /* Eight silent layers stay zero. Eight copies of one tone equal eight times that tone. */
    many[0] = zero;
    au[0] = many[0].bytes;
    len[0] = nbytes(&many[0]);
    for (unsigned i = 1; i < 8u; i++) {
        many[i] = zero_ext;
        au[i] = many[i].bytes;
        len[i] = nbytes(&many[i]);
    }
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 8, &cfg, got, &why) == 1);
    for (unsigned i = 0; i < 1024u; i++) assert(got[i] == 0.0f);
    many[0] = low;
    au[0] = many[0].bytes;
    len[0] = nbytes(&many[0]);
    for (unsigned i = 1; i < 8u; i++) {
        many[i] = low_ext;
        au[i] = many[i].bytes;
        len[i] = nbytes(&many[i]);
    }
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 8, &cfg, got, &why) == 1);
    for (unsigned i = 0; i < 1024u; i++) sum[i] = low_pcm[i] * 8.0f;
    assert(near_pcm(got, sum, 1024));
    /* Short windows, two gains, two frames. The filterbank is linear, so the sum of the two mono frames is the combination. */
    {
        Bits a = {0}, b = {0}, bext = {0};
        SautiAacScalableState sb;
        float fa[1024], fb[1024], combo[1024], want[1024];
        window_bits(&a, 2, 1, 0x7f);
        scalable_channel_head(&a, 0);
        scalable_body(&a, 2, 8, 100);
        window_bits(&b, 2, 1, 0x7f);
        scalable_channel_head(&b, 0);
        scalable_body(&b, 2, 8, 70);
        extension_body(&bext, 2, 1, 70, 8);
        au[0] = a.bytes;
        au[1] = bext.bytes;
        len[0] = nbytes(&a);
        len[1] = nbytes(&bext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&alone, 1, 4, 0));
        assert(sauti_aac_scalable_init(&sb, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, combo, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, a.bytes, len[0], &cfg, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&sb, b.bytes, nbytes(&b), &cfg, fb, &why) == 1);
            for (unsigned i = 0; i < 1024u; i++) want[i] = fa[i] + fb[i];
            assert(near_pcm(combo, want, 1024));
            assert(any_nonzero(combo, 1024));
        }
    }
    /* A cut main header is truncated. A one-byte extension holds max_sfb and then
     * runs out inside the channel, which is the same refusal as a cut channel body. */
    au[0] = low.bytes;
    au[1] = ext.bytes;
    len[0] = 1;
    len[1] = nbytes(&ext);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    saved = st;
    fill18(sentinel, 1024);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    au[0] = low.bytes;
    au[1] = low.bytes;
    len[0] = nbytes(&low);
    len[1] = 1;
    fill18(sentinel, 1024);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_BAD);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    /* PNS in the extension is not a legal sum (table 4.5.2.2.7, no tool then PNS). */
    pns = (Bits){0};
    put(&pns, 6, 1);
    put(&pns, 8, 100);
    put(&pns, 4, 13);
    put(&pns, 5, 1);
    put(&pns, 9, 256);
    au[1] = pns.bytes;
    len[1] = nbytes(&pns);
    fill18(sentinel, 1024);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == -1);
    assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 0, &cfg, sentinel, &why) == 0);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 9, &cfg, sentinel, &why) == 0);
}
static void add_pcm(float *dst, const float *a, const float *b, unsigned n) {
    for (unsigned i = 0; i < n; i++) dst[i] = a[i] + b[i];
}
static void split_body(Bits *b, unsigned gain) {
    put(b, 8, gain);
    put(b, 4, 0);
    put(b, 5, 1);
    put(b, 4, 1);
    put(b, 5, 1);
    codeword(b, 0, 60);
    codeword(b, 1, 0);
}
/* AAC-Only-S. Spectra add first. One mid/side then uses the cumulative mask.
 * Table 4.54 transmits bits only from the previous stereo layer's max_sfb. */
static void stereo_layers(void) {
    SautiAacScalableConfig cfg;
    SautiAacScalableState st, left, right, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits base = {0}, ext = {0};
    const uint8_t *au[8];
    size_t len[8];
    float got[2048], one[2048], sum[2048], sentinel[2048];
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 0;
    /* Same max_sfb. Mask 2 on the extension covers no new band, so the base
     * mask stands. Identical coefficients make the sum twice the base, and
     * the channels stay equal. */
    window_bits(&base, 0, 1, 0);
    put(&base, 2, 0);
    scalable_channel_head(&base, 0);
    scalable_channel_head(&base, 0);
    scalable_body(&base, 0, 1, 100);
    scalable_body(&base, 0, 1, 100);
    put(&ext, 6, 1);
    put(&ext, 2, 2);
    scalable_body(&ext, 0, 1, 100);
    scalable_body(&ext, 0, 1, 100);
    au[0] = base.bytes;
    au[1] = ext.bytes;
    len[0] = nbytes(&base);
    len[1] = nbytes(&ext);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_scalable_init(&left, 2, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&left, base.bytes, len[0], &cfg, one, &why) == 1);
        for (unsigned i = 0; i < 2048u; i++) sum[i] = one[i] * 2.0f;
        assert(near_pcm(got, sum, 2048));
        assert(memcmp(got, got + 1024, 1024u * sizeof(float)) == 0);
        assert(any_nonzero(got, 2048));
    }
    /* max_sfb 2 and mask 2 mark only the new band. Band 0 stays independent. */
    {
        Bits hi = {0}, hi_main = {0};
        float fa[2048], fb[2048], want[2048];
        put(&hi, 6, 2);
        put(&hi, 2, 2);
        split_body(&hi, 80);
        split_body(&hi, 80);
        window_bits(&hi_main, 0, 2, 0);
        put(&hi_main, 2, 1);
        put(&hi_main, 1, 0);
        put(&hi_main, 1, 1);
        scalable_channel_head(&hi_main, 0);
        scalable_channel_head(&hi_main, 0);
        split_body(&hi_main, 80);
        split_body(&hi_main, 80);
        au[0] = base.bytes;
        au[1] = hi.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&hi);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&left, 2, 4, 0));
        assert(sauti_aac_scalable_init(&right, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&left, base.bytes, len[0], &cfg, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&right, hi_main.bytes, nbytes(&hi_main), &cfg, fb, &why) == 1);
            add_pcm(want, fa, fb, 2048);
            assert(near_pcm(got, want, 2048));
            assert(memcmp(got, got + 1024, 1024u * sizeof(float)) != 0);
        }
        /* Mask 1 transmits that single new band. One extra bit would desynchronise the body. */
        {
            Bits bit = {0};
            float mask2[2048], again[2048];
            put(&bit, 6, 2);
            put(&bit, 2, 1);
            put(&bit, 1, 1);
            split_body(&bit, 80);
            split_body(&bit, 80);
            au[1] = hi.bytes;
            len[1] = nbytes(&hi);
            assert(sauti_aac_scalable_init(&st, 2, 4, 0));
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, mask2, &why) == 1);
            au[1] = bit.bytes;
            len[1] = nbytes(&bit);
            assert(sauti_aac_scalable_init(&st, 2, 4, 0));
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, again, &why) == 1);
            assert(near_pcm(again, mask2, 2048));
        }
    }
    /* A silent extension, including one with TNS on the main layer, keeps the one-layer PCM. */
    {
        Bits tone = {0}, silent = {0};
        put(&silent, 6, 0);
        put(&silent, 2, 0);
        scalable_body(&silent, 0, 0, 0);
        scalable_body(&silent, 0, 0, 0);
        window_bits(&tone, 0, 1, 0);
        put(&tone, 2, 0);
        scalable_channel_head(&tone, 1);
        scalable_channel_head(&tone, 1);
        scalable_body(&tone, 0, 1, 100);
        scalable_body(&tone, 0, 1, 70);
        au[0] = tone.bytes;
        au[1] = silent.bytes;
        len[0] = nbytes(&tone);
        len[1] = nbytes(&silent);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&left, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&left, tone.bytes, len[0], &cfg, one, &why) == 1);
            assert(memcmp(got, one, sizeof got) == 0);
            assert(any_nonzero(got, 2048));
        }
    }
    /* Eight copies of one independent stereo tone. */
    {
        Bits many[8];
        memset(many, 0, sizeof many);
        many[0] = base;
        au[0] = many[0].bytes;
        len[0] = nbytes(&many[0]);
        for (unsigned i = 1; i < 8u; i++) {
            put(&many[i], 6, 1);
            put(&many[i], 2, 0);
            scalable_body(&many[i], 0, 1, 100);
            scalable_body(&many[i], 0, 1, 100);
            au[i] = many[i].bytes;
            len[i] = nbytes(&many[i]);
        }
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 8, &cfg, got, &why) == 1);
    }
    assert(sauti_aac_scalable_init(&left, 2, 4, 0));
    assert(sauti_aac_scalable_decode(&left, base.bytes, nbytes(&base), &cfg, one, &why) == 1);
    for (unsigned i = 0; i < 2048u; i++) sum[i] = one[i] * 8.0f;
    assert(near_pcm(got, sum, 2048));
    /* Short windows, two gains, mask 0, two frames. */
    {
        Bits a = {0}, b = {0}, bext = {0};
        float fa[2048], fb[2048], combo[2048], want[2048];
        window_bits(&a, 2, 1, 0x7f);
        put(&a, 2, 0);
        scalable_channel_head(&a, 0);
        scalable_channel_head(&a, 0);
        scalable_body(&a, 2, 8, 100);
        scalable_body(&a, 2, 8, 100);
        window_bits(&b, 2, 1, 0x7f);
        put(&b, 2, 0);
        scalable_channel_head(&b, 0);
        scalable_channel_head(&b, 0);
        scalable_body(&b, 2, 8, 70);
        scalable_body(&b, 2, 8, 70);
        put(&bext, 4, 1);
        put(&bext, 2, 0);
        scalable_body(&bext, 2, 8, 70);
        scalable_body(&bext, 2, 8, 70);
        au[0] = a.bytes;
        au[1] = bext.bytes;
        len[0] = nbytes(&a);
        len[1] = nbytes(&bext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&left, 2, 4, 0));
        assert(sauti_aac_scalable_init(&right, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, combo, &why) == 1);
            assert(sauti_aac_scalable_decode(&left, a.bytes, len[0], &cfg, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&right, b.bytes, nbytes(&b), &cfg, fb, &why) == 1);
            add_pcm(want, fa, fb, 2048);
            assert(near_pcm(combo, want, 2048));
            assert(any_nonzero(combo, 2048));
        }
    }
    /* A cut main header is truncated. One extension byte holds max_sfb and the
     * mask, then runs out in the channel body. */
    au[0] = base.bytes;
    au[1] = ext.bytes;
    len[0] = 1;
    len[1] = nbytes(&ext);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    saved = st;
    fill18(sentinel, 2048);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    au[0] = base.bytes;
    len[0] = nbytes(&base);
    len[1] = 1;
    fill18(sentinel, 2048);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_BAD);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    {
        Bits bad = {0};
        put(&bad, 6, 0);
        put(&bad, 2, 3);
        au[1] = bad.bytes;
        len[1] = nbytes(&bad);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_BAD);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
    /* PNS on a stereo extension is not a legal sum. */
    {
        Bits pns = {0};
        put(&pns, 6, 1);
        put(&pns, 2, 0);
        put(&pns, 8, 100);
        put(&pns, 4, 13);
        put(&pns, 5, 1);
        put(&pns, 9, 256);
        au[1] = pns.bytes;
        len[1] = nbytes(&pns);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
}
static void add_mono(float *dst, const float *stereo, const float *mono, float gain) {
    for (unsigned i = 0; i < 1024u; i++) {
        dst[i] = stereo[i] + gain * mono[i];
        dst[1024u + i] = stereo[1024u + i] + gain * mono[i];
    }
}
/* AAC-Only-M/S. diff_control_lr == 0 adds 2*M. An M/S band adds M into the mid. */
static void fss_layers(void) {
    SautiAacScalableConfig cfg, mono_cfg;
    SautiAacScalableState st, alone, side, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits base = {0}, add = {0}, keep = {0}, ms = {0}, as_main = {0}, as_ms = {0};
    const uint8_t *au[8];
    size_t len[8];
    float got[2048], one[2048], mono[1024], want[2048], sentinel[2048];
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 0;
    mono_cfg.rate_index = 4;
    mono_cfg.channels = 1;
    mono_cfg.bits = 0;
    window_bits(&base, 0, 1, 0);
    scalable_channel_head(&base, 0);
    scalable_body(&base, 0, 1, 100);
    /* Mask 0, one new band. Left bit 0 adds 2*M. Right bit 1 leaves R. */
    put(&add, 6, 1);
    put(&add, 2, 0);
    put(&add, 1, 0);
    put(&add, 1, 0);
    put(&add, 1, 0);
    put(&add, 1, 1);
    scalable_body(&add, 0, 1, 100);
    scalable_body(&add, 0, 1, 100);
    put(&keep, 6, 1);
    put(&keep, 2, 0);
    put(&keep, 1, 0);
    put(&keep, 1, 0);
    put(&keep, 1, 1);
    put(&keep, 1, 1);
    scalable_body(&keep, 0, 1, 100);
    scalable_body(&keep, 0, 1, 100);
    put(&ms, 6, 1);
    put(&ms, 2, 2);
    put(&ms, 1, 0);
    put(&ms, 1, 0);
    scalable_body(&ms, 0, 1, 100);
    scalable_body(&ms, 0, 1, 70);
    window_bits(&as_main, 0, 1, 0);
    put(&as_main, 2, 0);
    scalable_channel_head(&as_main, 0);
    scalable_channel_head(&as_main, 0);
    scalable_body(&as_main, 0, 1, 100);
    scalable_body(&as_main, 0, 1, 100);
    window_bits(&as_ms, 0, 1, 0);
    put(&as_ms, 2, 2);
    scalable_channel_head(&as_ms, 0);
    scalable_channel_head(&as_ms, 0);
    scalable_body(&as_ms, 0, 1, 100);
    scalable_body(&as_ms, 0, 1, 70);
    au[0] = base.bytes;
    au[1] = add.bytes;
    len[0] = nbytes(&base);
    len[1] = nbytes(&add);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
    assert(sauti_aac_scalable_init(&side, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &cfg, one, &why) == 1);
        assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono_cfg, mono, &why) == 1);
        add_mono(want, one, mono, 2.0f);
        want[1024] = one[1024];
        for (unsigned i = 0; i < 1024u; i++) want[1024u + i] = one[1024u + i];
        assert(near_pcm(got, want, 2048));
        assert(memcmp(got, got + 1024, 1024u * sizeof(float)) != 0);
        assert(any_nonzero(got, 2048));
    }
    /* Both bits 1: the mono spectrum is not added, so the PCM matches the stereo layer alone. */
    au[1] = keep.bytes;
    len[1] = nbytes(&keep);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &cfg, one, &why) == 1);
        assert(memcmp(got, one, sizeof got) == 0);
    }
    /* Mask 2 marks the only band, so no diff bit is read. M is added into the mid. */
    au[1] = ms.bytes;
    len[1] = nbytes(&ms);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
    assert(sauti_aac_scalable_init(&side, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&alone, as_ms.bytes, nbytes(&as_ms), &cfg, one, &why) == 1);
        assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono_cfg, mono, &why) == 1);
        add_mono(want, one, mono, 1.0f);
        assert(near_pcm(got, want, 2048));
        assert(memcmp(got, got + 1024, 1024u * sizeof(float)) != 0);
    }
    /* Short windows. Every diff bit is 0, so each window adds 2*M in band 0. */
    {
        Bits a = {0}, b = {0}, main = {0};
        float fa[2048], fm[1024];
        window_bits(&a, 2, 1, 0x7f);
        scalable_channel_head(&a, 0);
        scalable_body(&a, 2, 8, 100);
        put(&b, 4, 1);
        put(&b, 2, 0);
        put(&b, 1, 0);
        put(&b, 1, 0);
        for (unsigned i = 0; i < 16u; i++) put(&b, 1, 0);
        scalable_body(&b, 2, 8, 70);
        scalable_body(&b, 2, 8, 70);
        window_bits(&main, 2, 1, 0x7f);
        put(&main, 2, 0);
        scalable_channel_head(&main, 0);
        scalable_channel_head(&main, 0);
        scalable_body(&main, 2, 8, 70);
        scalable_body(&main, 2, 8, 70);
        au[0] = a.bytes;
        au[1] = b.bytes;
        len[0] = nbytes(&a);
        len[1] = nbytes(&b);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, main.bytes, nbytes(&main), &cfg, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, a.bytes, len[0], &mono_cfg, fm, &why) == 1);
            add_mono(want, fa, fm, 2.0f);
            assert(near_pcm(got, want, 2048));
            assert(any_nonzero(got, 2048));
        }
    }
    au[0] = base.bytes;
    au[1] = add.bytes;
    len[0] = nbytes(&base);
    len[1] = 1;
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    saved = st;
    fill18(sentinel, 2048);
    assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    {
        Bits tns = {0};
        put(&tns, 6, 1);
        put(&tns, 2, 0);
        put(&tns, 1, 1);
        put(&tns, 2, 1);
        au[1] = tns.bytes;
        len[1] = nbytes(&tns);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
    {
        Bits pns = {0};
        put(&pns, 6, 1);
        put(&pns, 2, 0);
        put(&pns, 1, 0);
        put(&pns, 1, 0);
        put(&pns, 1, 1);
        put(&pns, 1, 1);
        put(&pns, 8, 100);
        put(&pns, 4, 13);
        put(&pns, 5, 1);
        put(&pns, 9, 256);
        au[1] = pns.bytes;
        len[1] = nbytes(&pns);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, sentinel, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
    fill18(sentinel, 2048);
    assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 0, &cfg, sentinel, &why) == 0);
    assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 2, &cfg, sentinel, &why) == 0);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
}
/* Table 4.104. Diff bits stay 1, so the mono spectrum is not added and the
 * PCM is the stereo layer after serial TNS. A length of 49 reaches band 0. */
static void fss_tns(void) {
    SautiAacScalableConfig cfg;
    SautiAacScalableState st, alone, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[2];
    size_t len[2];
    float got[2048], one[2048], plain[2048], sentinel[2048];
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 0;
    /* Mono filter on both outputs. */
    {
        Bits base = {0}, ext = {0}, ref = {0}, bare = {0};
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 1, 49, 2);
        scalable_body(&base, 0, 1, 100);
        put(&ext, 6, 1);
        put(&ext, 2, 0);
        put(&ext, 1, 0);
        put(&ext, 1, 0);
        put(&ext, 1, 1);
        put(&ext, 1, 1);
        scalable_body(&ext, 0, 1, 100);
        scalable_body(&ext, 0, 1, 100);
        window_bits(&ref, 0, 1, 0);
        put(&ref, 2, 0);
        head_tns(&ref, 1, 49, 2);
        head_tns(&ref, 1, 49, 2);
        scalable_body(&ref, 0, 1, 100);
        scalable_body(&ref, 0, 1, 100);
        window_bits(&bare, 0, 1, 0);
        put(&bare, 2, 0);
        scalable_channel_head(&bare, 0);
        scalable_channel_head(&bare, 0);
        scalable_body(&bare, 0, 1, 100);
        scalable_body(&bare, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, ref.bytes, nbytes(&ref), &cfg, one, &why) == 1);
            assert(memcmp(got, one, sizeof got) == 0);
            assert(any_nonzero(got, 2048));
        }
        assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&alone, bare.bytes, nbytes(&bare), &cfg, plain, &why) == 1);
        assert(memcmp(got, plain, sizeof got) != 0);
    }
    /* Channel filters only. Left and right use different coefficients. */
    {
        Bits base = {0}, ext = {0}, ref = {0};
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 0, 0, 0);
        scalable_body(&base, 0, 1, 100);
        put(&ext, 6, 1);
        put(&ext, 2, 0);
        put(&ext, 1, 1);
        tns_long(&ext, 49, 2);
        put(&ext, 1, 1);
        tns_long(&ext, 49, 1);
        put(&ext, 1, 1);
        put(&ext, 1, 1);
        scalable_body(&ext, 0, 1, 100);
        scalable_body(&ext, 0, 1, 100);
        window_bits(&ref, 0, 1, 0);
        put(&ref, 2, 0);
        head_tns(&ref, 1, 49, 2);
        head_tns(&ref, 1, 49, 1);
        scalable_body(&ref, 0, 1, 100);
        scalable_body(&ref, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, ref.bytes, nbytes(&ref), &cfg, one, &why) == 1);
            assert(memcmp(got, one, sizeof got) == 0);
        }
        assert(memcmp(got, got + 1024, 1024u * sizeof(float)) != 0);
    }
    /* Left filter reaches band 0, so M is skipped there. Right length 1
     * stays above the mono band, so the right channel keeps M. */
    {
        Bits base = {0}, ext = {0}, ref = {0};
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 1, 49, 2);
        scalable_body(&base, 0, 1, 100);
        put(&ext, 6, 1);
        put(&ext, 2, 0);
        put(&ext, 1, 1);
        tns_long(&ext, 49, 1);
        put(&ext, 1, 1);
        tns_long(&ext, 1, 3);
        put(&ext, 1, 1);
        put(&ext, 1, 1);
        scalable_body(&ext, 0, 1, 100);
        scalable_body(&ext, 0, 1, 100);
        window_bits(&ref, 0, 1, 0);
        put(&ref, 2, 0);
        head_tns(&ref, 1, 49, 1);
        head_tns(&ref, 1, 49, 2);
        scalable_body(&ref, 0, 1, 100);
        scalable_body(&ref, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, ref.bytes, nbytes(&ref), &cfg, one, &why) == 1);
            assert(memcmp(got, one, sizeof got) == 0);
        }
    }
    {
        Bits cut = {0};
        window_bits(&cut, 0, 1, 0);
        put(&cut, 1, 1);
        put(&cut, 2, 1);
        au[0] = cut.bytes;
        au[1] = cut.bytes;
        len[0] = nbytes(&cut);
        len[1] = nbytes(&cut);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        saved = st;
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
        Bits ltp = {0};
        window_bits(&ltp, 0, 1, 0);
        put(&ltp, 1, 0);
        put(&ltp, 1, 1);
        au[0] = ltp.bytes;
        len[0] = nbytes(&ltp);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, sentinel, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
}
int main(void) {
    asc_cases();
    match_mono(0, 0, 1, 0, 2);
    match_mono(0, 0, 1, 1, 1);
    match_mono(0, 0, 0, 0, 1);
    match_mono(2, 0x7fu, 8, 0, 2);
    rejects();
    extensions();
    stereo();
    mid_side();
    mono_layers();
    stereo_layers();
    fss_layers();
    fss_tns();
    printf("PASS aac scalable one layer\n");
    return 0;
}
