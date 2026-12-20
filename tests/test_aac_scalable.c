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
    /* Stereo still decodes as one layer, and a second stereo layer stays out. */
    {
        SautiAacScalableState stereo_st;
        Bits stereo = {0};
        float pcm[2048];
        const uint8_t *pair[2];
        size_t pair_len[2];
        cfg.channels = 2;
        window_bits(&stereo, 0, 0, 0);
        put(&stereo, 2, 0);
        scalable_channel_head(&stereo, 0);
        scalable_channel_head(&stereo, 0);
        scalable_body(&stereo, 0, 0, 0);
        scalable_body(&stereo, 0, 0, 0);
        assert(sauti_aac_scalable_init(&stereo_st, 2, 4, 0));
        pair[0] = stereo.bytes;
        pair[1] = stereo.bytes;
        pair_len[0] = nbytes(&stereo);
        pair_len[1] = nbytes(&stereo);
        fill18(pcm, 2048);
        saved = stereo_st;
        assert(sauti_aac_scalable_decode_layers(&stereo_st, pair, pair_len, 2, &cfg, pcm, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&stereo_st, &saved, sizeof stereo_st) == 0 && all18(pcm, 2048));
        assert(sauti_aac_scalable_decode_layers(&stereo_st, pair, pair_len, 1, &cfg, pcm, &why) == 1);
    }
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 0, &cfg, sentinel, &why) == 0);
    assert(sauti_aac_scalable_decode_layers(&st, au, len, 9, &cfg, sentinel, &why) == 0);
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
    printf("PASS aac scalable one layer\n");
    return 0;
}
