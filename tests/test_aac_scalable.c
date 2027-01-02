#include "sauti_aac_cpe.h"
#include "sauti_aac_dequant.h"
#include "sauti_aac_layout.h"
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
/* Long-window TNS and LTP for max_sfb 1. The used bit stays set. */
static void head_tns_ltp(Bits *b, unsigned length, unsigned tcoef, unsigned lag, unsigned lcoef) {
    put(b, 1, 1);
    tns_long(b, length, tcoef);
    put(b, 1, 1);
    put(b, 11, lag);
    put(b, 3, lcoef);
    put(b, 1, 1);
}
/* Long-window ltp_data for max_sfb 1: lag, coefficient index, one used bit. */
static void head_ltp(Bits *b, unsigned lag, unsigned coef) {
    put(b, 1, 0);
    put(b, 1, 1);
    put(b, 11, lag);
    put(b, 3, coef);
    put(b, 1, 1);
}
/* One stereo channel header: tns off, then ltp_data_present and the long payload. */
static void head_channel(Bits *b, int ltp, unsigned lag, unsigned coef) {
    put(b, 1, 0);
    put(b, 1, ltp ? 1u : 0u);
    if (!ltp) return;
    put(b, 11, lag);
    put(b, 3, coef);
    put(b, 1, 1);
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
static void explicit_rate_cases(void) {
    static const unsigned hz[] = {96000,88200,64000,48000,44100,32000,24000,
                                  22050,16000,12000,11025,8000,7350,44101};
    for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; ++i) {
        for (unsigned short_frame = 0; short_frame <= 1; ++short_frame) {
            Bits b = {0};
            SautiAacScalableReason why;
            SautiAacScalableConfig cfg = {99, 0, 0, 0};
            put(&b, 5, 6);
            put(&b, 4, 15);
            put(&b, 24, hz[i]);
            put(&b, 4, 1);
            put(&b, 1, short_frame);
            put(&b, 5, 0);
            for (size_t n = 1; n <= 4; ++n) {
                assert(!sauti_aac_scalable_asc_parse(b.bytes, n, &cfg, &why));
                assert(why == SAUTI_AAC_SCALABLE_TRUNCATED && cfg.rate_index == 99);
            }
            int rc = sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why);
            if (i == 13) {
                assert(rc == -1 && why == SAUTI_AAC_SCALABLE_UNSUPPORTED && cfg.rate_index == 99);
                continue;
            }
            assert(rc == 1 && cfg.rate_index == i && cfg.channels == 1);
            assert(cfg.bits == 43 && cfg.frame960 == short_frame);
            SautiAacScalableConfig indexed = {i, 1, short_frame, 19};
            SautiAacScalableState a, c;
            assert(sauti_aac_scalable_init(&a, 1, i, 0));
            assert(sauti_aac_scalable_init(&c, 1, i, 0));
            unsigned count = short_frame ? 960 : 1024;
            for (unsigned frame = 0; frame < 2; ++frame) {
                Bits au = {0};
                float x[1024], y[1024];
                window_bits(&au, 0, !frame, 0);
                scalable_channel_head(&au, 0);
                scalable_body(&au, 0, !frame, 100);
                assert(sauti_aac_scalable_decode(&a, au.bytes, nbytes(&au), &cfg, x, &why) == 1);
                assert(sauti_aac_scalable_decode(&c, au.bytes, nbytes(&au), &indexed, y, &why) == 1);
                assert(any_nonzero(x, count) && !memcmp(x, y, count * sizeof *x));
            }
        }
    }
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
    assert(why == SAUTI_AAC_SCALABLE_OK && cfg.rate_index == 4 && cfg.channels == 1 && cfg.bits == 19 &&
           cfg.frame960 == 0);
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
    cfg.rate_index = 99;
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED && cfg.rate_index == 99);
    memset(&b, 0, sizeof b);
    put(&b, 5, 6);
    put(&b, 4, 4);
    put(&b, 4, 1);
    put(&b, 1, 1);
    put(&b, 1, 0);
    put(&b, 1, 0);
    put(&b, 3, 0);
    assert(sauti_aac_scalable_asc_parse(b.bytes, nbytes(&b), &cfg, &why) == 1);
    assert(why == SAUTI_AAC_SCALABLE_OK && cfg.frame960 == 1 && cfg.rate_index == 4 && cfg.channels == 1 &&
           cfg.bits == 19);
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
    memset(&cfg, 0, sizeof cfg);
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
    assert(sauti_aac_scalable_decode(&st, b.bytes, nbytes(&b), &cfg, pcm, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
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
    cfg.frame960 = 0;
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
    cfg.frame960 = 0;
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
    cfg.frame960 = 0;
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
    cfg.frame960 = 0;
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
    cfg.frame960 = 0;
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
    cfg.frame960 = 0;
    mono_cfg.rate_index = 4;
    mono_cfg.channels = 1;
    mono_cfg.bits = 0;
    mono_cfg.frame960 = 0;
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
    cfg.frame960 = 0;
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
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
}
/* 4.6.7 on the mono base. Lag 1024 reads the previous frame. A zero buffer
 * makes the first frame identical to the frame without ltp_data. */
static void mono_ltp(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig pair;
    SautiAacScalableState st, other, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, plain = {0};
    float a[1024], b[1024], sentinel[1024];
    pair.rate_index = 4;
    pair.channels = 2;
    pair.bits = 0;
    pair.frame960 = 0;
    window_bits(&pred, 0, 1, 0);
    head_ltp(&pred, 1024, 0);
    scalable_body(&pred, 0, 1, 100);
    window_bits(&plain, 0, 1, 0);
    scalable_channel_head(&plain, 0);
    scalable_body(&plain, 0, 1, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) == 0);
    assert(any_nonzero(a, 1024));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) != 0);
    assert(any_nonzero(a, 1024));
    {
        Bits ext = {0};
        const uint8_t *au[2];
        size_t len[2];
        float one[1024], two[1024];
        put(&ext, 6, 0);
        scalable_body(&ext, 0, 0, 0);
        au[0] = pred.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&pred);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, two, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, pred.bytes, len[0], &cfg, one, &why) == 1);
            assert(memcmp(one, two, sizeof one) == 0);
        }
    }
    {
        Bits ext = {0}, high = {0}, nopred = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[1024], base_pcm[1024], ext_pcm[1024], want[1024], bare[1024];
        SautiAacScalableState extst, bare_st;
        high_band(&ext, 0, 80, 1);
        high_band(&high, 0, 80, 0);
        window_bits(&nopred, 0, 1, 0);
        scalable_channel_head(&nopred, 0);
        scalable_body(&nopred, 0, 1, 100);
        au[0] = pred.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&pred);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_init(&extst, 1, 4, 0));
        assert(sauti_aac_scalable_init(&bare_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *bare_au[2];
            size_t bare_len[2];
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, pred.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&extst, high.bytes, nbytes(&high), &cfg, ext_pcm, &why) == 1);
            for (unsigned i = 0; i < 1024u; i++) want[i] = base_pcm[i] + ext_pcm[i];
            assert(near_pcm(got, want, 1024));
            bare_au[0] = nopred.bytes;
            bare_au[1] = ext.bytes;
            bare_len[0] = nbytes(&nopred);
            bare_len[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&bare_st, bare_au, bare_len, 2, &cfg, bare, &why) == 1);
            if (frame == 0u) assert(memcmp(got, bare, sizeof got) == 0);
            else assert(memcmp(got, bare, sizeof got) != 0);
        }
    }
    {
        Bits cut = {0};
        window_bits(&cut, 0, 1, 0);
        put(&cut, 1, 0);
        put(&cut, 1, 1);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        saved = st;
        fill18(sentinel, 1024);
        assert(sauti_aac_scalable_decode(&st, cut.bytes, nbytes(&cut), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    }
    {
        Bits sh = {0};
        window_bits(&sh, 2, 1, 0x7f);
        put(&sh, 1, 0);
        put(&sh, 1, 1);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        saved = st;
        fill18(sentinel, 1024);
        assert(sauti_aac_scalable_decode(&st, sh.bytes, nbytes(&sh), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    }
    {
        Bits wide = {0};
        window_bits(&wide, 0, 41, 0);
        put(&wide, 1, 0);
        put(&wide, 1, 1);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        saved = st;
        fill18(sentinel, 1024);
        assert(sauti_aac_scalable_decode(&st, wide.bytes, nbytes(&wide), &cfg, sentinel, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    }
    {
        Bits mono = {0}, ext = {0}, as_main = {0}, plain_m = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[2048], side[2048], mono_pcm[1024], want[2048], plain_out[2048];
        SautiAacScalableState side_st, mono_st, plain_st;
        window_bits(&mono, 0, 1, 0);
        head_ltp(&mono, 1024, 0);
        scalable_body(&mono, 0, 1, 100);
        put(&ext, 6, 1);
        put(&ext, 2, 0);
        put(&ext, 1, 0);
        put(&ext, 1, 0);
        put(&ext, 1, 0);
        put(&ext, 1, 1);
        scalable_body(&ext, 0, 1, 100);
        scalable_body(&ext, 0, 1, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 1, 100);
        scalable_body(&as_main, 0, 1, 100);
        window_bits(&plain_m, 0, 1, 0);
        scalable_channel_head(&plain_m, 0);
        scalable_body(&plain_m, 0, 1, 100);
        au[0] = mono.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&mono);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side_st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&mono_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&side_st, as_main.bytes, nbytes(&as_main), &pair, side, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono_st, mono.bytes, len[0], &cfg, mono_pcm, &why) == 1);
            add_mono(want, side, mono_pcm, 2.0f);
            for (unsigned i = 0; i < 1024u; i++) want[1024u + i] = side[1024u + i];
            assert(near_pcm(got, want, 2048));
            pau[0] = plain_m.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain_m);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_fss(&plain_st, pau, plen, 2, 1, &pair, plain_out, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_out, sizeof got) == 0);
            else assert(memcmp(got, plain_out, sizeof got) != 0);
        }
    }
}
/* 4.6.7 on one stereo layer and on the stereo stack. Mid/side of layer 0,
 * then LTP. Lag 1024 reads the previous frame. A zero buffer makes the first
 * frame identical to the frame without ltp_data. */
static void stereo_pair(Bits *b, unsigned ms, int left, int right, unsigned lag, unsigned coef,
                        unsigned gain_l, unsigned gain_r) {
    window_bits(b, 0, 1, 0);
    put(b, 2, ms);
    head_channel(b, left, lag, coef);
    head_channel(b, right, lag, coef);
    scalable_body(b, 0, 1, gain_l);
    scalable_body(b, 0, 1, gain_r);
}
static void stereo_ltp(void) {
    SautiAacScalableConfig cfg;
    SautiAacScalableState st, other, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, plain = {0};
    float a[2048], b[2048], sentinel[2048];
    cfg.rate_index = 4;
    cfg.channels = 2;
    cfg.bits = 0;
    cfg.frame960 = 0;
    stereo_pair(&pred, 0, 1, 1, 1024, 0, 100, 70);
    stereo_pair(&plain, 0, 0, 0, 0, 0, 100, 70);
    assert(sauti_aac_scalable_init(&st, 2, 4, 0));
    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) == 0);
    assert(any_nonzero(a, 2048));
    assert(memcmp(a, a + 1024, 1024u * sizeof(float)) != 0);
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) != 0);
    {
        Bits ms = {0}, ms_plain = {0};
        float c[2048], d[2048];
        SautiAacScalableState ms_st, ms_plain_st;
        stereo_pair(&ms, 2, 1, 1, 1024, 0, 100, 70);
        stereo_pair(&ms_plain, 2, 0, 0, 0, 0, 100, 70);
        assert(sauti_aac_scalable_init(&ms_st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&ms_plain_st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&ms_st, ms.bytes, nbytes(&ms), &cfg, c, &why) == 1);
        assert(sauti_aac_scalable_decode(&ms_plain_st, ms_plain.bytes, nbytes(&ms_plain), &cfg, d, &why) == 1);
        assert(memcmp(c, d, sizeof c) == 0);
        assert(sauti_aac_scalable_decode(&ms_st, ms.bytes, nbytes(&ms), &cfg, c, &why) == 1);
        assert(sauti_aac_scalable_decode(&ms_plain_st, ms_plain.bytes, nbytes(&ms_plain), &cfg, d, &why) == 1);
        assert(memcmp(c, d, sizeof c) != 0);
    }
    {
        Bits left = {0}, both_off = {0};
        float c[2048], d[2048];
        SautiAacScalableState left_st, off_st;
        stereo_pair(&left, 0, 1, 0, 1024, 0, 100, 70);
        stereo_pair(&both_off, 0, 0, 0, 0, 0, 100, 70);
        assert(sauti_aac_scalable_init(&left_st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&off_st, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&left_st, left.bytes, nbytes(&left), &cfg, c, &why) == 1);
            assert(sauti_aac_scalable_decode(&off_st, both_off.bytes, nbytes(&both_off), &cfg, d, &why) == 1);
            if (frame == 0u) assert(memcmp(c, d, sizeof c) == 0);
            else {
                assert(memcmp(c, d, 1024u * sizeof(float)) != 0);
                assert(memcmp(c + 1024, d + 1024, 1024u * sizeof(float)) == 0);
            }
        }
    }
    {
        Bits second = {0};
        float c[2048], d[2048];
        SautiAacScalableState slide, stay;
        stereo_pair(&second, 0, 1, 1, 1024, 0, 100, 70);
        assert(sauti_aac_scalable_init(&slide, 2, 4, 0));
        assert(sauti_aac_scalable_init(&stay, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&slide, plain.bytes, nbytes(&plain), &cfg, c, &why) == 1);
        assert(sauti_aac_scalable_decode(&stay, plain.bytes, nbytes(&plain), &cfg, d, &why) == 1);
        assert(sauti_aac_scalable_decode(&slide, second.bytes, nbytes(&second), &cfg, c, &why) == 1);
        assert(sauti_aac_scalable_decode(&stay, plain.bytes, nbytes(&plain), &cfg, d, &why) == 1);
        assert(memcmp(c, d, sizeof c) != 0);
    }
    {
        Bits tone = {0}, tone_off = {0};
        float c[2048], d[2048];
        SautiAacScalableState tone_st, off_st;
        window_bits(&tone, 0, 1, 0);
        put(&tone, 2, 0);
        put(&tone, 1, 1);
        tns_long(&tone, 49, 2);
        put(&tone, 1, 1);
        put(&tone, 11, 1024);
        put(&tone, 3, 0);
        put(&tone, 1, 1);
        put(&tone, 1, 1);
        tns_long(&tone, 49, 1);
        put(&tone, 1, 1);
        put(&tone, 11, 1024);
        put(&tone, 3, 0);
        put(&tone, 1, 1);
        scalable_body(&tone, 0, 1, 100);
        scalable_body(&tone, 0, 1, 70);
        window_bits(&tone_off, 0, 1, 0);
        put(&tone_off, 2, 0);
        head_tns(&tone_off, 1, 49, 2);
        head_tns(&tone_off, 1, 49, 1);
        scalable_body(&tone_off, 0, 1, 100);
        scalable_body(&tone_off, 0, 1, 70);
        assert(sauti_aac_scalable_init(&tone_st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&off_st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&tone_st, tone.bytes, nbytes(&tone), &cfg, c, &why) == 1);
        assert(sauti_aac_scalable_decode(&off_st, tone_off.bytes, nbytes(&tone_off), &cfg, d, &why) == 1);
        assert(memcmp(c, d, sizeof c) == 0);
        assert(sauti_aac_scalable_decode(&tone_st, tone.bytes, nbytes(&tone), &cfg, c, &why) == 1);
        assert(sauti_aac_scalable_decode(&off_st, tone_off.bytes, nbytes(&tone_off), &cfg, d, &why) == 1);
        assert(memcmp(c, d, sizeof c) != 0);
    }
    {
        Bits cut = {0};
        window_bits(&cut, 0, 1, 0);
        put(&cut, 2, 0);
        put(&cut, 1, 0);
        put(&cut, 1, 1);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        saved = st;
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode(&st, cut.bytes, nbytes(&cut), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
        Bits right = {0};
        window_bits(&right, 0, 1, 0);
        put(&right, 2, 0);
        head_channel(&right, 1, 1024, 0);
        put(&right, 1, 0);
        put(&right, 1, 1);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode(&st, right.bytes, nbytes(&right), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
    {
        Bits sh = {0};
        window_bits(&sh, 2, 1, 0x7f);
        put(&sh, 2, 0);
        put(&sh, 1, 0);
        put(&sh, 1, 1);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        saved = st;
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode(&st, sh.bytes, nbytes(&sh), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
    {
        Bits wide = {0};
        window_bits(&wide, 0, 41, 0);
        put(&wide, 2, 0);
        put(&wide, 1, 0);
        put(&wide, 1, 1);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        saved = st;
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode(&st, wide.bytes, nbytes(&wide), &cfg, sentinel, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
    {
        Bits ext = {0};
        const uint8_t *au[2];
        size_t len[2];
        float one[2048], two[2048];
        SautiAacScalableState stack;
        put(&ext, 6, 0);
        put(&ext, 2, 0);
        scalable_body(&ext, 0, 0, 0);
        scalable_body(&ext, 0, 0, 0);
        au[0] = pred.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&pred);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, two, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, pred.bytes, len[0], &cfg, one, &why) == 1);
            assert(memcmp(one, two, sizeof one) == 0);
        }
    }
    {
        Bits ext = {0}, as_main = {0}, base_off = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[2048], base_pcm[2048], ext_pcm[2048], want[2048], plain_got[2048];
        SautiAacScalableState stack, base_st, ext_st, plain_st;
        const unsigned masks[2] = {0u, 2u};
        for (unsigned m = 0; m < 2u; m++) {
            unsigned ms = masks[m];
            memset(&ext, 0, sizeof ext);
            memset(&as_main, 0, sizeof as_main);
            memset(&base_off, 0, sizeof base_off);
            memset(&pred, 0, sizeof pred);
            stereo_pair(&pred, ms, 1, 1, 1024, 0, 100, 70);
            stereo_pair(&base_off, ms, 0, 0, 0, 0, 100, 70);
            put(&ext, 6, 1);
            put(&ext, 2, ms);
            scalable_body(&ext, 0, 1, 80);
            scalable_body(&ext, 0, 1, 60);
            stereo_pair(&as_main, ms, 0, 0, 0, 0, 80, 60);
            au[0] = pred.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&pred);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, pred.bytes, len[0], &cfg, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, as_main.bytes, nbytes(&as_main), &cfg, ext_pcm, &why) == 1);
                add_pcm(want, base_pcm, ext_pcm, 2048);
                assert(near_pcm(got, want, 2048));
                pau[0] = base_off.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base_off);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_got, &why) == 1);
                if (frame == 0u) assert(near_pcm(got, plain_got, 2048));
                else assert(!near_pcm(got, plain_got, 2048));
            }
        }
    }
    {
        Bits cut = {0}, ext = {0};
        const uint8_t *au[2];
        size_t len[2];
        window_bits(&cut, 0, 1, 0);
        put(&cut, 2, 0);
        put(&cut, 1, 0);
        put(&cut, 1, 1);
        put(&ext, 6, 1);
        put(&ext, 2, 0);
        scalable_body(&ext, 0, 1, 80);
        scalable_body(&ext, 0, 1, 60);
        au[0] = cut.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&cut);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        saved = st;
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
        Bits sh = {0};
        window_bits(&sh, 2, 1, 0x7f);
        put(&sh, 2, 0);
        scalable_channel_head(&sh, 0);
        put(&sh, 1, 0);
        put(&sh, 1, 1);
        au[0] = sh.bytes;
        len[0] = nbytes(&sh);
        fill18(sentinel, 2048);
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 2048));
    }
}
/* 4.6.7.3. Eight short windows on the lowest GA layer. The 4-bit relative
 * lag is an unsigned value minus 8, so raw 8 is a relative lag of 0.
 * Lag 1024 reads the previous frame. A zero buffer makes frame 0 identical
 * to the frame without ltp_data. */
static void short_payload(Bits *b, unsigned lag, unsigned coef, unsigned used_mask, int rel_raw) {
    put(b, 1, 0);
    put(b, 1, 1);
    put(b, 11, lag);
    put(b, 3, coef);
    for (unsigned w = 0; w < 8u; w++) {
        unsigned used = (used_mask >> w) & 1u;
        put(b, 1, used);
        if (!used) continue;
        if (rel_raw < 0) {
            put(b, 1, 0);
            continue;
        }
        put(b, 1, 1);
        put(b, 4, (unsigned)rel_raw);
    }
}
static void short_mono(Bits *b, int ltp, unsigned lag, unsigned used_mask, int rel_raw) {
    window_bits(b, 2, 1, 0x7f);
    if (ltp) short_payload(b, lag, 0, used_mask, rel_raw);
    else scalable_channel_head(b, 0);
    scalable_body(b, 2, 8, 100);
}
static void short_ltp(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig pair;
    SautiAacScalableState st, other, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, plain = {0};
    float a[2048], b[2048], sentinel[2048];
    pair.rate_index = 4;
    pair.channels = 2;
    pair.bits = 0;
    pair.frame960 = 0;
    short_mono(&pred, 1, 1024, 0xffu, -1);
    short_mono(&plain, 0, 0, 0, -1);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, 1024u * sizeof(float)) == 0);
    assert(any_nonzero(a, 1024));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, 1024u * sizeof(float)) != 0);
    {
        Bits off = {0}, biased = {0}, shifted = {0};
        float c[1024], d[1024], e[1024], want[1024], plain_pcm[1024];
        SautiAacScalableState off_st, bias_st, shift_st, want_st, plain_st;
        short_mono(&off, 1, 1024, 0, -1);
        short_mono(&biased, 1, 1024, 0xffu, 8);
        short_mono(&shifted, 1, 1024, 0xffu, 0);
        assert(sauti_aac_scalable_init(&off_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&bias_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&shift_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&want_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&off_st, off.bytes, nbytes(&off), &cfg, c, &why) == 1);
            assert(sauti_aac_scalable_decode(&bias_st, biased.bytes, nbytes(&biased), &cfg, d, &why) == 1);
            assert(sauti_aac_scalable_decode(&shift_st, shifted.bytes, nbytes(&shifted), &cfg, e, &why) == 1);
            assert(sauti_aac_scalable_decode(&want_st, pred.bytes, nbytes(&pred), &cfg, want, &why) == 1);
            assert(sauti_aac_scalable_decode(&plain_st, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(c, plain_pcm, sizeof c) == 0);
            assert(memcmp(d, want, sizeof d) == 0);
            if (frame == 0u) assert(memcmp(e, want, sizeof e) == 0);
            else assert(memcmp(e, want, sizeof e) != 0);
        }
    }
    {
        Bits cut = {0};
        window_bits(&cut, 2, 1, 0x7f);
        put(&cut, 1, 0);
        put(&cut, 1, 1);
        put(&cut, 11, 1024);
        put(&cut, 3, 0);
        put(&cut, 1, 1);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        saved = st;
        fill18(sentinel, 1024);
        assert(sauti_aac_scalable_decode(&st, cut.bytes, nbytes(&cut), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 1024));
    }
    {
        Bits ext = {0};
        const uint8_t *au[2];
        size_t len[2];
        float one[1024], two[1024];
        put(&ext, 4, 0);
        scalable_body(&ext, 2, 0, 0);
        au[0] = pred.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&pred);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, two, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, pred.bytes, len[0], &cfg, one, &why) == 1);
            assert(memcmp(one, two, sizeof one) == 0);
        }
    }
    {
        Bits left = {0}, off = {0}, ext = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[2048], one[2048], plain_pcm[2048];
        SautiAacScalableState stack, one_st, plain_st;
        window_bits(&left, 2, 1, 0x7f);
        put(&left, 2, 0);
        short_payload(&left, 1024, 0, 0xffu, -1);
        short_payload(&left, 1024, 0, 0xffu, -1);
        scalable_body(&left, 2, 8, 100);
        scalable_body(&left, 2, 8, 70);
        window_bits(&off, 2, 1, 0x7f);
        put(&off, 2, 0);
        scalable_channel_head(&off, 0);
        scalable_channel_head(&off, 0);
        scalable_body(&off, 2, 8, 100);
        scalable_body(&off, 2, 8, 70);
        put(&ext, 4, 0);
        put(&ext, 2, 0);
        scalable_body(&ext, 2, 0, 0);
        scalable_body(&ext, 2, 0, 0);
        assert(sauti_aac_scalable_init(&one_st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&one_st, left.bytes, nbytes(&left), &pair, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&plain_st, off.bytes, nbytes(&off), &pair, plain_pcm, &why) == 1);
        assert(memcmp(a, plain_pcm, sizeof a) == 0);
        assert(memcmp(a, a + 1024, 1024u * sizeof(float)) != 0);
        assert(sauti_aac_scalable_decode(&one_st, left.bytes, nbytes(&left), &pair, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&plain_st, off.bytes, nbytes(&off), &pair, plain_pcm, &why) == 1);
        assert(memcmp(a, plain_pcm, sizeof a) != 0);
        au[0] = left.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&left);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
        assert(sauti_aac_scalable_init(&one_st, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&one_st, left.bytes, len[0], &pair, one, &why) == 1);
            assert(memcmp(got, one, sizeof got) == 0);
        }
    }
    {
        Bits mono = {0}, plain_m = {0}, ext = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[2048], plain_out[2048];
        SautiAacScalableState plain_st;
        short_mono(&mono, 1, 1024, 0xffu, -1);
        short_mono(&plain_m, 0, 0, 0, -1);
        put(&ext, 4, 0);
        put(&ext, 2, 0);
        put(&ext, 1, 0);
        put(&ext, 1, 0);
        for (unsigned i = 0; i < 16u; i++) put(&ext, 1, 0);
        scalable_body(&ext, 2, 0, 0);
        scalable_body(&ext, 2, 0, 0);
        au[0] = mono.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&mono);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            pau[0] = plain_m.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain_m);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_fss(&plain_st, pau, plen, 2, 1, &pair, plain_out, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_out, sizeof got) == 0);
            else assert(memcmp(got, plain_out, sizeof got) != 0);
        }
    }
}
/* frameLengthFlag = 1: 960 lines, eight short windows of 120. The owned LC
 * tools take the layout in the high bits of the rate index. Long-window LTP
 * uses the 960 history. A short window still refuses a set ltp bit. */
static void fill_neg1(int32_t *quant, unsigned sequence) {
    const unsigned stride = sequence == 2u ? 120u : 960u;
    const unsigned windows = sequence == 2u ? 8u : 1u;
    memset(quant, 0, 1024u * sizeof *quant);
    for (unsigned w = 0; w < windows; w++)
        for (unsigned k = 0; k < 4u; k++) quant[w * stride + k] = -1;
}
static void owned_960(unsigned sequence, float *pcm) {
    const unsigned idx = SAUTI_AAC_IDX(4u, SAUTI_AAC_LAYOUT_960);
    SautiAacLcSynthesis st;
    SautiAacIcsInfo ics;
    SautiAacSections sections;
    SautiAacScaleFactors factors;
    int32_t quant[1024];
    float spec[1024], raw[1024];
    memset(&ics, 0, sizeof ics);
    memset(&sections, 0, sizeof sections);
    memset(&factors, 0, sizeof factors);
    ics.window_sequence = sequence;
    ics.max_sfb = 1;
    ics.group_count = 1;
    ics.group_length[0] = sequence == 2u ? 8u : 1u;
    ics.window_count = ics.group_length[0];
    sections.section_count = 1;
    sections.group_count = 1;
    sections.max_sfb = 1;
    sections.sections[0].codebook = 1;
    sections.sections[0].end_sfb = 1;
    factors.codebook[0][0] = 1;
    factors.value[0][0] = 100;
    assert(sauti_aac_lc_synthesis_init(&st, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        fill_neg1(quant, sequence);
        assert(sauti_aac_lc_dequantize(quant, idx, &ics, &sections, &factors, spec));
        assert(sauti_aac_lc_synthesis_spectral(&st, &ics, NULL, idx, spec, raw));
        for (unsigned i = 0; i < 960u; i++) pcm[frame * 960u + i] = ldexpf(raw[i], -16);
    }
}
static void frame_960(void) {
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st, other, saved;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits au = {0}, ext = {0}, cut = {0};
    const uint8_t *layers[2];
    size_t lens[2];
    float got[2048], wide_pcm[2048], owned[1920], sentinel[2048];
    cfg.frame960 = 1;
    window_bits(&au, 0, 1, 0);
    scalable_channel_head(&au, 0);
    scalable_body(&au, 0, 1, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    owned_960(0, owned);
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, au.bytes, nbytes(&au), &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, au.bytes, nbytes(&au), &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, 960u * sizeof(float)) == 0);
        assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
        assert(any_nonzero(got, 960));
    }
    assert(memcmp(owned, owned + 960, 960u * sizeof(float)) != 0);
    {
        Bits short_au = {0};
        float short_got[960], short_owned[1920];
        window_bits(&short_au, 2, 1, 0x7f);
        scalable_channel_head(&short_au, 0);
        scalable_body(&short_au, 2, 8, 100);
        owned_960(2, short_owned);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st, short_au.bytes, nbytes(&short_au), &cfg, short_got, &why) == 1);
            assert(memcmp(short_got, short_owned + frame * 960u, sizeof short_got) == 0);
        }
    }
    window_bits(&cut, 0, 1, 0);
    put(&cut, 1, 0);
    put(&cut, 1, 1);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, au.bytes, nbytes(&au), &cfg, got, &why) == 1);
    saved = st;
    fill18(sentinel, 960);
    assert(sauti_aac_scalable_decode(&st, cut.bytes, nbytes(&cut), &cfg, sentinel, &why) == 0);
    assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
    assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 960));
    {
        Bits sh = {0}, wide_sfb = {0};
        window_bits(&sh, 2, 1, 0x7f);
        put(&sh, 1, 0);
        put(&sh, 1, 1);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        saved = st;
        fill18(sentinel, 960);
        assert(sauti_aac_scalable_decode(&st, sh.bytes, nbytes(&sh), &cfg, sentinel, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_TRUNCATED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 960));
        window_bits(&wide_sfb, 0, 41, 0);
        put(&wide_sfb, 1, 0);
        put(&wide_sfb, 1, 1);
        saved = st;
        fill18(sentinel, 960);
        assert(sauti_aac_scalable_decode(&st, wide_sfb.bytes, nbytes(&wide_sfb), &cfg, sentinel, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(memcmp(&st, &saved, sizeof st) == 0 && all18(sentinel, 960));
    }
    put(&ext, 6, 0);
    scalable_body(&ext, 0, 0, 0);
    layers[0] = au.bytes;
    layers[1] = ext.bytes;
    lens[0] = nbytes(&au);
    lens[1] = nbytes(&ext);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        float one[960], two[960];
        assert(sauti_aac_scalable_decode_layers(&st, layers, lens, 2, &cfg, two, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, au.bytes, lens[0], &cfg, one, &why) == 1);
        assert(memcmp(one, two, sizeof one) == 0);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits left = {0}, right = {0}, both = {0};
        float stereo_pcm[1920], mono_l[960], mono_r[960];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 0, 1, 0);
        put(&both, 2, 0);
        scalable_channel_head(&both, 0);
        scalable_channel_head(&both, 0);
        scalable_body(&both, 0, 1, 100);
        scalable_body(&both, 0, 1, 70);
        window_bits(&left, 0, 1, 0);
        scalable_channel_head(&left, 0);
        scalable_body(&left, 0, 1, 100);
        window_bits(&right, 0, 1, 0);
        scalable_channel_head(&right, 0);
        scalable_body(&right, 0, 1, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, left.bytes, nbytes(&left), &cfg, mono_l, &why) == 1);
        assert(memcmp(stereo_pcm, mono_l, sizeof mono_l) == 0);
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&other, right.bytes, nbytes(&right), &cfg, mono_r, &why) == 1);
        assert(memcmp(stereo_pcm + 960, mono_r, sizeof mono_r) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
    }
    {
        Bits pred = {0}, plain = {0}, off = {0};
        float a[960], b[960];
        window_bits(&pred, 0, 1, 0);
        head_ltp(&pred, 960, 0);
        scalable_body(&pred, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        window_bits(&off, 0, 1, 0);
        put(&off, 1, 0);
        put(&off, 1, 1);
        put(&off, 11, 960);
        put(&off, 3, 0);
        put(&off, 1, 0);
        scalable_body(&off, 0, 1, 100);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
        assert(any_nonzero(a, 960));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) != 0);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
            assert(memcmp(a, b, sizeof a) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, plain = {0};
        float a[1920], b[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 0, 1, 0);
        put(&both, 2, 0);
        head_channel(&both, 1, 960, 0);
        head_channel(&both, 1, 960, 0);
        scalable_body(&both, 0, 1, 100);
        scalable_body(&both, 0, 1, 70);
        window_bits(&plain, 0, 1, 0);
        put(&plain, 2, 0);
        scalable_channel_head(&plain, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        scalable_body(&plain, 0, 1, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &pair, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
        assert(memcmp(a, a + 960, 960u * sizeof(float)) != 0);
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &pair, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) != 0);
    }
}
/* Fixed external DecTfFrame output from the completed 960 TNS experiment.
 * Read explicitly little-endian IEEE754, retain both full overlap frames.
 * Reference is in sampleBuf units; /32768 is the specified output scale,
 * not a fitted gain. See data/aac_scalable/tns960_reference.json. */
#include "aac_tns960_reference.h"
static void section_run(Bits *b, unsigned cb, unsigned run, unsigned width) {
    const unsigned escape = (1u << width) - 1u;
    put(b, 4, cb);
    while (run >= escape) {
        put(b, width, escape);
        run -= escape;
    }
    put(b, width, run);
}
static void upper_body(Bits *b, unsigned sequence, unsigned silent, unsigned quads, unsigned gain) {
    const unsigned width = sequence == 2u ? 3u : 5u;
    const unsigned windows = sequence == 2u ? 8u : 1u;
    put(b, 8, gain);
    if (silent) section_run(b, 0, silent, width);
    section_run(b, 1, 1, width);
    codeword(b, 0, 60);
    for (unsigned i = 0; i < quads * windows; i++) codeword(b, 1, 0);
}
/* One nonzero book-1 band. `from`/`to` are spectral lines inside each window. */
static void owned_band(unsigned sequence, unsigned max_sfb, unsigned sfb,
                       unsigned from, unsigned to, float *pcm) {
    const unsigned idx = SAUTI_AAC_IDX(4u, SAUTI_AAC_LAYOUT_960);
    const unsigned stride = sequence == 2u ? 120u : 960u;
    const unsigned windows = sequence == 2u ? 8u : 1u;
    SautiAacLcSynthesis st;
    SautiAacIcsInfo ics;
    SautiAacSections sections;
    SautiAacScaleFactors factors;
    int32_t quant[1024];
    float spec[1024], raw[1024];
    memset(&ics, 0, sizeof ics);
    memset(&sections, 0, sizeof sections);
    memset(&factors, 0, sizeof factors);
    ics.window_sequence = sequence;
    ics.max_sfb = max_sfb;
    ics.group_count = 1;
    ics.group_length[0] = windows;
    ics.window_count = windows;
    sections.section_count = 2;
    sections.group_count = 1;
    sections.max_sfb = max_sfb;
    sections.sections[0].end_sfb = (uint8_t)sfb;
    sections.sections[1].first_sfb = (uint8_t)sfb;
    sections.sections[1].codebook = 1;
    sections.sections[1].end_sfb = (uint8_t)max_sfb;
    factors.codebook[0][sfb] = 1;
    factors.value[0][sfb] = 100;
    assert(sauti_aac_lc_synthesis_init(&st, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        memset(quant, 0, sizeof quant);
        for (unsigned w = 0; w < windows; w++)
            for (unsigned k = from; k < to; k++) quant[w * stride + k] = -1;
        assert(sauti_aac_lc_dequantize(quant, idx, &ics, &sections, &factors, spec));
        assert(sauti_aac_lc_synthesis_spectral(&st, &ics, NULL, idx, spec, raw));
        for (unsigned i = 0; i < 960u; i++) pcm[frame * 960u + i] = ldexpf(raw[i], -16);
    }
}
/* Bands above the first four lines, including the last 960-only band. */
static void frame_960_upper(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits last = {0}, mid = {0}, sh = {0}, first = {0};
    float got[960], owned[1920], other_pcm[1024];
    cfg.frame960 = 1;
    window_bits(&last, 0, 49, 0);
    scalable_channel_head(&last, 0);
    upper_body(&last, 0, 48, 8, 100);
    window_bits(&mid, 0, 11, 0);
    scalable_channel_head(&mid, 0);
    upper_body(&mid, 0, 10, 2, 100);
    window_bits(&sh, 2, 14, 0x7f);
    scalable_channel_head(&sh, 0);
    upper_body(&sh, 2, 13, 2, 100);
    window_bits(&first, 0, 1, 0);
    scalable_channel_head(&first, 0);
    scalable_body(&first, 0, 1, 100);
    owned_band(0, 49, 48, 928, 960, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, last.bytes, nbytes(&last), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(any_nonzero(got, 960));
        assert(sauti_aac_scalable_decode(&other, first.bytes, nbytes(&first), &cfg, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, 960u * sizeof(float)) != 0);
    }
    owned_band(0, 11, 10, 40, 48, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, mid.bytes, nbytes(&mid), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(sauti_aac_scalable_decode(&other, mid.bytes, nbytes(&mid), &wide, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, 960u * sizeof(float)) != 0);
    }
    owned_band(2, 14, 13, 112, 120, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, sh.bytes, nbytes(&sh), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(any_nonzero(got, 960));
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, right = {0};
        float stereo_pcm[1920], mono_l[960], mono_r[960];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 0, 49, 0);
        put(&both, 2, 0);
        scalable_channel_head(&both, 0);
        scalable_channel_head(&both, 0);
        upper_body(&both, 0, 48, 8, 100);
        upper_body(&both, 0, 48, 8, 70);
        window_bits(&right, 0, 49, 0);
        scalable_channel_head(&right, 0);
        upper_body(&right, 0, 48, 8, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, last.bytes, nbytes(&last), &cfg, mono_l, &why) == 1);
        assert(memcmp(stereo_pcm, mono_l, sizeof mono_l) == 0);
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&other, right.bytes, nbytes(&right), &cfg, mono_r, &why) == 1);
        assert(memcmp(stereo_pcm + 960, mono_r, sizeof mono_r) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
    }
}
/* Inverse TNS on one band, then the 960 filterbank. `length` is counted down
 * from the top of that window's scalefactor table. */
static void owned_tns(unsigned sequence, unsigned max_sfb, unsigned sfb,
                      unsigned from, unsigned to, unsigned length, int coef,
                      float *pcm) {
    const unsigned idx = SAUTI_AAC_IDX(4u, SAUTI_AAC_LAYOUT_960);
    const unsigned stride = sequence == 2u ? 120u : 960u;
    const unsigned windows = sequence == 2u ? 8u : 1u;
    SautiAacLcSynthesis st;
    SautiAacIcsInfo ics;
    SautiAacSections sections;
    SautiAacScaleFactors factors;
    SautiAacTnsData tns;
    int32_t quant[1024];
    float spec[1024], raw[1024];
    memset(&ics, 0, sizeof ics);
    memset(&sections, 0, sizeof sections);
    memset(&factors, 0, sizeof factors);
    memset(&tns, 0, sizeof tns);
    ics.window_sequence = sequence;
    ics.max_sfb = max_sfb;
    ics.group_count = 1;
    ics.group_length[0] = windows;
    ics.window_count = windows;
    sections.section_count = 2;
    sections.group_count = 1;
    sections.max_sfb = max_sfb;
    sections.sections[0].end_sfb = (uint8_t)sfb;
    sections.sections[1].first_sfb = (uint8_t)sfb;
    sections.sections[1].codebook = 1;
    sections.sections[1].end_sfb = (uint8_t)max_sfb;
    factors.codebook[0][sfb] = 1;
    factors.value[0][sfb] = 100;
    for (unsigned w = 0; w < windows; w++) {
        tns.filter_count[w] = 1;
        tns.filter[w][0].length = (uint8_t)length;
        tns.filter[w][0].order = 1;
        tns.filter[w][0].resolution = 3;
        tns.filter[w][0].coefficients[0] = (int8_t)coef;
    }
    assert(sauti_aac_lc_synthesis_init(&st, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        memset(quant, 0, sizeof quant);
        for (unsigned w = 0; w < windows; w++)
            for (unsigned k = from; k < to; k++) quant[w * stride + k] = -1;
        assert(sauti_aac_lc_dequantize(quant, idx, &ics, &sections, &factors, spec));
        assert(sauti_aac_lc_synthesis_spectral(&st, &ics, &tns, idx, spec, raw));
        for (unsigned i = 0; i < 960u; i++) pcm[frame * 960u + i] = ldexpf(raw[i], -16);
    }
}
/* Short-window tns_data(): one filter on each of the eight windows, then no LTP. */
static void head_tns_short(Bits *b, unsigned length, unsigned coef) {
    put(b, 1, 1);
    for (unsigned w = 0; w < 8u; w++) {
        put(b, 1, 1);
        put(b, 1, 0);
        put(b, 4, length);
        put(b, 3, 1);
        put(b, 1, 0);
        put(b, 1, 0);
        put(b, 3, coef);
    }
    put(b, 1, 0);
}
/* TNS on 960 bands above the first four lines. At 44.1 kHz the long filter
 * stops at band 42, so length 1 does not reach lines 928..960. */
static void frame_960_tns_upper(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits mid = {0}, plain = {0}, top = {0}, top_off = {0}, sh = {0}, sh_off = {0};
    Bits tail = {0}, tail_off = {0};
    float got[960], owned[1920], other_pcm[1024];
    cfg.frame960 = 1;
    window_bits(&mid, 0, 11, 0);
    head_tns(&mid, 1, 39, 2);
    upper_body(&mid, 0, 10, 2, 100);
    window_bits(&plain, 0, 11, 0);
    scalable_channel_head(&plain, 0);
    upper_body(&plain, 0, 10, 2, 100);
    window_bits(&top, 0, 42, 0);
    head_tns(&top, 1, 8, 2);
    upper_body(&top, 0, 41, 8, 100);
    window_bits(&top_off, 0, 42, 0);
    scalable_channel_head(&top_off, 0);
    upper_body(&top_off, 0, 41, 8, 100);
    window_bits(&sh, 2, 14, 0x7f);
    head_tns_short(&sh, 1, 2);
    upper_body(&sh, 2, 13, 2, 100);
    window_bits(&sh_off, 2, 14, 0x7f);
    scalable_channel_head(&sh_off, 0);
    upper_body(&sh_off, 2, 13, 2, 100);
    window_bits(&tail, 0, 49, 0);
    head_tns(&tail, 1, 1, 2);
    upper_body(&tail, 0, 48, 8, 100);
    window_bits(&tail_off, 0, 49, 0);
    scalable_channel_head(&tail_off, 0);
    upper_body(&tail_off, 0, 48, 8, 100);
    owned_tns(0, 11, 10, 40, 48, 39, 2, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, mid.bytes, nbytes(&mid), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, sizeof got) != 0);
    }
    assert(memcmp(owned, owned + 960, sizeof got) != 0);
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&other, mid.bytes, nbytes(&mid), &wide, other_pcm, &why) == 1);
    assert(memcmp(owned, other_pcm, sizeof got) != 0);
    owned_tns(0, 42, 41, 704, 736, 8, 2, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, top.bytes, nbytes(&top), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(any_nonzero(got, 960));
        assert(sauti_aac_scalable_decode(&other, top_off.bytes, nbytes(&top_off), &cfg, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, sizeof got) != 0);
    }
    owned_tns(2, 14, 13, 112, 120, 1, 2, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, sh.bytes, nbytes(&sh), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(sauti_aac_scalable_decode(&other, sh_off.bytes, nbytes(&sh_off), &cfg, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, sizeof got) != 0);
    }
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, tail.bytes, nbytes(&tail), &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, tail_off.bytes, nbytes(&tail_off), &cfg, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, sizeof got) == 0);
        assert(any_nonzero(got, 960));
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, right = {0}, masked = {0};
        float stereo_pcm[1920], mono_l[960], mono_r[960], mask_pcm[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 0, 11, 0);
        put(&both, 2, 0);
        head_tns(&both, 1, 39, 2);
        head_tns(&both, 1, 39, 1);
        upper_body(&both, 0, 10, 2, 100);
        upper_body(&both, 0, 10, 2, 70);
        window_bits(&right, 0, 11, 0);
        head_tns(&right, 1, 39, 1);
        upper_body(&right, 0, 10, 2, 70);
        window_bits(&masked, 0, 11, 0);
        put(&masked, 2, 2);
        head_tns(&masked, 1, 39, 2);
        head_tns(&masked, 1, 39, 1);
        upper_body(&masked, 0, 10, 2, 100);
        upper_body(&masked, 0, 10, 2, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, mid.bytes, nbytes(&mid), &cfg, mono_l, &why) == 1);
        assert(memcmp(stereo_pcm, mono_l, sizeof mono_l) == 0);
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&other, right.bytes, nbytes(&right), &cfg, mono_r, &why) == 1);
        assert(memcmp(stereo_pcm + 960, mono_r, sizeof mono_r) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, sizeof mono_l) != 0);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, masked.bytes, nbytes(&masked), &pair, mask_pcm, &why) == 1);
        assert(memcmp(mask_pcm, stereo_pcm, sizeof mask_pcm) != 0);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, right = {0}, masked = {0};
        float stereo_pcm[1920], mono_l[960], mono_r[960], mask_pcm[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 2, 14, 0x7f);
        put(&both, 2, 0);
        head_tns_short(&both, 1, 2);
        head_tns_short(&both, 1, 1);
        upper_body(&both, 2, 13, 2, 100);
        upper_body(&both, 2, 13, 2, 70);
        window_bits(&right, 2, 14, 0x7f);
        head_tns_short(&right, 1, 1);
        upper_body(&right, 2, 13, 2, 70);
        window_bits(&masked, 2, 14, 0x7f);
        put(&masked, 2, 2);
        head_tns_short(&masked, 1, 2);
        head_tns_short(&masked, 1, 1);
        upper_body(&masked, 2, 13, 2, 100);
        upper_body(&masked, 2, 13, 2, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, sh.bytes, nbytes(&sh), &cfg, mono_l, &why) == 1);
        assert(memcmp(stereo_pcm, mono_l, sizeof mono_l) == 0);
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&other, right.bytes, nbytes(&right), &cfg, mono_r, &why) == 1);
        assert(memcmp(stereo_pcm + 960, mono_r, sizeof mono_r) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, sizeof mono_l) != 0);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, masked.bytes, nbytes(&masked), &pair, mask_pcm, &why) == 1);
        assert(memcmp(mask_pcm, stereo_pcm, sizeof mask_pcm) != 0);
    }
}
/* TNS on short sfb 5 of a 960 frame. Length 9, counted down from the
 * 14-band table, is clipped by max_sfb 6 to lines 20..28. Those edges
 * match the 128-line table, so the same access unit is valid at 1024. */
static void frame_960_tns_short_sfb5(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits mid = {0}, plain = {0};
    float got[960], owned[1920], other_pcm[1024];
    cfg.frame960 = 1;
    window_bits(&mid, 2, 6, 0x7f);
    head_tns_short(&mid, 9, 2);
    upper_body(&mid, 2, 5, 2, 100);
    window_bits(&plain, 2, 6, 0x7f);
    scalable_channel_head(&plain, 0);
    upper_body(&plain, 2, 5, 2, 100);
    owned_tns(2, 6, 5, 20, 28, 9, 2, owned);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, mid.bytes, nbytes(&mid), &cfg, got, &why) == 1);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(any_nonzero(got, 960));
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, other_pcm, &why) == 1);
        assert(memcmp(got, other_pcm, sizeof got) != 0);
    }
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&other, mid.bytes, nbytes(&mid), &wide, other_pcm, &why) == 1);
    assert(memcmp(owned, other_pcm, sizeof got) != 0);
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, right = {0}, masked = {0};
        float stereo_pcm[1920], mono_l[960], mono_r[960], mask_pcm[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 2, 6, 0x7f);
        put(&both, 2, 0);
        head_tns_short(&both, 9, 2);
        head_tns_short(&both, 9, 1);
        upper_body(&both, 2, 5, 2, 100);
        upper_body(&both, 2, 5, 2, 70);
        window_bits(&right, 2, 6, 0x7f);
        head_tns_short(&right, 9, 1);
        upper_body(&right, 2, 5, 2, 70);
        window_bits(&masked, 2, 6, 0x7f);
        put(&masked, 2, 2);
        head_tns_short(&masked, 9, 2);
        head_tns_short(&masked, 9, 1);
        upper_body(&masked, 2, 5, 2, 100);
        upper_body(&masked, 2, 5, 2, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, mid.bytes, nbytes(&mid), &cfg, mono_l, &why) == 1);
        assert(memcmp(stereo_pcm, mono_l, sizeof mono_l) == 0);
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&other, right.bytes, nbytes(&right), &cfg, mono_r, &why) == 1);
        assert(memcmp(stereo_pcm + 960, mono_r, sizeof mono_r) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, sizeof mono_l) != 0);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, masked.bytes, nbytes(&masked), &pair, mask_pcm, &why) == 1);
        assert(memcmp(mask_pcm, stereo_pcm, sizeof mask_pcm) != 0);
    }
}
/* TNS with long-window LTP on a 960 frame. An empty buffer makes frame 0
 * the same PCM as TNS alone. A used bit of 0 stays on that path. */
static void frame_960_tns_ltp(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, plain = {0}, off = {0};
    float a[960], b[960];
    cfg.frame960 = 1;
    window_bits(&pred, 0, 1, 0);
    head_tns_ltp(&pred, 49, 2, 960, 0);
    scalable_body(&pred, 0, 1, 100);
    window_bits(&plain, 0, 1, 0);
    head_tns(&plain, 1, 49, 2);
    scalable_body(&plain, 0, 1, 100);
    window_bits(&off, 0, 1, 0);
    put(&off, 1, 1);
    tns_long(&off, 49, 2);
    put(&off, 1, 1);
    put(&off, 11, 960);
    put(&off, 3, 0);
    put(&off, 1, 0);
    scalable_body(&off, 0, 1, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) == 0);
    assert(any_nonzero(a, 960));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) != 0);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
    }
}
static void frame_960_tns_reference(void) {
    for (unsigned test = 0; test < 3u; test++) {
        Bits bits = {0};
        SautiAacScalableConfig cfg = mono_cfg();
        SautiAacScalableState st;
        SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
        float pcm[1920];
        const unsigned channels = test == 0u ? 1u : 2u;
        const size_t bytes = test == 0u ? 8u : 14u;
        FILE *input = fopen(tns_files[test], "rb");
        assert(input);
        cfg.frame960 = 1;
        cfg.channels = channels;
        window_bits(&bits, 0, 1, 0);
        if (channels == 2u) put(&bits, 2, test == 2u ? 2u : 0u);
        head_tns(&bits, 1, 49, 2);
        if (channels == 2u) head_tns(&bits, 1, 49, 1);
        scalable_body(&bits, 0, 1, 100);
        if (channels == 2u) scalable_body(&bits, 0, 1, 70);
        assert(nbytes(&bits) == bytes && memcmp(bits.bytes, tns_payload[test], bytes) == 0);
        assert(sauti_aac_scalable_init(&st, channels, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            double signal = 0, error = 0, maximum = 0;
            assert(sauti_aac_scalable_decode(&st, bits.bytes, bytes, &cfg, pcm, &why) == 1);
            for (unsigned i = 0; i < channels * 960u; i++) {
                double ref = (double)reference_f32le(input) / 32768.0;
                double delta = (double)pcm[i] - ref;
                assert(isfinite(pcm[i]));
                signal += ref * ref;
                error += delta * delta;
                if (fabs(delta) > maximum) maximum = fabs(delta);
            }
            assert(signal > 0 && error <= signal * 1e-13 && maximum <= 2e-14);
            printf("PASS scalable TNS960 case=%u frame=%u max_abs=%.9g SNR=%.3f dB\n",
                   test, frame, maximum, error > 0 ? 10 * log10(signal / error) : INFINITY);
        }
        assert(fgetc(input) == EOF && !ferror(input));
        assert(fclose(input) == 0);
    }
}
/* Short-window LTP on a 960 frame. An empty buffer makes frame 0 the same
 * PCM as the frame without ltp_data. The 4-bit relative lag stays absent,
 * which is a relative lag of 0. Raw value 8 is that same lag. */
static void frame_960_short_ltp(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, plain = {0}, off = {0};
    float a[960], b[960], wide_pcm[1024];
    cfg.frame960 = 1;
    window_bits(&pred, 2, 1, 0x7f);
    short_payload(&pred, 1024, 0, 0xffu, -1);
    scalable_body(&pred, 2, 8, 100);
    window_bits(&plain, 2, 1, 0x7f);
    scalable_channel_head(&plain, 0);
    scalable_body(&plain, 2, 8, 100);
    window_bits(&off, 2, 1, 0x7f);
    short_payload(&off, 1024, 0, 0, -1);
    scalable_body(&off, 2, 8, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) == 0);
    assert(any_nonzero(a, 960));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) != 0);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
    }
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, pred.bytes, nbytes(&pred), &wide, wide_pcm, &why) == 1);
    assert(memcmp(a, wide_pcm, sizeof a) != 0);
    {
        Bits raw0 = {0};
        float p[960], q[960];
        window_bits(&raw0, 2, 1, 0x7f);
        short_payload(&raw0, 1024, 0, 0xffu, 8);
        scalable_body(&raw0, 2, 8, 100);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, p, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, raw0.bytes, nbytes(&raw0), &cfg, q, &why) == 1);
            assert(memcmp(p, q, sizeof p) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, quiet = {0};
        float stereo_pcm[1920], plain_pcm[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 2, 1, 0x7f);
        put(&both, 2, 0);
        short_payload(&both, 1024, 0, 0xffu, -1);
        short_payload(&both, 1024, 0, 0xffu, -1);
        scalable_body(&both, 2, 8, 100);
        scalable_body(&both, 2, 8, 70);
        window_bits(&quiet, 2, 1, 0x7f);
        put(&quiet, 2, 0);
        scalable_channel_head(&quiet, 0);
        scalable_channel_head(&quiet, 0);
        scalable_body(&quiet, 2, 8, 100);
        scalable_body(&quiet, 2, 8, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
        assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
        assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) != 0);
    }
}
/* Short-window LTP on 960 with energy above the first band. sfb 5 is inside
 * the eight bands the predictor adds. The last band starts at line 112. */
static void frame_960_short_ltp_upper(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, plain = {0}, off = {0};
    float a[960], b[960], wide_pcm[1024];
    cfg.frame960 = 1;
    window_bits(&pred, 2, 6, 0x7f);
    short_payload(&pred, 1024, 0, 0xffu, -1);
    upper_body(&pred, 2, 5, 2, 100);
    window_bits(&plain, 2, 6, 0x7f);
    scalable_channel_head(&plain, 0);
    upper_body(&plain, 2, 5, 2, 100);
    window_bits(&off, 2, 6, 0x7f);
    short_payload(&off, 1024, 0, 0, -1);
    upper_body(&off, 2, 5, 2, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) == 0);
    assert(any_nonzero(a, 960));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) != 0);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
    }
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, pred.bytes, nbytes(&pred), &wide, wide_pcm, &why) == 1);
    assert(memcmp(a, wide_pcm, sizeof a) != 0);
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, quiet = {0};
        float stereo_pcm[1920], plain_pcm[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 2, 6, 0x7f);
        put(&both, 2, 0);
        short_payload(&both, 1024, 0, 0xffu, -1);
        short_payload(&both, 1024, 0, 0xffu, -1);
        upper_body(&both, 2, 5, 2, 100);
        upper_body(&both, 2, 5, 2, 70);
        window_bits(&quiet, 2, 6, 0x7f);
        put(&quiet, 2, 0);
        scalable_channel_head(&quiet, 0);
        scalable_channel_head(&quiet, 0);
        upper_body(&quiet, 2, 5, 2, 100);
        upper_body(&quiet, 2, 5, 2, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
        assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
        assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) != 0);
    }
    pred = (Bits){0};
    plain = (Bits){0};
    off = (Bits){0};
    window_bits(&pred, 2, 14, 0x7f);
    short_payload(&pred, 1024, 0, 0xffu, -1);
    upper_body(&pred, 2, 13, 2, 100);
    window_bits(&plain, 2, 14, 0x7f);
    scalable_channel_head(&plain, 0);
    upper_body(&plain, 2, 13, 2, 100);
    window_bits(&off, 2, 14, 0x7f);
    short_payload(&off, 1024, 0, 0, -1);
    upper_body(&off, 2, 13, 2, 100);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) == 0);
    assert(any_nonzero(a, 960));
    assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
    assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
    assert(memcmp(a, b, sizeof a) != 0);
    assert(sauti_aac_scalable_init(&st, 1, 4, 0));
    assert(sauti_aac_scalable_init(&other, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits both = {0}, quiet = {0};
        float stereo_pcm[1920], plain_pcm[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&both, 2, 14, 0x7f);
        put(&both, 2, 0);
        short_payload(&both, 1024, 0, 0xffu, -1);
        short_payload(&both, 1024, 0, 0xffu, -1);
        upper_body(&both, 2, 13, 2, 100);
        upper_body(&both, 2, 13, 2, 70);
        window_bits(&quiet, 2, 14, 0x7f);
        put(&quiet, 2, 0);
        scalable_channel_head(&quiet, 0);
        scalable_channel_head(&quiet, 0);
        upper_body(&quiet, 2, 13, 2, 100);
        upper_body(&quiet, 2, 13, 2, 70);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
        assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) == 0);
        assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
        assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
        assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) != 0);
    }
}
/* Short-window tns_data, then short ltp_data. used_mask 0 leaves every window off. */
static void head_tns_short_ltp(Bits *b, unsigned length, unsigned tcoef,
                               unsigned lag, unsigned lcoef, unsigned used_mask) {
    put(b, 1, 1);
    for (unsigned w = 0; w < 8u; w++) {
        put(b, 1, 1);
        put(b, 1, 0);
        put(b, 4, length);
        put(b, 3, 1);
        put(b, 1, 0);
        put(b, 1, 0);
        put(b, 3, tcoef);
    }
    put(b, 1, 1);
    put(b, 11, lag);
    put(b, 3, lcoef);
    for (unsigned w = 0; w < 8u; w++) {
        unsigned used = (used_mask >> w) & 1u;
        put(b, 1, used);
        if (!used) continue;
        put(b, 1, 0);
    }
}
/* TNS with short-window LTP on a 960 frame. An empty buffer makes frame 0
 * the same PCM as the same filter without ltp_data. Length 14 at max_sfb 1
 * covers the first band. Length 9 at max_sfb 6 covers sfb 5. */
static void frame_960_tns_short_ltp(void) {
    static const unsigned band[][4] = {{1u, 14u, 0u, 8u}, {6u, 9u, 5u, 2u}};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    for (unsigned i = 0; i < 2u; i++) {
        const unsigned max_sfb = band[i][0];
        const unsigned length = band[i][1];
        const unsigned silent = band[i][2];
        const unsigned quads = band[i][3];
        Bits pred = {0}, plain = {0}, off = {0};
        float a[960], b[960], wide_pcm[1024];
        window_bits(&pred, 2, max_sfb, 0x7f);
        head_tns_short_ltp(&pred, length, 2, 1024, 0, 0xffu);
        if (silent) upper_body(&pred, 2, silent, quads, 100);
        else scalable_body(&pred, 2, quads, 100);
        window_bits(&plain, 2, max_sfb, 0x7f);
        head_tns_short(&plain, length, 2);
        if (silent) upper_body(&plain, 2, silent, quads, 100);
        else scalable_body(&plain, 2, quads, 100);
        window_bits(&off, 2, max_sfb, 0x7f);
        head_tns_short_ltp(&off, length, 2, 1024, 0, 0);
        if (silent) upper_body(&off, 2, silent, quads, 100);
        else scalable_body(&off, 2, quads, 100);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
        assert(any_nonzero(a, 960));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) != 0);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
            assert(memcmp(a, b, sizeof a) == 0);
        }
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, pred.bytes, nbytes(&pred), &wide, wide_pcm, &why) == 1);
        assert(memcmp(a, wide_pcm, sizeof a) != 0);
        {
            SautiAacScalableConfig pair = mono_cfg();
            Bits both = {0}, quiet = {0};
            float stereo_pcm[1920], plain_pcm[1920];
            pair.channels = 2;
            pair.frame960 = 1;
            window_bits(&both, 2, max_sfb, 0x7f);
            put(&both, 2, 0);
            head_tns_short_ltp(&both, length, 2, 1024, 0, 0xffu);
            head_tns_short_ltp(&both, length, 1, 1024, 0, 0xffu);
            if (silent) {
                upper_body(&both, 2, silent, quads, 100);
                upper_body(&both, 2, silent, quads, 70);
            } else {
                scalable_body(&both, 2, quads, 100);
                scalable_body(&both, 2, quads, 70);
            }
            window_bits(&quiet, 2, max_sfb, 0x7f);
            put(&quiet, 2, 0);
            head_tns_short(&quiet, length, 2);
            head_tns_short(&quiet, length, 1);
            if (silent) {
                upper_body(&quiet, 2, silent, quads, 100);
                upper_body(&quiet, 2, silent, quads, 70);
            } else {
                scalable_body(&quiet, 2, quads, 100);
                scalable_body(&quiet, 2, quads, 70);
            }
            assert(sauti_aac_scalable_init(&st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&other, 2, 4, 0));
            assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
            assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) == 0);
            assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
            assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) != 0);
        }
    }
}
/* One ltp_long_used flag. used_sfb == max_sfb clears every flag. */
static void head_ltp_band(Bits *b, unsigned lag, unsigned coef, unsigned max_sfb, unsigned used_sfb) {
    put(b, 1, 0);
    put(b, 1, 1);
    put(b, 11, lag);
    put(b, 3, coef);
    for (unsigned sfb = 0; sfb < max_sfb; sfb++)
        put(b, 1, sfb == used_sfb ? 1u : 0u);
}
/* Long-window LTP on 960 bands above the first. An empty buffer makes
 * frame 0 the same PCM as the frame without ltp_data. max_sfb 40 is the
 * last band this payload can name. */
static void frame_960_ltp_upper(void) {
    static const unsigned band[][3] = {{11u, 10u, 2u}, {40u, 39u, 8u}};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    for (unsigned i = 0; i < 2u; i++) {
        const unsigned max_sfb = band[i][0];
        const unsigned silent = band[i][1];
        const unsigned quads = band[i][2];
        Bits pred = {0}, plain = {0}, off = {0};
        float a[960], b[960];
        window_bits(&pred, 0, max_sfb, 0);
        head_ltp_band(&pred, 960, 0, max_sfb, silent);
        upper_body(&pred, 0, silent, quads, 100);
        window_bits(&plain, 0, max_sfb, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, silent, quads, 100);
        window_bits(&off, 0, max_sfb, 0);
        head_ltp_band(&off, 960, 0, max_sfb, max_sfb);
        upper_body(&off, 0, silent, quads, 100);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) == 0);
        assert(any_nonzero(a, 960));
        assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
        assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
        assert(memcmp(a, b, sizeof a) != 0);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st, off.bytes, nbytes(&off), &cfg, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, plain.bytes, nbytes(&plain), &cfg, b, &why) == 1);
            assert(memcmp(a, b, sizeof a) == 0);
        }
        {
            SautiAacScalableConfig pair = mono_cfg();
            Bits both = {0}, quiet = {0};
            float stereo_pcm[1920], plain_pcm[1920];
            pair.channels = 2;
            pair.frame960 = 1;
            window_bits(&both, 0, max_sfb, 0);
            put(&both, 2, 0);
            head_ltp_band(&both, 960, 0, max_sfb, silent);
            head_ltp_band(&both, 960, 0, max_sfb, silent);
            upper_body(&both, 0, silent, quads, 100);
            upper_body(&both, 0, silent, quads, 70);
            window_bits(&quiet, 0, max_sfb, 0);
            put(&quiet, 2, 0);
            scalable_channel_head(&quiet, 0);
            scalable_channel_head(&quiet, 0);
            upper_body(&quiet, 0, silent, quads, 100);
            upper_body(&quiet, 0, silent, quads, 70);
            assert(sauti_aac_scalable_init(&st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&other, 2, 4, 0));
            assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
            assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) == 0);
            assert(memcmp(stereo_pcm, stereo_pcm + 960, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&st, both.bytes, nbytes(&both), &pair, stereo_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, quiet.bytes, nbytes(&quiet), &pair, plain_pcm, &why) == 1);
            assert(memcmp(stereo_pcm, plain_pcm, sizeof stereo_pcm) != 0);
        }
    }
}
/* Two layers and an FSS step on a 960 frame. Spectra add before one filterbank.
 * The same bits decoded as 1024 differ. Bands here are shared with that table. */
static void frame_960_layers(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState st, other, side;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[2];
    size_t len[2];
    cfg.frame960 = 1;
    {
        Bits low = {0}, ext = {0}, high = {0}, silent = {0};
        float got[960], base_pcm[960], ext_pcm[960], want[960], wide_pcm[1024];
        window_bits(&low, 0, 1, 0);
        scalable_channel_head(&low, 0);
        scalable_body(&low, 0, 1, 100);
        high_band(&ext, 0, 80, 1);
        high_band(&high, 0, 80, 0);
        au[0] = low.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&low);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, low.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, high.bytes, nbytes(&high), &cfg, ext_pcm, &why) == 1);
            add_pcm(want, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, wide_pcm, sizeof got) != 0);
        put(&silent, 6, 0);
        scalable_body(&silent, 0, 0, 0);
        au[1] = silent.bytes;
        len[1] = nbytes(&silent);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, low.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        Bits a = {0}, b = {0}, bext = {0};
        float got[960], fa[960], fb[960], want[960], wide_pcm[1024];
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
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, a.bytes, len[0], &cfg, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, b.bytes, nbytes(&b), &cfg, fb, &why) == 1);
            add_pcm(want, fa, fb, 960);
            assert(near_pcm(got, want, 960));
            assert(any_nonzero(got, 960));
        }
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, wide_pcm, sizeof got) != 0);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits base = {0}, hi = {0}, hi_main = {0};
        float got[1920], fa[1920], fb[1920], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        wide.channels = 2;
        window_bits(&base, 0, 1, 0);
        put(&base, 2, 0);
        scalable_channel_head(&base, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        scalable_body(&base, 0, 1, 100);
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
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &pair, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, hi_main.bytes, nbytes(&hi_main), &pair, fb, &why) == 1);
            add_pcm(want, fa, fb, 1920);
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &pair, got, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
        assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        Bits base = {0}, add = {0}, as_main = {0}, ms = {0}, as_ms = {0}, a = {0}, b = {0}, main = {0};
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        mono.frame960 = 1;
        wide.channels = 2;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 1, 100);
        scalable_body(&add, 0, 1, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 1, 100);
        scalable_body(&as_main, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
        }
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
        assert(sauti_aac_scalable_decode_fss(&other, au, len, 2, 1, &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 1, 100);
        scalable_body(&ms, 0, 1, 70);
        window_bits(&as_ms, 0, 1, 0);
        put(&as_ms, 2, 2);
        scalable_channel_head(&as_ms, 0);
        scalable_channel_head(&as_ms, 0);
        scalable_body(&as_ms, 0, 1, 100);
        scalable_body(&as_ms, 0, 1, 70);
        au[1] = ms.bytes;
        len[1] = nbytes(&ms);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, as_ms.bytes, nbytes(&as_ms), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + side_pcm[i];
                want[960u + i] = one[960u + i] + side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
        }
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
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, main.bytes, nbytes(&main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, a.bytes, len[0], &mono, side_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i] + 2.0f * side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) == 0);
            assert(any_nonzero(got, 1920));
        }
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
        assert(sauti_aac_scalable_decode_fss(&other, au, len, 2, 1, &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
    }
}
/* Last band of a two-layer 960 stack. Lines 928..960 and short 112..120 are
 * not a 1024 frame. Spectra add before one filterbank. Mask 2 on the
 * extension leaves band 0 independent; a full frame with mask 2 and a zero
 * band 0 is the same sum, because mid/side of zeros is zero. */
static void frame_960_stack_tail(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState st, other, side;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[2];
    size_t len[2];
    cfg.frame960 = 1;
    {
        Bits low = {0}, ext = {0}, high = {0};
        float got[960], base_pcm[960], ext_pcm[960], want[960];
        window_bits(&low, 0, 1, 0);
        scalable_channel_head(&low, 0);
        scalable_body(&low, 0, 1, 100);
        put(&ext, 6, 49);
        upper_body(&ext, 0, 48, 8, 80);
        window_bits(&high, 0, 49, 0);
        scalable_channel_head(&high, 0);
        upper_body(&high, 0, 48, 8, 80);
        au[0] = low.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&low);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, low.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, high.bytes, nbytes(&high), &cfg, ext_pcm, &why) == 1);
            add_pcm(want, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits a = {0}, bext = {0}, full = {0};
        float got[960], fa[960], fb[960], want[960];
        window_bits(&a, 2, 1, 0x7f);
        scalable_channel_head(&a, 0);
        scalable_body(&a, 2, 8, 100);
        put(&bext, 4, 14);
        upper_body(&bext, 2, 13, 2, 70);
        window_bits(&full, 2, 14, 0x7f);
        scalable_channel_head(&full, 0);
        upper_body(&full, 2, 13, 2, 70);
        au[0] = a.bytes;
        au[1] = bext.bytes;
        len[0] = nbytes(&a);
        len[1] = nbytes(&bext);
        assert(sauti_aac_scalable_init(&st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_init(&side, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, a.bytes, len[0], &cfg, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, full.bytes, nbytes(&full), &cfg, fb, &why) == 1);
            add_pcm(want, fa, fb, 960);
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, fa, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits base = {0}, hi = {0}, full = {0};
        float got[1920], fa[1920], fb[1920], want[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&base, 0, 1, 0);
        put(&base, 2, 0);
        scalable_channel_head(&base, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        scalable_body(&base, 0, 1, 100);
        put(&hi, 6, 49);
        put(&hi, 2, 0);
        upper_body(&hi, 0, 48, 8, 100);
        upper_body(&hi, 0, 48, 8, 70);
        window_bits(&full, 0, 49, 0);
        put(&full, 2, 0);
        scalable_channel_head(&full, 0);
        scalable_channel_head(&full, 0);
        upper_body(&full, 0, 48, 8, 100);
        upper_body(&full, 0, 48, 8, 70);
        au[0] = base.bytes;
        au[1] = hi.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&hi);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &pair, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, full.bytes, nbytes(&full), &pair, fb, &why) == 1);
            add_pcm(want, fa, fb, 1920);
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        hi = (Bits){0};
        full = (Bits){0};
        put(&hi, 6, 49);
        put(&hi, 2, 2);
        upper_body(&hi, 0, 48, 8, 100);
        upper_body(&hi, 0, 48, 8, 70);
        window_bits(&full, 0, 49, 0);
        put(&full, 2, 2);
        scalable_channel_head(&full, 0);
        scalable_channel_head(&full, 0);
        upper_body(&full, 0, 48, 8, 100);
        upper_body(&full, 0, 48, 8, 70);
        au[1] = hi.bytes;
        len[1] = nbytes(&hi);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &pair, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, full.bytes, nbytes(&full), &pair, fb, &why) == 1);
            add_pcm(want, fa, fb, 1920);
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        Bits base = {0}, hi = {0}, full = {0};
        float got[1920], fa[1920], fb[1920], want[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        window_bits(&base, 2, 1, 0x7f);
        put(&base, 2, 0);
        scalable_channel_head(&base, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 2, 8, 100);
        scalable_body(&base, 2, 8, 100);
        put(&hi, 4, 14);
        put(&hi, 2, 0);
        upper_body(&hi, 2, 13, 2, 100);
        upper_body(&hi, 2, 13, 2, 70);
        window_bits(&full, 2, 14, 0x7f);
        put(&full, 2, 0);
        scalable_channel_head(&full, 0);
        scalable_channel_head(&full, 0);
        upper_body(&full, 2, 13, 2, 100);
        upper_body(&full, 2, 13, 2, 70);
        au[0] = base.bytes;
        au[1] = hi.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&hi);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &pair, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, full.bytes, nbytes(&full), &pair, fb, &why) == 1);
            add_pcm(want, fa, fb, 1920);
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        hi = (Bits){0};
        full = (Bits){0};
        put(&hi, 4, 14);
        put(&hi, 2, 2);
        upper_body(&hi, 2, 13, 2, 100);
        upper_body(&hi, 2, 13, 2, 70);
        window_bits(&full, 2, 14, 0x7f);
        put(&full, 2, 2);
        scalable_channel_head(&full, 0);
        scalable_channel_head(&full, 0);
        upper_body(&full, 2, 13, 2, 100);
        upper_body(&full, 2, 13, 2, 70);
        au[1] = hi.bytes;
        len[1] = nbytes(&hi);
        assert(sauti_aac_scalable_init(&st, 2, 4, 0));
        assert(sauti_aac_scalable_init(&other, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&st, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &pair, fa, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, full.bytes, nbytes(&full), &pair, fb, &why) == 1);
            add_pcm(want, fa, fb, 1920);
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
        }
    }
}
/* Dwie ramki osmiu warstw przy wspolnej historii. Jeden obcy indeks. */
static void eq_stack8_rate(SautiAacScalableState *home, SautiAacScalableState *other,
                           const uint8_t *const *au, const size_t *len,
                           const SautiAacScalableConfig *cfg, unsigned rate,
                           unsigned samples) {
    SautiAacScalableConfig alt = *cfg;
    float h[2048], p[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    alt.rate_index = rate;
    assert(samples == 960u || samples == 1024u || samples == 1920u || samples == 2048u);
    assert(sauti_aac_scalable_init(home, cfg->channels, cfg->rate_index, 0));
    assert(sauti_aac_scalable_init(other, cfg->channels, rate, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(home, au, len, 8, cfg, h, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(other, au, len, 8, &alt, p, &why) == 1);
        assert(memcmp(h, p, samples * sizeof(float)) == 0);
    }
}
/* Ramka 1024 rozni sie od ramki 960 na obu ramkach. */
static void ne_stack8_1024(SautiAacScalableState *narrow, SautiAacScalableState *wide_st,
                           const uint8_t *const *au, const size_t *len,
                           const SautiAacScalableConfig *cfg) {
    SautiAacScalableConfig wide = *cfg;
    float h[2048], p[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    wide.frame960 = 0;
    assert(sauti_aac_scalable_init(narrow, cfg->channels, cfg->rate_index, 0));
    assert(sauti_aac_scalable_init(wide_st, cfg->channels, cfg->rate_index, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(narrow, au, len, 8, cfg, h, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(wide_st, au, len, 8, &wide, p, &why) == 1);
        assert(memcmp(h, p, 960u * sizeof(float)) != 0);
        if (cfg->channels == 2u)
            assert(memcmp(h + 960, p + 1024, 960u * sizeof(float)) != 0);
    }
}
/* Osiem warstw przy 64 kHz, bez LTP i bez TNS.
 * Pierwsze pasmo to linie 0..4, jedna czworka, max_sfb 1.
 * Okno krotkie ma grupowanie 0x7f i osiem czworek.
 * Maska 0. Stos jest suma osmiu osobnych warstw.
 * PCM jest bitowo rowne indeksom 4, 0, 1, 3 i 5
 * na obu ramkach, w mono i w stereu maski 0. */
static void frame_960_stack8_64(void) {
    static const unsigned left_g[8] = {100u, 90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned right_g[8] = {115u, 105u, 95u, 85u, 75u, 65u, 55u, 125u};
    static const unsigned rate[] = {4u, 0u, 1u, 3u, 5u};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    cfg.rate_index = 2;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig wide = cfg;
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        wide.frame960 = 0;
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], sequence, 1, grouping);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], width, 1);
            scalable_body(&layer[i], sequence, quads, left_g[i]);
            window_bits(&alone[i], sequence, 1, grouping);
            scalable_channel_head(&alone[i], 0);
            scalable_body(&alone[i], sequence, quads, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        ne_stack8_1024(&stack, &part[0], au, len, &cfg);
        for (unsigned i = 0; i < 5u; i++) {
            eq_stack8_rate(&stack, &part[0], au, len, &cfg, rate[i], 960u);
            eq_stack8_rate(&stack, &part[0], au, len, &wide, rate[i], 1024u);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            Bits layer[8], alone[8];
            float got[1920], one[1920], base_pcm[1920], want[1920];
            SautiAacScalableConfig wide = pair;
            const unsigned quads = sequence == 2u ? 8u : 1u;
            const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
            const unsigned width = sequence == 2u ? 4u : 6u;
            memset(layer, 0, sizeof layer);
            memset(alone, 0, sizeof alone);
            wide.frame960 = 0;
            for (unsigned i = 0; i < 8u; i++) {
                if (i == 0u) window_bits(&layer[i], sequence, 1, grouping);
                else put(&layer[i], width, 1);
                put(&layer[i], 2, 0);
                if (i == 0u) {
                    scalable_channel_head(&layer[i], 0);
                    scalable_channel_head(&layer[i], 0);
                }
                scalable_body(&layer[i], sequence, quads, left_g[i]);
                scalable_body(&layer[i], sequence, quads, right_g[i]);
                window_bits(&alone[i], sequence, 1, grouping);
                put(&alone[i], 2, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], sequence, quads, left_g[i]);
                scalable_body(&alone[i], sequence, quads, right_g[i]);
                au[i] = layer[i].bytes;
                len[i] = nbytes(&layer[i]);
            }
            assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
            for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                memset(want, 0, sizeof want);
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                for (unsigned i = 0; i < 8u; i++) {
                    assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                    if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                    for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                }
                assert(near_pcm(got, want, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            ne_stack8_1024(&stack, &part[0], au, len, &pair);
            for (unsigned i = 0; i < 5u; i++) {
                eq_stack8_rate(&stack, &part[0], au, len, &pair, rate[i], 1920u);
                eq_stack8_rate(&stack, &part[0], au, len, &wide, rate[i], 2048u);
            }
        }
    }
}
/* Osiem warstw przy 24 kHz, bez LTP i bez TNS.
 * Pierwsze pasmo to linie 0..4, jedna czworka, max_sfb 1.
 * Okno krotkie ma grupowanie 0x7f i osiem czworek.
 * Maska 0. Stos jest suma osmiu osobnych warstw.
 * Indeks 7 dzieli cala dluga i krotka tablice.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 24 kHz i 40..48 przy 44,1 kHz.
 * Z tablica 64 kHz i z tablica 96 kHz schodza sie przez linie 44.
 * Pasmo 12 ma 44..52 przy 24 kHz i 44..48 przy 64 kHz.
 * Krotkie krawedzie z 44,1 kHz schodza sie przez linie 20.
 * Pasmo 5 ma 20..24 przy 24 kHz i 20..28 przy 44,1 kHz.
 * PCM jest bitowo rowne indeksom 4, 0, 1, 3, 5 i 7
 * na obu ramkach, w mono i w stereu maski 0. */
static void frame_960_stack8_24(void) {
    static const unsigned left_g[8] = {100u, 90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned right_g[8] = {115u, 105u, 95u, 85u, 75u, 65u, 55u, 125u};
    static const unsigned rate[] = {4u, 0u, 1u, 3u, 5u, 7u};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    cfg.rate_index = 6;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig wide = cfg;
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        wide.frame960 = 0;
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], sequence, 1, grouping);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], width, 1);
            scalable_body(&layer[i], sequence, quads, left_g[i]);
            window_bits(&alone[i], sequence, 1, grouping);
            scalable_channel_head(&alone[i], 0);
            scalable_body(&alone[i], sequence, quads, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        ne_stack8_1024(&stack, &part[0], au, len, &cfg);
        for (unsigned i = 0; i < 6u; i++) {
            eq_stack8_rate(&stack, &part[0], au, len, &cfg, rate[i], 960u);
            eq_stack8_rate(&stack, &part[0], au, len, &wide, rate[i], 1024u);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            Bits layer[8], alone[8];
            float got[1920], one[1920], base_pcm[1920], want[1920];
            SautiAacScalableConfig wide = pair;
            const unsigned quads = sequence == 2u ? 8u : 1u;
            const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
            const unsigned width = sequence == 2u ? 4u : 6u;
            memset(layer, 0, sizeof layer);
            memset(alone, 0, sizeof alone);
            wide.frame960 = 0;
            for (unsigned i = 0; i < 8u; i++) {
                if (i == 0u) window_bits(&layer[i], sequence, 1, grouping);
                else put(&layer[i], width, 1);
                put(&layer[i], 2, 0);
                if (i == 0u) {
                    scalable_channel_head(&layer[i], 0);
                    scalable_channel_head(&layer[i], 0);
                }
                scalable_body(&layer[i], sequence, quads, left_g[i]);
                scalable_body(&layer[i], sequence, quads, right_g[i]);
                window_bits(&alone[i], sequence, 1, grouping);
                put(&alone[i], 2, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], sequence, quads, left_g[i]);
                scalable_body(&alone[i], sequence, quads, right_g[i]);
                au[i] = layer[i].bytes;
                len[i] = nbytes(&layer[i]);
            }
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                memset(want, 0, sizeof want);
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                for (unsigned i = 0; i < 8u; i++) {
                    assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                    if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                    for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                }
                assert(near_pcm(got, want, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            ne_stack8_1024(&stack, &part[0], au, len, &pair);
            for (unsigned i = 0; i < 6u; i++) {
                eq_stack8_rate(&stack, &part[0], au, len, &pair, rate[i], 1920u);
                eq_stack8_rate(&stack, &part[0], au, len, &wide, rate[i], 2048u);
            }
        }
    }
}
/* Osiem warstw przy 96 kHz, bez LTP i bez TNS.
 * Pierwsze pasmo to linie 0..4, jedna czworka, max_sfb 1.
 * Okno krotkie ma grupowanie 0x7f i osiem czworek.
 * Maska 0. Stos jest suma osmiu osobnych warstw.
 * Indeks 1 dzieli cala dluga i krotka tablice.
 * Indeks 2 dzieli cala krotka tablice.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 96 kHz i 40..48 przy 44,1 kHz.
 * Z tablica 64 kHz schodza sie przez linie 88.
 * Pasmo 19 ma 88..96 przy 96 kHz i 88..100 przy 64 kHz.
 * Z tablica 24 kHz schodza sie przez linie 44.
 * Pasmo 12 ma 44..48 przy 96 kHz i 44..52 przy 24 kHz.
 * Krotkie krawedzie z 44,1 kHz schodza sie przez linie 20.
 * Pasmo 5 ma 20..24 przy 96 kHz i 20..28 przy 44,1 kHz.
 * Krotka tablica 24 kHz schodzi sie przez linie 24.
 * Pasmo 6 ma 24..32 przy 96 kHz i 24..28 przy 24 kHz.
 * PCM jest bitowo rowne indeksom 4, 1, 2, 3, 5, 6 i 7
 * na obu ramkach, w mono i w stereu maski 0. */
static void frame_960_stack8_96(void) {
    static const unsigned left_g[8] = {100u, 90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned right_g[8] = {115u, 105u, 95u, 85u, 75u, 65u, 55u, 125u};
    static const unsigned rate[] = {4u, 1u, 2u, 3u, 5u, 6u, 7u};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    cfg.rate_index = 0;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig wide = cfg;
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        wide.frame960 = 0;
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], sequence, 1, grouping);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], width, 1);
            scalable_body(&layer[i], sequence, quads, left_g[i]);
            window_bits(&alone[i], sequence, 1, grouping);
            scalable_channel_head(&alone[i], 0);
            scalable_body(&alone[i], sequence, quads, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        ne_stack8_1024(&stack, &part[0], au, len, &cfg);
        for (unsigned i = 0; i < 7u; i++) {
            eq_stack8_rate(&stack, &part[0], au, len, &cfg, rate[i], 960u);
            eq_stack8_rate(&stack, &part[0], au, len, &wide, rate[i], 1024u);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 0;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            Bits layer[8], alone[8];
            float got[1920], one[1920], base_pcm[1920], want[1920];
            SautiAacScalableConfig wide = pair;
            const unsigned quads = sequence == 2u ? 8u : 1u;
            const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
            const unsigned width = sequence == 2u ? 4u : 6u;
            memset(layer, 0, sizeof layer);
            memset(alone, 0, sizeof alone);
            wide.frame960 = 0;
            for (unsigned i = 0; i < 8u; i++) {
                if (i == 0u) window_bits(&layer[i], sequence, 1, grouping);
                else put(&layer[i], width, 1);
                put(&layer[i], 2, 0);
                if (i == 0u) {
                    scalable_channel_head(&layer[i], 0);
                    scalable_channel_head(&layer[i], 0);
                }
                scalable_body(&layer[i], sequence, quads, left_g[i]);
                scalable_body(&layer[i], sequence, quads, right_g[i]);
                window_bits(&alone[i], sequence, 1, grouping);
                put(&alone[i], 2, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], sequence, quads, left_g[i]);
                scalable_body(&alone[i], sequence, quads, right_g[i]);
                au[i] = layer[i].bytes;
                len[i] = nbytes(&layer[i]);
            }
            assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
            for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 0, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                memset(want, 0, sizeof want);
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                for (unsigned i = 0; i < 8u; i++) {
                    assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                    if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                    for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                }
                assert(near_pcm(got, want, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            ne_stack8_1024(&stack, &part[0], au, len, &pair);
            for (unsigned i = 0; i < 7u; i++) {
                eq_stack8_rate(&stack, &part[0], au, len, &pair, rate[i], 1920u);
                eq_stack8_rate(&stack, &part[0], au, len, &wide, rate[i], 2048u);
            }
        }
    }
}
/* Eight layers on a 960 frame, first band only. That band shares its edges
 * with the 1024 table; the filterbank length still differs. Spectra add
 * before one filterbank. */
static void frame_960_stack8(void) {
    static const unsigned left_g[8] = {100, 90, 80, 70, 60, 50, 40, 110};
    static const unsigned right_g[8] = {115, 105, 95, 85, 75, 65, 55, 125};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960], wide_pcm[1024];
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], sequence, 1, grouping);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], width, 1);
            scalable_body(&layer[i], sequence, quads, left_g[i]);
            window_bits(&alone[i], sequence, 1, grouping);
            scalable_channel_head(&alone[i], 0);
            scalable_body(&alone[i], sequence, quads, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&part[0], 1, 4, 0));
        assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(&part[0], au, len, 8, &wide, wide_pcm, &why) == 1);
        assert(memcmp(got, wide_pcm, sizeof got) != 0);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        wide.channels = 2;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            Bits layer[8], alone[8];
            float got[1920], one[1920], base_pcm[1920], want[1920], wide_pcm[2048];
            memset(layer, 0, sizeof layer);
            memset(alone, 0, sizeof alone);
            const unsigned quads = sequence == 2u ? 8u : 1u;
            const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
            const unsigned width = sequence == 2u ? 4u : 6u;
            for (unsigned i = 0; i < 8u; i++) {
                if (i == 0u) window_bits(&layer[i], sequence, 1, grouping);
                else put(&layer[i], width, 1);
                put(&layer[i], 2, 0);
                if (i == 0u) {
                    scalable_channel_head(&layer[i], 0);
                    scalable_channel_head(&layer[i], 0);
                }
                scalable_body(&layer[i], sequence, quads, left_g[i]);
                scalable_body(&layer[i], sequence, quads, right_g[i]);
                window_bits(&alone[i], sequence, 1, grouping);
                put(&alone[i], 2, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], sequence, quads, left_g[i]);
                scalable_body(&alone[i], sequence, quads, right_g[i]);
                au[i] = layer[i].bytes;
                len[i] = nbytes(&layer[i]);
            }
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                memset(want, 0, sizeof want);
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                for (unsigned i = 0; i < 8u; i++) {
                    assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                    if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                    for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                }
                assert(near_pcm(got, want, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&part[0], 2, 4, 0));
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&part[0], au, len, 8, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
        }
    }
}
/* Eight layers. Layer 0 is the first band. Seven extensions carry only the
 * last 960 band, which is not a 1024 frame. Mask 2 leaves band 0 independent. */
static void frame_960_stack8_tail(void) {
    static const unsigned ext_l[7] = {90, 80, 70, 60, 50, 40, 110};
    static const unsigned ext_r[7] = {105, 95, 85, 75, 65, 55, 125};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960];
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned tail_quads = sequence == 2u ? 2u : 8u;
        const unsigned silent = sequence == 2u ? 13u : 48u;
        const unsigned max_sfb = sequence == 2u ? 14u : 49u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        window_bits(&layer[0], sequence, 1, grouping);
        scalable_channel_head(&layer[0], 0);
        scalable_body(&layer[0], sequence, quads, 100);
        window_bits(&alone[0], sequence, 1, grouping);
        scalable_channel_head(&alone[0], 0);
        scalable_body(&alone[0], sequence, quads, 100);
        for (unsigned i = 1; i < 8u; i++) {
            put(&layer[i], width, max_sfb);
            upper_body(&layer[i], sequence, silent, tail_quads, ext_l[i - 1u]);
            window_bits(&alone[i], sequence, max_sfb, grouping);
            scalable_channel_head(&alone[i], 0);
            upper_body(&alone[i], sequence, silent, tail_quads, ext_l[i - 1u]);
        }
        for (unsigned i = 0; i < 8u; i++) {
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            for (unsigned mask = 0; mask < 3u; mask += 2u) {
                Bits layer[8], alone[8];
                float got[1920], one[1920], base_pcm[1920], want[1920];
                const unsigned quads = sequence == 2u ? 8u : 1u;
                const unsigned tail_quads = sequence == 2u ? 2u : 8u;
                const unsigned silent = sequence == 2u ? 13u : 48u;
                const unsigned max_sfb = sequence == 2u ? 14u : 49u;
                const unsigned width = sequence == 2u ? 4u : 6u;
                const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
                memset(layer, 0, sizeof layer);
                memset(alone, 0, sizeof alone);
                window_bits(&layer[0], sequence, 1, grouping);
                put(&layer[0], 2, 0);
                scalable_channel_head(&layer[0], 0);
                scalable_channel_head(&layer[0], 0);
                scalable_body(&layer[0], sequence, quads, 100);
                scalable_body(&layer[0], sequence, quads, 100);
                window_bits(&alone[0], sequence, 1, grouping);
                put(&alone[0], 2, 0);
                scalable_channel_head(&alone[0], 0);
                scalable_channel_head(&alone[0], 0);
                scalable_body(&alone[0], sequence, quads, 100);
                scalable_body(&alone[0], sequence, quads, 100);
                for (unsigned i = 1; i < 8u; i++) {
                    put(&layer[i], width, max_sfb);
                    put(&layer[i], 2, mask);
                    upper_body(&layer[i], sequence, silent, tail_quads, ext_l[i - 1u]);
                    upper_body(&layer[i], sequence, silent, tail_quads, ext_r[i - 1u]);
                    window_bits(&alone[i], sequence, max_sfb, grouping);
                    put(&alone[i], 2, mask);
                    scalable_channel_head(&alone[i], 0);
                    scalable_channel_head(&alone[i], 0);
                    upper_body(&alone[i], sequence, silent, tail_quads, ext_l[i - 1u]);
                    upper_body(&alone[i], sequence, silent, tail_quads, ext_r[i - 1u]);
                }
                for (unsigned i = 0; i < 8u; i++) {
                    au[i] = layer[i].bytes;
                    len[i] = nbytes(&layer[i]);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
                for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    memset(want, 0, sizeof want);
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                    for (unsigned i = 0; i < 8u; i++) {
                        assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                        if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                        for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                    }
                    assert(near_pcm(got, want, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                    assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                    assert(any_nonzero(got, 1920));
                }
            }
        }
    }
}
/* Osiem warstw na ostatnim pasmie ramki 960 przy 64 kHz, bez LTP i bez TNS.
 * Warstwa 0 niesie pierwsze pasmo, linie 0..4, jedna czworka, max_sfb 1.
 * Rozszerzenia niosa tylko ostatnie pasmo.
 * Dlugie ostatnie pasmo to linie 944..960, cztery czworki, max_sfb 46.
 * Krotkie ostatnie pasmo to linie 92..120, siedem czworek na okno, max_sfb 12.
 * Indeksy 0 i 1 dziela cala krotka tablice.
 * Krotkie PCM jest bitowo rowne indeksom 0 i 1.
 * Dlugie ostatnie pasmo jest tylko przy indeksie 2.
 * Ramka 1024 dluga w mono ma pasmo 944..984. Szesc zer dopelnienia
 * bajtu czyta sie jako ciche czworki i PCM rozni sie od ramki 960.
 * Krotka ramka 1024 oraz stereo sa odrzucane. */
static void frame_960_stack8_64_tail(void) {
    static const unsigned ext_l[7] = {90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned ext_r[7] = {105u, 95u, 85u, 75u, 65u, 55u, 125u};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    cfg.rate_index = 2;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960];
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned tail_quads = sequence == 2u ? 7u : 4u;
        const unsigned silent = sequence == 2u ? 11u : 45u;
        const unsigned max_sfb = sequence == 2u ? 12u : 46u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        window_bits(&layer[0], sequence, 1, grouping);
        scalable_channel_head(&layer[0], 0);
        scalable_body(&layer[0], sequence, quads, 100);
        window_bits(&alone[0], sequence, 1, grouping);
        scalable_channel_head(&alone[0], 0);
        scalable_body(&alone[0], sequence, quads, 100);
        for (unsigned i = 1; i < 8u; i++) {
            put(&layer[i], width, max_sfb);
            upper_body(&layer[i], sequence, silent, tail_quads, ext_l[i - 1u]);
            window_bits(&alone[i], sequence, max_sfb, grouping);
            scalable_channel_head(&alone[i], 0);
            upper_body(&alone[i], sequence, silent, tail_quads, ext_l[i - 1u]);
        }
        for (unsigned i = 0; i < 8u; i++) {
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        if (sequence == 0u) ne_stack8_1024(&stack, &part[0], au, len, &cfg);
        else {
            SautiAacScalableConfig wide = cfg;
            float junk[1024];
            wide.frame960 = 0;
            assert(sauti_aac_scalable_init(&part[0], 1, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&part[0], au, len, 8, &wide, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
        if (sequence == 2u) {
            eq_stack8_rate(&stack, &part[0], au, len, &cfg, 0u, 960u);
            eq_stack8_rate(&stack, &part[0], au, len, &cfg, 1u, 960u);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            float mask0[2][1920];
            for (unsigned mask = 0; mask < 3u; mask += 2u) {
                Bits layer[8], alone[8];
                float got[1920], one[1920], base_pcm[1920], want[1920];
                const unsigned quads = sequence == 2u ? 8u : 1u;
                const unsigned tail_quads = sequence == 2u ? 7u : 4u;
                const unsigned silent = sequence == 2u ? 11u : 45u;
                const unsigned max_sfb = sequence == 2u ? 12u : 46u;
                const unsigned width = sequence == 2u ? 4u : 6u;
                const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
                memset(layer, 0, sizeof layer);
                memset(alone, 0, sizeof alone);
                window_bits(&layer[0], sequence, 1, grouping);
                put(&layer[0], 2, 0);
                scalable_channel_head(&layer[0], 0);
                scalable_channel_head(&layer[0], 0);
                scalable_body(&layer[0], sequence, quads, 100);
                scalable_body(&layer[0], sequence, quads, 100);
                window_bits(&alone[0], sequence, 1, grouping);
                put(&alone[0], 2, 0);
                scalable_channel_head(&alone[0], 0);
                scalable_channel_head(&alone[0], 0);
                scalable_body(&alone[0], sequence, quads, 100);
                scalable_body(&alone[0], sequence, quads, 100);
                for (unsigned i = 1; i < 8u; i++) {
                    put(&layer[i], width, max_sfb);
                    put(&layer[i], 2, mask);
                    upper_body(&layer[i], sequence, silent, tail_quads, ext_l[i - 1u]);
                    upper_body(&layer[i], sequence, silent, tail_quads, ext_r[i - 1u]);
                    window_bits(&alone[i], sequence, max_sfb, grouping);
                    put(&alone[i], 2, mask);
                    scalable_channel_head(&alone[i], 0);
                    scalable_channel_head(&alone[i], 0);
                    upper_body(&alone[i], sequence, silent, tail_quads, ext_l[i - 1u]);
                    upper_body(&alone[i], sequence, silent, tail_quads, ext_r[i - 1u]);
                }
                for (unsigned i = 0; i < 8u; i++) {
                    au[i] = layer[i].bytes;
                    len[i] = nbytes(&layer[i]);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
                for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 2, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    memset(want, 0, sizeof want);
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                    for (unsigned i = 0; i < 8u; i++) {
                        assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                        if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                        for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                    }
                    assert(near_pcm(got, want, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                    assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                    assert(any_nonzero(got, 1920));
                    if (mask == 0u) memcpy(mask0[frame], got, sizeof got);
                    else assert(memcmp(got, mask0[frame], sizeof got) != 0);
                }
                {
                    SautiAacScalableConfig wide = pair;
                    float junk[2048];
                    wide.frame960 = 0;
                    assert(sauti_aac_scalable_init(&part[0], 2, 2, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&part[0], au, len, 8, &wide, junk, &why) == 0);
                        assert(why == SAUTI_AAC_SCALABLE_BAD);
                    }
                }
                if (sequence == 2u) {
                    eq_stack8_rate(&stack, &part[0], au, len, &pair, 0u, 1920u);
                    eq_stack8_rate(&stack, &part[0], au, len, &pair, 1u, 1920u);
                }
            }
        }
    }
}

/* Osiem warstw na ostatnim pasmie ramki 960 przy 24 kHz, bez LTP i bez TNS.
 * Warstwa 0 niesie pierwsze pasmo, linie 0..4, jedna czworka, max_sfb 1.
 * Rozszerzenia niosa tylko ostatnie pasmo.
 * Dlugie ostatnie pasmo to linie 896..960, szesnascie czworek, max_sfb 46.
 * Krotkie ostatnie pasmo to linie 108..120, trzy czworki na okno, max_sfb 15.
 * Indeks 7 dzieli cala dluga i krotka tablice.
 * PCM jest bitowo rowne indeksowi 7.
 * Ramka 1024 dluga ma to samo pasmo 896..960 i rozni sie od ramki 960.
 * Krotka ramka 1024 jest odrzucana. */
static void frame_960_stack8_24_tail(void) {
    static const unsigned ext_l[7] = {90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned ext_r[7] = {105u, 95u, 85u, 75u, 65u, 55u, 125u};
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, part[8];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    const uint8_t *au[8];
    size_t len[8];
    cfg.frame960 = 1;
    cfg.rate_index = 6;
    for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
        Bits layer[8], alone[8];
        float got[960], one[960], base_pcm[960], want[960];
        const unsigned quads = sequence == 2u ? 8u : 1u;
        const unsigned tail_quads = sequence == 2u ? 3u : 16u;
        const unsigned silent = sequence == 2u ? 14u : 45u;
        const unsigned max_sfb = sequence == 2u ? 15u : 46u;
        const unsigned width = sequence == 2u ? 4u : 6u;
        const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        window_bits(&layer[0], sequence, 1, grouping);
        scalable_channel_head(&layer[0], 0);
        scalable_body(&layer[0], sequence, quads, 100);
        window_bits(&alone[0], sequence, 1, grouping);
        scalable_channel_head(&alone[0], 0);
        scalable_body(&alone[0], sequence, quads, 100);
        for (unsigned i = 1; i < 8u; i++) {
            put(&layer[i], width, max_sfb);
            upper_body(&layer[i], sequence, silent, tail_quads, ext_l[i - 1u]);
            window_bits(&alone[i], sequence, max_sfb, grouping);
            scalable_channel_head(&alone[i], 0);
            upper_body(&alone[i], sequence, silent, tail_quads, ext_l[i - 1u]);
        }
        for (unsigned i = 0; i < 8u; i++) {
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        eq_stack8_rate(&stack, &part[0], au, len, &cfg, 7u, 960u);
        if (sequence == 0u) {
            SautiAacScalableConfig wide = cfg;
            wide.frame960 = 0;
            ne_stack8_1024(&stack, &part[0], au, len, &cfg);
            eq_stack8_rate(&stack, &part[0], au, len, &wide, 7u, 1024u);
        } else {
            SautiAacScalableConfig wide = cfg;
            float junk[1024];
            wide.frame960 = 0;
            assert(sauti_aac_scalable_init(&part[0], 1, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&part[0], au, len, 8, &wide, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned sequence = 0; sequence < 3u; sequence += 2u) {
            float mask0[2][1920];
            for (unsigned mask = 0; mask < 3u; mask += 2u) {
                Bits layer[8], alone[8];
                float got[1920], one[1920], base_pcm[1920], want[1920];
                const unsigned quads = sequence == 2u ? 8u : 1u;
                const unsigned tail_quads = sequence == 2u ? 3u : 16u;
                const unsigned silent = sequence == 2u ? 14u : 45u;
                const unsigned max_sfb = sequence == 2u ? 15u : 46u;
                const unsigned width = sequence == 2u ? 4u : 6u;
                const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
                memset(layer, 0, sizeof layer);
                memset(alone, 0, sizeof alone);
                window_bits(&layer[0], sequence, 1, grouping);
                put(&layer[0], 2, 0);
                scalable_channel_head(&layer[0], 0);
                scalable_channel_head(&layer[0], 0);
                scalable_body(&layer[0], sequence, quads, 100);
                scalable_body(&layer[0], sequence, quads, 100);
                window_bits(&alone[0], sequence, 1, grouping);
                put(&alone[0], 2, 0);
                scalable_channel_head(&alone[0], 0);
                scalable_channel_head(&alone[0], 0);
                scalable_body(&alone[0], sequence, quads, 100);
                scalable_body(&alone[0], sequence, quads, 100);
                for (unsigned i = 1; i < 8u; i++) {
                    put(&layer[i], width, max_sfb);
                    put(&layer[i], 2, mask);
                    upper_body(&layer[i], sequence, silent, tail_quads, ext_l[i - 1u]);
                    upper_body(&layer[i], sequence, silent, tail_quads, ext_r[i - 1u]);
                    window_bits(&alone[i], sequence, max_sfb, grouping);
                    put(&alone[i], 2, mask);
                    scalable_channel_head(&alone[i], 0);
                    scalable_channel_head(&alone[i], 0);
                    upper_body(&alone[i], sequence, silent, tail_quads, ext_l[i - 1u]);
                    upper_body(&alone[i], sequence, silent, tail_quads, ext_r[i - 1u]);
                }
                for (unsigned i = 0; i < 8u; i++) {
                    au[i] = layer[i].bytes;
                    len[i] = nbytes(&layer[i]);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 6, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    memset(want, 0, sizeof want);
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
                    for (unsigned i = 0; i < 8u; i++) {
                        assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                        if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                        for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                    }
                    assert(near_pcm(got, want, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                    assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                    assert(any_nonzero(got, 1920));
                    if (mask == 0u) memcpy(mask0[frame], got, sizeof got);
                    else assert(memcmp(got, mask0[frame], sizeof got) != 0);
                }
                eq_stack8_rate(&stack, &part[0], au, len, &pair, 7u, 1920u);
                if (sequence == 0u) {
                    SautiAacScalableConfig wide = pair;
                    wide.frame960 = 0;
                    ne_stack8_1024(&stack, &part[0], au, len, &pair);
                    eq_stack8_rate(&stack, &part[0], au, len, &wide, 7u, 2048u);
                } else {
                    SautiAacScalableConfig wide = pair;
                    float junk[2048];
                    wide.frame960 = 0;
                    assert(sauti_aac_scalable_init(&part[0], 2, 6, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&part[0], au, len, 8, &wide, junk, &why) == 0);
                        assert(why == SAUTI_AAC_SCALABLE_BAD);
                    }
                }
            }
        }
    }
}

/* Widmo jednego albo dwoch pasm ksiazki 1, symbol 0, uklad 960. */
static void band_spec(unsigned sequence, unsigned bands, unsigned gain0, unsigned gain1,
                      float spec[1024]) {
    const unsigned idx = SAUTI_AAC_IDX(4u, SAUTI_AAC_LAYOUT_960);
    const unsigned stride = sequence == 2u ? 120u : 960u;
    const unsigned windows = sequence == 2u ? 8u : 1u;
    SautiAacIcsInfo ics;
    SautiAacSections sections;
    SautiAacScaleFactors factors;
    int32_t quant[1024];
    memset(&ics, 0, sizeof ics);
    memset(&sections, 0, sizeof sections);
    memset(&factors, 0, sizeof factors);
    memset(quant, 0, sizeof quant);
    ics.window_sequence = sequence;
    ics.max_sfb = bands;
    ics.group_count = 1;
    ics.group_length[0] = windows;
    ics.window_count = windows;
    sections.section_count = bands;
    sections.group_count = 1;
    sections.max_sfb = bands;
    sections.sections[0].codebook = 1;
    sections.sections[0].end_sfb = 1;
    factors.codebook[0][0] = 1;
    factors.value[0][0] = (int32_t)gain0;
    for (unsigned w = 0; w < windows; w++)
        for (unsigned k = 0; k < 4u; k++) quant[w * stride + k] = -1;
    if (bands == 2u) {
        sections.sections[1].first_sfb = 1;
        sections.sections[1].codebook = 1;
        sections.sections[1].end_sfb = 2;
        factors.codebook[0][1] = 1;
        factors.value[0][1] = (int32_t)gain1;
        for (unsigned w = 0; w < windows; w++)
            for (unsigned k = 4; k < 8u; k++) quant[w * stride + k] = -1;
    }
    assert(sauti_aac_lc_dequantize(quant, idx, &ics, &sections, &factors, spec));
}
/* Dwie ramki: odwrotne TNS, potem bank 960. pcm jest skala publiczna. */
static void synth_frames(unsigned sequence, unsigned max_sfb, unsigned length, int coef,
                         const float spec[1024], float *pcm) {
    const unsigned idx = SAUTI_AAC_IDX(4u, SAUTI_AAC_LAYOUT_960);
    const unsigned windows = sequence == 2u ? 8u : 1u;
    SautiAacLcSynthesis st;
    SautiAacIcsInfo ics;
    SautiAacTnsData tns;
    float raw[1024];
    memset(&ics, 0, sizeof ics);
    memset(&tns, 0, sizeof tns);
    ics.window_sequence = sequence;
    ics.max_sfb = max_sfb;
    ics.group_count = 1;
    ics.group_length[0] = windows;
    ics.window_count = windows;
    for (unsigned w = 0; w < windows; w++) {
        tns.filter_count[w] = 1;
        tns.filter[w][0].length = (uint8_t)length;
        tns.filter[w][0].order = 1;
        tns.filter[w][0].resolution = 3;
        tns.filter[w][0].coefficients[0] = (int8_t)coef;
    }
    assert(sauti_aac_lc_synthesis_init(&st, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_lc_synthesis_spectral(&st, &ics, &tns, idx, spec, raw));
        for (unsigned i = 0; i < 960u; i++) pcm[frame * 960u + i] = ldexpf(raw[i], -16);
    }
}
/* M/S tylko drugiego pasma: L = M + S, R = M - S. Pasmo 0 zostaje. */
static void ms_second_band(unsigned sequence, float left[1024], float right[1024]) {
    const unsigned stride = sequence == 2u ? 120u : 960u;
    const unsigned windows = sequence == 2u ? 8u : 1u;
    for (unsigned w = 0; w < windows; w++) {
        for (unsigned k = 4; k < 8u; k++) {
            const unsigned i = w * stride + k;
            const float mid = left[i];
            const float side = right[i];
            left[i] = mid + side;
            right[i] = mid - side;
        }
    }
}
static void put_tns_head(Bits *b, unsigned sequence, unsigned length, unsigned coef) {
    if (sequence == 2u) head_tns_short(b, length, coef);
    else head_tns(b, 1, length, coef);
}
static void put_max_sfb(Bits *b, unsigned sequence, unsigned max_sfb) {
    put(b, sequence == 2u ? 4u : 6u, max_sfb);
}
static unsigned first_quads(unsigned sequence) {
    return sequence == 2u ? 8u : 1u;
}
/* Jedno ciche pasmo ksiazki 0. Brak probek widma. */
static void silent_sfb(Bits *b, unsigned sequence) {
    put(b, 8, 0);
    put(b, 4, 0);
    put(b, sequence == 2u ? 3u : 5u, 1);
}
/* Odwrotne TNS stosu AAC-only bierze max_sfb ostatniej warstwy.
 * Rozszerzenie, ktore podnosi to pole, wchodzi w filtr.
 * Suma TNS samej bazy i osobnego rozszerzenia jest inna.
 * Ciche rozszerzenie o tym samym max_sfb zostaje przy jednej warstwie.
 * Ciche rozszerzenie z max_sfb 0 gasi filtr. */
static void tns_stack_mono(unsigned sequence, unsigned length, unsigned ext_gain) {
    const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableState stack, one, side, plain_st;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits base = {0}, ext = {0}, alone = {0}, plain = {0}, same = {0}, drop = {0};
    const uint8_t *au[2];
    size_t len[2];
    float got[960], base_pcm[960], ext_pcm[960], sum[960];
    float owned[1920], one_pcm[1920], plain_pcm[960], spec[1024], one_spec[1024];
    cfg.frame960 = 1;
    window_bits(&base, sequence, 1, grouping);
    put_tns_head(&base, sequence, length, 2);
    scalable_body(&base, sequence, first_quads(sequence), 100);
    window_bits(&plain, sequence, 1, grouping);
    scalable_channel_head(&plain, 0);
    scalable_body(&plain, sequence, first_quads(sequence), 100);
    put_max_sfb(&ext, sequence, 2);
    upper_body(&ext, sequence, 1, 1, ext_gain);
    high_band(&alone, sequence, ext_gain, 0);
    put_max_sfb(&same, sequence, 1);
    silent_sfb(&same, sequence);
    put_max_sfb(&drop, sequence, 0);
    scalable_body(&drop, sequence, 0, 0);
    band_spec(sequence, 2, 100, ext_gain, spec);
    synth_frames(sequence, 2, length, 2, spec, owned);
    band_spec(sequence, 1, 100, 0, one_spec);
    synth_frames(sequence, 1, length, 2, one_spec, one_pcm);
    au[0] = base.bytes;
    au[1] = ext.bytes;
    len[0] = nbytes(&base);
    len[1] = nbytes(&ext);
    assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
    assert(sauti_aac_scalable_init(&one, 1, 4, 0));
    assert(sauti_aac_scalable_init(&side, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&one, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&side, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
        add_pcm(sum, base_pcm, ext_pcm, 960);
        assert(memcmp(got, owned + frame * 960u, sizeof got) == 0);
        assert(memcmp(base_pcm, one_pcm + frame * 960u, sizeof base_pcm) == 0);
        assert(!near_pcm(got, sum, 960));
        assert(memcmp(got, base_pcm, sizeof got) != 0);
        assert(any_nonzero(got, 960));
    }
    au[1] = same.bytes;
    len[1] = nbytes(&same);
    assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
    assert(sauti_aac_scalable_init(&one, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&one, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
        assert(memcmp(got, base_pcm, sizeof got) == 0);
    }
    au[1] = drop.bytes;
    len[1] = nbytes(&drop);
    assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
    assert(sauti_aac_scalable_init(&one, 1, 4, 0));
    assert(sauti_aac_scalable_init(&plain_st, 1, 4, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
        assert(sauti_aac_scalable_decode(&plain_st, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
        assert(sauti_aac_scalable_decode(&one, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
        assert(memcmp(got, plain_pcm, sizeof got) == 0);
        assert(memcmp(got, base_pcm, sizeof got) != 0);
    }
}
static void tns_stack_stereo(unsigned sequence, unsigned length, unsigned gain_l, unsigned gain_r) {
    const unsigned grouping = sequence == 2u ? 0x7fu : 0u;
    SautiAacScalableConfig pair = mono_cfg();
    pair.channels = 2;
    pair.frame960 = 1;
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        SautiAacScalableState stack, one, side, plain_st;
        SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
        Bits base = {0}, ext = {0}, alone = {0}, plain = {0}, same = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
        float owned_l[1920], owned_r[1920], tns_l[1920], tns_r[1920];
        float left[1024], right[1024], left_one[1024], right_one[1024];
        window_bits(&base, sequence, 1, grouping);
        put(&base, 2, 0);
        put_tns_head(&base, sequence, length, 2);
        put_tns_head(&base, sequence, length, 1);
        scalable_body(&base, sequence, first_quads(sequence), 100);
        scalable_body(&base, sequence, first_quads(sequence), 70);
        put_max_sfb(&ext, sequence, 2);
        put(&ext, 2, mask);
        upper_body(&ext, sequence, 1, 1, gain_l);
        upper_body(&ext, sequence, 1, 1, gain_r);
        window_bits(&alone, sequence, 2, grouping);
        put(&alone, 2, mask);
        scalable_channel_head(&alone, 0);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, sequence, 1, 1, gain_l);
        upper_body(&alone, sequence, 1, 1, gain_r);
        window_bits(&plain, sequence, 1, grouping);
        put(&plain, 2, 0);
        scalable_channel_head(&plain, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, sequence, first_quads(sequence), 100);
        scalable_body(&plain, sequence, first_quads(sequence), 70);
        put_max_sfb(&same, sequence, 1);
        put(&same, 2, 0);
        silent_sfb(&same, sequence);
        silent_sfb(&same, sequence);
        put_max_sfb(&drop, sequence, 0);
        put(&drop, 2, 0);
        scalable_body(&drop, sequence, 0, 0);
        scalable_body(&drop, sequence, 0, 0);
        band_spec(sequence, 2, 100, gain_l, left);
        band_spec(sequence, 2, 70, gain_r, right);
        if (mask == 2u) ms_second_band(sequence, left, right);
        synth_frames(sequence, 2, length, 2, left, owned_l);
        synth_frames(sequence, 2, length, 1, right, owned_r);
        band_spec(sequence, 1, 100, 0, left_one);
        band_spec(sequence, 1, 70, 0, right_one);
        synth_frames(sequence, 1, length, 2, left_one, tns_l);
        synth_frames(sequence, 1, length, 1, right_one, tns_r);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
        assert(sauti_aac_scalable_init(&one, 2, 4, 0));
        assert(sauti_aac_scalable_init(&side, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&one, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 1920);
            assert(memcmp(got, owned_l + frame * 960u, 960u * sizeof(float)) == 0);
            assert(memcmp(got + 960, owned_r + frame * 960u, 960u * sizeof(float)) == 0);
            assert(memcmp(base_pcm, tns_l + frame * 960u, 960u * sizeof(float)) == 0);
            assert(memcmp(base_pcm + 960, tns_r + frame * 960u, 960u * sizeof(float)) == 0);
            assert(!near_pcm(got, sum, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 1920));
        }
        au[1] = same.bytes;
        len[1] = nbytes(&same);
        assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
        assert(sauti_aac_scalable_init(&one, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&one, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
        assert(sauti_aac_scalable_init(&one, 2, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&plain_st, plain.bytes, nbytes(&plain), &pair, plain_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&one, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(memcmp(got, plain_pcm, sizeof got) == 0);
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
    }
}
/* Krotkie LTP na stosie 960 jest na warstwie 0. Rozszerzenie dochodzi potem.
 * Pusty bufor zrownuje pierwsza ramke ze stosem bez ltp_data.
 * Ciche rozszerzenie zostaje przy jednej warstwie. */
/* Stos dwoch warstw, okno dlugie, ramka 960. LTP jest tylko na warstwie 0.
 * Rozszerzenie nie niesie ltp_data. Predyktor zostaje przy tekscie 4.6.7. */
static void frame_960_long_ltp_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 1, 0);
        head_ltp(&base, 960, 0);
        scalable_body(&base, 0, 1, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 1, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 1, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 1, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            head_ltp(&base, 960, 0);
            head_ltp(&base, 960, 0);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            window_bits(&plain, 0, 1, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 0, 1, 100);
            scalable_body(&plain, 0, 1, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 1, 80);
            scalable_body(&ext, 0, 1, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 1, 80);
            scalable_body(&alone, 0, 1, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 1, 80);
            upper_body(&raised, 0, 1, 1, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 1, 80);
            upper_body(&raised_main, 0, 1, 1, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
        }
    }
}
/* Dwie ramki przy wspolnej historii LTP. Indeksy 4, 0 i 1. */
static void eq_long_rates(SautiAacScalableState *home, SautiAacScalableState *a,
                          SautiAacScalableState *b, SautiAacScalableState *c,
                          const uint8_t *const *au, const size_t *len,
                          const SautiAacScalableConfig *cfg, unsigned samples) {
    SautiAacScalableConfig r4 = *cfg, r0 = *cfg, r1 = *cfg;
    float h[2048], p[2048], q[2048], s[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    r4.rate_index = 4;
    r0.rate_index = 0;
    r1.rate_index = 1;
    assert(samples == 960u || samples == 1024u || samples == 1920u);
    assert(sauti_aac_scalable_init(home, cfg->channels, cfg->rate_index, 0));
    assert(sauti_aac_scalable_init(a, cfg->channels, 4, 0));
    assert(sauti_aac_scalable_init(b, cfg->channels, 0, 0));
    assert(sauti_aac_scalable_init(c, cfg->channels, 1, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(home, au, len, 2, cfg, h, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(a, au, len, 2, &r4, p, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(b, au, len, 2, &r0, q, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(c, au, len, 2, &r1, s, &why) == 1);
        assert(memcmp(h, p, samples * sizeof(float)) == 0);
        assert(memcmp(h, q, samples * sizeof(float)) == 0);
        assert(memcmp(h, s, samples * sizeof(float)) == 0);
    }
}
/* LTP okna dlugiego na stosie dwoch warstw przy 64 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Sauti zostaje przy 4.6.7
 * i nie odejmuje DELAY/2. Pusty bufor zrownuje pierwsza ramke
 * ze stosem bez ltp_data. Druga ramka opoznienia 960 jest
 * sprawdzana przez near_pcm.
 * PCM jest bitowo rowny stosowi przy 44,1 kHz oraz przy indeksach 0 i 1.
 * Tablice dlugie 64 i 96 kHz schodza sie przez linie 88.
 * Pasmo 19 ma 88..100 przy 64 kHz i 88..96 przy 96 kHz.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 64 kHz i 40..48 przy 44,1 kHz.
 * Ramka 1024 w mono rozni sie od ramki 960 i jest bitowo rowna
 * ramce 1024 przy indeksach 4, 0 i 1. */
static void frame_960_long_ltp64_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 2;
    wide.rate_index = 2;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 1, 0);
        head_ltp(&base, 960, 0);
        scalable_body(&base, 0, 1, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 1, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 1, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 1, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 2, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 2, 0));
        assert(sauti_aac_scalable_init(&other, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &wide, 1024);
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        assert(sauti_aac_scalable_init(&other, 1, 2, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            head_ltp(&base, 960, 0);
            head_ltp(&base, 960, 0);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            window_bits(&plain, 0, 1, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 0, 1, 100);
            scalable_body(&plain, 0, 1, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 1, 80);
            scalable_body(&ext, 0, 1, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 1, 80);
            scalable_body(&alone, 0, 1, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 2, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 1, 80);
            upper_body(&raised, 0, 1, 1, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 1, 80);
            upper_body(&raised_main, 0, 1, 1, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
        }
    }
}

/* Dwie ramki przy wspolnej historii LTP. Jeden obcy indeks. */
static void eq_long_one(SautiAacScalableState *home, SautiAacScalableState *other,
                        const uint8_t *const *au, const size_t *len,
                        const SautiAacScalableConfig *cfg, unsigned rate,
                        unsigned samples) {
    SautiAacScalableConfig alt = *cfg;
    float h[2048], p[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    alt.rate_index = rate;
    assert(samples == 960u || samples == 1024u || samples == 1920u);
    assert(sauti_aac_scalable_init(home, cfg->channels, cfg->rate_index, 0));
    assert(sauti_aac_scalable_init(other, cfg->channels, rate, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_layers(home, au, len, 2, cfg, h, &why) == 1);
        assert(sauti_aac_scalable_decode_layers(other, au, len, 2, &alt, p, &why) == 1);
        assert(memcmp(h, p, samples * sizeof(float)) == 0);
    }
}
/* Indeksy 7, 2, 3 i 5. Ta sama historia LTP. */
static void eq_long_more(SautiAacScalableState *home, SautiAacScalableState *other,
                         const uint8_t *const *au, const size_t *len,
                         const SautiAacScalableConfig *cfg, unsigned samples) {
    static const unsigned rate[] = {7u, 2u, 3u, 5u};
    for (unsigned i = 0; i < 4u; i++)
        eq_long_one(home, other, au, len, cfg, rate[i], samples);
}
/* LTP okna dlugiego na stosie dwoch warstw przy 24 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Sauti zostaje przy 4.6.7
 * i nie odejmuje DELAY/2. Pusty bufor zrownuje pierwsza ramke
 * ze stosem bez ltp_data. Druga ramka opoznienia 960 jest
 * sprawdzana przez near_pcm.
 * PCM jest bitowo rowne stosowi przy 44,1 kHz oraz indeksom
 * 0, 1, 2, 3, 5 i 7.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 24 kHz i 40..48 przy 44,1 kHz.
 * Z tablica 64 kHz schodza sie przez linie 44.
 * Pasmo 12 ma 44..52 przy 24 kHz i 44..48 przy 64 kHz.
 * Indeks 7 dzieli cala tablice.
 * Ramka 1024 w mono, opoznienie 960, rozni sie od ramki 960. */
static void frame_960_long_ltp24_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 6;
    wide.rate_index = 6;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 1, 0);
        head_ltp(&base, 960, 0);
        scalable_body(&base, 0, 1, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 1, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 1, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 1, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&other, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &wide, 1024);
        eq_long_more(&stack, &other, au, len, &wide, 1024);
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&other, 1, 6, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            head_ltp(&base, 960, 0);
            head_ltp(&base, 960, 0);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            window_bits(&plain, 0, 1, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 0, 1, 100);
            scalable_body(&plain, 0, 1, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 1, 80);
            scalable_body(&ext, 0, 1, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 1, 80);
            scalable_body(&alone, 0, 1, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            eq_long_more(&stack, &other, au, len, &pair, 1920);
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            eq_long_more(&stack, &other, au, len, &pair, 1920);
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 1, 80);
            upper_body(&raised, 0, 1, 1, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 1, 80);
            upper_body(&raised_main, 0, 1, 1, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            eq_long_more(&stack, &other, au, len, &pair, 1920);
        }
    }
}

/* LTP okna dlugiego na stosie dwoch warstw przy 96 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Sauti zostaje przy 4.6.7
 * i nie odejmuje DELAY/2. Pusty bufor zrownuje pierwsza ramke
 * ze stosem bez ltp_data. Druga ramka opoznienia 960 jest
 * sprawdzana przez near_pcm.
 * Indeks 1 dzieli cala dluga tablice.
 * PCM jest bitowo rowne indeksom 4, 1, 2, 3, 5, 6 i 7.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 96 kHz i 40..48 przy 44,1 kHz.
 * Z tablica 64 kHz schodza sie przez linie 88.
 * Pasmo 19 ma 88..96 przy 96 kHz i 88..100 przy 64 kHz.
 * Z tablica 24 kHz schodza sie przez linie 44.
 * Pasmo 12 ma 44..48 przy 96 kHz i 44..52 przy 24 kHz.
 * Ramka 1024 w mono, opoznienie 960, rozni sie od ramki 960. */
static void frame_960_long_ltp96_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 0;
    wide.rate_index = 0;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 1, 0);
        head_ltp(&base, 960, 0);
        scalable_body(&base, 0, 1, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 1, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 1, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 1, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&other, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        eq_long_one(&stack, &other, au, len, &cfg, 6u, 960);
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &wide, 1024);
        eq_long_more(&stack, &other, au, len, &wide, 1024);
        eq_long_one(&stack, &other, au, len, &wide, 6u, 1024);
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&other, 1, 0, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        eq_long_one(&stack, &other, au, len, &cfg, 6u, 960);
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        eq_long_one(&stack, &other, au, len, &cfg, 6u, 960);
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &cfg, 960);
        eq_long_more(&stack, &other, au, len, &cfg, 960);
        eq_long_one(&stack, &other, au, len, &cfg, 6u, 960);
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 0;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            head_ltp(&base, 960, 0);
            head_ltp(&base, 960, 0);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            window_bits(&plain, 0, 1, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 0, 1, 100);
            scalable_body(&plain, 0, 1, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 1, 80);
            scalable_body(&ext, 0, 1, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 1, 80);
            scalable_body(&alone, 0, 1, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 0, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 0, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 0, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            eq_long_more(&stack, &other, au, len, &pair, 1920);
            eq_long_one(&stack, &other, au, len, &pair, 6u, 1920);
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 0, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            eq_long_more(&stack, &other, au, len, &pair, 1920);
            eq_long_one(&stack, &other, au, len, &pair, 6u, 1920);
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 1, 80);
            upper_body(&raised, 0, 1, 1, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 1, 80);
            upper_body(&raised_main, 0, 1, 1, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 0, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 0, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
            eq_long_rates(&stack, &other, &base_st, &plain_st, au, len, &pair, 1920);
            eq_long_more(&stack, &other, au, len, &pair, 1920);
            eq_long_one(&stack, &other, au, len, &pair, 6u, 1920);
        }
    }
}

static void frame_960_short_ltp_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask != 2u) continue;
            put(&raised, 4, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 2, 1, 1, 80);
            upper_body(&raised, 2, 1, 1, 60);
            window_bits(&raised_main, 2, 2, 0x7f);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 2, 1, 1, 80);
            upper_body(&raised_main, 2, 1, 1, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
        }
    }
}
/* 16 kHz: pierwsze pasmo dlugie to osiem linii, drugie osiem kolejnych.
 * Krotkie pasmo 6 to linie 24..28. 8 kHz: pierwsze pasmo dlugie to
 * dwanascie linii. Przy 44,1 kHz te same numery pasm sa wezsze. */
static void frame_960_other_rates(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig slow = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 8;
    slow.frame960 = 1;
    wide.rate_index = 8;
    {
        Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
        Bits raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], other_pcm[960], wide_pcm[1024];
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 2, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 2, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 2, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 2, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &slow, other_pcm, &why) == 1);
            assert(memcmp(base_pcm, other_pcm, sizeof base_pcm) != 0);
            assert(any_nonzero(got, 960));
        }
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, len[0], &wide, wide_pcm, &why) == 1);
            assert(memcmp(base_pcm, wide_pcm, sizeof base_pcm) != 0);
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            scalable_channel_head(&base, 0);
            scalable_channel_head(&base, 0);
            scalable_body(&base, 0, 2, 100);
            scalable_body(&base, 0, 2, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 2, 80);
            scalable_body(&ext, 0, 2, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 2, 80);
            scalable_body(&alone, 0, 2, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 2, 80);
            upper_body(&raised, 0, 1, 2, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 2, 80);
            upper_body(&raised_main, 0, 1, 2, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
        }
    }
    {
        Bits base = {0};
        float got[960], wide_pcm[1024];
        window_bits(&base, 2, 7, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 6, 1, 100);
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, nbytes(&base), &slow, wide_pcm, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_decode(&stack, base.bytes, nbytes(&base), &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits base = {0};
        float got[960], other_pcm[960], wide_pcm[1024];
        SautiAacScalableConfig low = mono_cfg();
        low.frame960 = 1;
        low.rate_index = 11;
        wide.rate_index = 11;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 3, 100);
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &low, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&other, base.bytes, nbytes(&base), &slow, other_pcm, &why) == 1);
            assert(memcmp(got, other_pcm, sizeof got) != 0);
            assert(sauti_aac_scalable_decode(&stack, base.bytes, nbytes(&base), &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
}
/* 24 kHz: dlugie pasmo 11 to linie 44..52. 96 kHz: linie 44..48.
 * 64 kHz: pasmo 18 to linie 88..100. Krotkie 24 kHz pasmo 7 to
 * linie 28..36, krotkie 96 kHz pasmo 6 to linie 24..32, krotkie
 * 8 kHz pasmo 10 to linie 52..60. Jedna czworka pasma 11 przy
 * indeksie 6 jest bitowo rowna indeksowi 0. */
static void frame_960_rate_tables(void) {
    SautiAacScalableState home, alt, extra, wide_st, stack, base_st, ext_st;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        Bits au = {0};
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r4 = mono_cfg();
        SautiAacScalableConfig r0 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], at4[960], at0[960], at1024[1024];
        r24.frame960 = 1;
        r24.rate_index = 6;
        r4.frame960 = 1;
        r0.frame960 = 1;
        r0.rate_index = 0;
        r1024.rate_index = 6;
        window_bits(&au, 0, 12, 0);
        scalable_channel_head(&au, 0);
        upper_body(&au, 0, 11, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 6, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 4, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, au.bytes, nbytes(&au), &r24, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, au.bytes, nbytes(&au), &r4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, au.bytes, nbytes(&au), &r0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, au.bytes, nbytes(&au), &r1024, at1024, &why) == 1);
            assert(memcmp(got, at4, sizeof got) != 0);
            assert(memcmp(got, at0, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 6;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&ext, 6, 12);
        upper_body(&ext, 0, 11, 2, 70);
        window_bits(&alone, 0, 12, 0);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 0, 11, 2, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits au_bits = {0};
            float got[1920];
            window_bits(&au_bits, 0, 12, 0);
            put(&au_bits, 2, mask);
            scalable_channel_head(&au_bits, 0);
            scalable_channel_head(&au_bits, 0);
            upper_body(&au_bits, 0, 11, 2, 100);
            upper_body(&au_bits, 0, 11, 2, 70);
            assert(sauti_aac_scalable_init(&home, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&home, au_bits.bytes, nbytes(&au_bits), &pair, got, &why) == 1);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
        }
        {
            Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, 2);
            scalable_channel_head(&base, 0);
            scalable_channel_head(&base, 0);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            put(&ext, 6, 12);
            put(&ext, 2, 2);
            upper_body(&ext, 0, 11, 2, 80);
            upper_body(&ext, 0, 11, 2, 60);
            window_bits(&alone, 0, 12, 0);
            put(&alone, 2, 2);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 0, 11, 2, 80);
            upper_body(&alone, 0, 11, 2, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
        }
    }
    {
        Bits wide = {0}, narrow = {0};
        SautiAacScalableConfig r96 = mono_cfg();
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], same[960], other[960], at1024[1024];
        r96.frame960 = 1;
        r96.rate_index = 0;
        r24.frame960 = 1;
        r24.rate_index = 6;
        r1024.rate_index = 0;
        window_bits(&wide, 0, 12, 0);
        scalable_channel_head(&wide, 0);
        upper_body(&wide, 0, 11, 2, 100);
        window_bits(&narrow, 0, 12, 0);
        scalable_channel_head(&narrow, 0);
        upper_body(&narrow, 0, 11, 1, 100);
        assert(sauti_aac_scalable_init(&home, 1, 0, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 6, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 6, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, narrow.bytes, nbytes(&narrow), &r96, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, narrow.bytes, nbytes(&narrow), &r24, same, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, wide.bytes, nbytes(&wide), &r24, other, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, narrow.bytes, nbytes(&narrow), &r1024, at1024, &why) == 1);
            assert(memcmp(got, same, sizeof got) == 0);
            assert(memcmp(got, other, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits au = {0};
        SautiAacScalableConfig r64 = mono_cfg();
        SautiAacScalableConfig r0 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], at0[960], at1024[1024];
        r64.frame960 = 1;
        r64.rate_index = 2;
        r0.frame960 = 1;
        r0.rate_index = 0;
        r1024.rate_index = 2;
        window_bits(&au, 0, 19, 0);
        scalable_channel_head(&au, 0);
        upper_body(&au, 0, 18, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 2, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, au.bytes, nbytes(&au), &r64, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, au.bytes, nbytes(&au), &r0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, au.bytes, nbytes(&au), &r1024, at1024, &why) == 1);
            assert(memcmp(got, at0, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits au = {0};
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r4 = mono_cfg();
        SautiAacScalableConfig r16 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], at4[960], at16[960], at1024[1024];
        r24.frame960 = 1;
        r24.rate_index = 6;
        r4.frame960 = 1;
        r16.frame960 = 1;
        r16.rate_index = 8;
        r1024.rate_index = 6;
        window_bits(&au, 2, 8, 0x7f);
        scalable_channel_head(&au, 0);
        upper_body(&au, 2, 7, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 6, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 4, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, au.bytes, nbytes(&au), &r24, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, au.bytes, nbytes(&au), &r4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, au.bytes, nbytes(&au), &r16, at16, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, au.bytes, nbytes(&au), &r1024, at1024, &why) == 1);
            assert(memcmp(got, at4, sizeof got) != 0);
            assert(memcmp(got, at16, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits au = {0};
        SautiAacScalableConfig r96 = mono_cfg();
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], at24[960], at1024[1024];
        r96.frame960 = 1;
        r96.rate_index = 0;
        r24.frame960 = 1;
        r24.rate_index = 6;
        r1024.rate_index = 0;
        window_bits(&au, 2, 7, 0x7f);
        scalable_channel_head(&au, 0);
        upper_body(&au, 2, 6, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 0, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 6, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, au.bytes, nbytes(&au), &r96, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, au.bytes, nbytes(&au), &r24, at24, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, au.bytes, nbytes(&au), &r1024, at1024, &why) == 1);
            assert(memcmp(got, at24, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits au = {0};
        SautiAacScalableConfig r8 = mono_cfg();
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], rejected[960], at1024[1024];
        r8.frame960 = 1;
        r8.rate_index = 11;
        r24.frame960 = 1;
        r24.rate_index = 6;
        r1024.rate_index = 11;
        window_bits(&au, 2, 11, 0x7f);
        scalable_channel_head(&au, 0);
        upper_body(&au, 2, 10, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, au.bytes, nbytes(&au), &r8, got, &why) == 1);
            assert(sauti_aac_scalable_init(&alt, 1, 6, 0));
            assert(sauti_aac_scalable_decode(&alt, au.bytes, nbytes(&au), &r24, rejected, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_decode(&wide_st, au.bytes, nbytes(&au), &r1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
}
/* TNS przy 24 kHz. Dlugie pasmo 11 to linie 44..52. Filtr dlugosci 35
 * schodzi od 46 pasm do pasma 11, gdy max_sfb jest 12. Przy 44,1 kHz
 * ta dlugosc nie obejmuje zadnego pasma ponizej max_sfb 12.
 * Krotkie pasmo 7 to linie 28..36. Filtr dlugosci 8 schodzi od 15 pasm. */
static void frame_960_tns_rates(void) {
    SautiAacScalableState home, alt, extra, wide_st, idx0, off4, stack, base_st, ext_st;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        Bits on = {0}, off = {0};
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r4 = mono_cfg();
        SautiAacScalableConfig r0 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], plain[960], at4[960], off_pcm[960], at0[960], at1024[1024];
        r24.frame960 = 1;
        r24.rate_index = 6;
        r4.frame960 = 1;
        r0.frame960 = 1;
        r0.rate_index = 0;
        r1024.rate_index = 6;
        window_bits(&on, 0, 12, 0);
        head_tns(&on, 1, 35, 2);
        upper_body(&on, 0, 11, 2, 100);
        window_bits(&off, 0, 12, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 11, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 6, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 6, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 4, 0));
        assert(sauti_aac_scalable_init(&off4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&idx0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r24, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r24, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&off4, off.bytes, nbytes(&off), &r4, off_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&idx0, on.bytes, nbytes(&on), &r0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(at4, off_pcm, sizeof at4) == 0);
            assert(memcmp(got, at4, sizeof got) != 0);
            assert(memcmp(got, at0, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 6;
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 1, 35, 2);
        scalable_body(&base, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        put(&ext, 6, 12);
        upper_body(&ext, 0, 11, 2, 70);
        window_bits(&alone, 0, 12, 0);
        head_tns(&alone, 1, 35, 2);
        upper_body(&alone, 0, 11, 2, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits au_bits = {0};
            float got[1920];
            window_bits(&au_bits, 0, 12, 0);
            put(&au_bits, 2, mask);
            head_tns(&au_bits, 1, 35, 2);
            head_tns(&au_bits, 1, 35, 1);
            upper_body(&au_bits, 0, 11, 2, 100);
            upper_body(&au_bits, 0, 11, 2, 70);
            assert(sauti_aac_scalable_init(&home, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&home, au_bits.bytes, nbytes(&au_bits), &pair, got, &why) == 1);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
        }
        {
            Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, 2);
            head_tns(&base, 1, 35, 2);
            head_tns(&base, 1, 35, 1);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            put(&ext, 6, 12);
            put(&ext, 2, 2);
            upper_body(&ext, 0, 11, 2, 80);
            upper_body(&ext, 0, 11, 2, 60);
            window_bits(&alone, 0, 12, 0);
            put(&alone, 2, 2);
            head_tns(&alone, 1, 35, 2);
            head_tns(&alone, 1, 35, 1);
            upper_body(&alone, 0, 11, 2, 80);
            upper_body(&alone, 0, 11, 2, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
        }
    }
    {
        Bits on = {0}, off = {0};
        SautiAacScalableConfig r24 = mono_cfg();
        SautiAacScalableConfig r4 = mono_cfg();
        SautiAacScalableConfig r16 = mono_cfg();
        SautiAacScalableConfig r8 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], plain[960], at4[960], off_pcm[960], at16[960], at8[960], at1024[1024];
        r24.frame960 = 1;
        r24.rate_index = 6;
        r4.frame960 = 1;
        r16.frame960 = 1;
        r16.rate_index = 8;
        r8.frame960 = 1;
        r8.rate_index = 11;
        r1024.rate_index = 6;
        window_bits(&on, 2, 8, 0x7f);
        head_tns_short(&on, 8, 2);
        upper_body(&on, 2, 7, 2, 100);
        window_bits(&off, 2, 8, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 7, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 6, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 6, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 4, 0));
        assert(sauti_aac_scalable_init(&off4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&idx0, 1, 8, 0));
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r24, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r24, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&off4, off.bytes, nbytes(&off), &r4, off_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&idx0, on.bytes, nbytes(&on), &r16, at16, &why) == 1);
            assert(sauti_aac_scalable_decode(&stack, on.bytes, nbytes(&on), &r8, at8, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(at4, off_pcm, sizeof at4) != 0);
            assert(memcmp(got, at4, sizeof got) != 0);
            assert(memcmp(got, at16, sizeof got) != 0);
            assert(memcmp(got, at8, sizeof got) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
}
/* TNS przy 64 kHz. Dlugie pasmo 18 to linie 88..100. Filtr dlugosci 28
 * schodzi od 46 pasm do pasma 18, gdy max_sfb jest 19. Przy 44,1 kHz
 * ta dlugosc nie obejmuje zadnego pasma ponizej max_sfb 19.
 * Krotka tablica 64 kHz jest wspolna z 96 kHz. */
static void frame_960_tns64(void) {
    SautiAacScalableState home, alt, extra, wide_st, idx0, off4, stack, base_st, ext_st;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        Bits on = {0}, off = {0};
        SautiAacScalableConfig r64 = mono_cfg();
        SautiAacScalableConfig r4 = mono_cfg();
        SautiAacScalableConfig r0 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], plain[960], at4[960], off_pcm[960], at0[960], at1024[1024];
        r64.frame960 = 1;
        r64.rate_index = 2;
        r4.frame960 = 1;
        r0.frame960 = 1;
        r0.rate_index = 0;
        r1024.rate_index = 2;
        window_bits(&on, 0, 19, 0);
        head_tns(&on, 1, 28, 2);
        upper_body(&on, 0, 18, 3, 100);
        window_bits(&off, 0, 19, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 18, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 2, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 2, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 4, 0));
        assert(sauti_aac_scalable_init(&off4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&idx0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r64, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r64, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&off4, off.bytes, nbytes(&off), &r4, off_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&idx0, on.bytes, nbytes(&on), &r0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(at4, off_pcm, sizeof at4) == 0);
            assert(memcmp(got, at4, sizeof got) != 0);
            assert(memcmp(got, at0, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 2;
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 1, 28, 2);
        scalable_body(&base, 0, 1, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 1, 100);
        put(&ext, 6, 19);
        upper_body(&ext, 0, 18, 3, 70);
        window_bits(&alone, 0, 19, 0);
        head_tns(&alone, 1, 28, 2);
        upper_body(&alone, 0, 18, 3, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 2, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits au_bits = {0};
            float got[1920];
            window_bits(&au_bits, 0, 19, 0);
            put(&au_bits, 2, mask);
            head_tns(&au_bits, 1, 28, 2);
            head_tns(&au_bits, 1, 28, 1);
            upper_body(&au_bits, 0, 18, 3, 100);
            upper_body(&au_bits, 0, 18, 3, 70);
            assert(sauti_aac_scalable_init(&home, 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&home, au_bits.bytes, nbytes(&au_bits), &pair, got, &why) == 1);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
        }
        {
            Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, 2);
            head_tns(&base, 1, 28, 2);
            head_tns(&base, 1, 28, 1);
            scalable_body(&base, 0, 1, 100);
            scalable_body(&base, 0, 1, 70);
            put(&ext, 6, 19);
            put(&ext, 2, 2);
            upper_body(&ext, 0, 18, 3, 80);
            upper_body(&ext, 0, 18, 3, 60);
            window_bits(&alone, 0, 19, 0);
            put(&alone, 2, 2);
            head_tns(&alone, 1, 28, 2);
            head_tns(&alone, 1, 28, 1);
            upper_body(&alone, 0, 18, 3, 80);
            upper_body(&alone, 0, 18, 3, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 2, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
        }
    }
}
/* TNS przy 8 kHz, okno krotkie. Pasmo 10 to linie 52..60. Filtr
 * dlugosci 5 schodzi od 15 pasm do pasma 10, gdy max_sfb jest 11.
 * Przy 24, 16, 44,1 i 96 kHz dwie czworki nie mieszcza sie w tym pasmie.
 * Indeks 12 dzieli tablice i jest bitowo rowny. */
static void frame_960_tns8(void) {
    SautiAacScalableState home, alt, extra, wide_st, reject, stack, base_st, ext_st;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned bad_rate[] = {0u, 4u, 6u, 8u};
    {
        Bits on = {0}, off = {0};
        SautiAacScalableConfig r8 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], plain[960], at12[960], at1024[1024], junk[960];
        r8.frame960 = 1;
        r8.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        window_bits(&on, 2, 11, 0x7f);
        head_tns_short(&on, 5, 2);
        upper_body(&on, 2, 10, 2, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, on.bytes, nbytes(&on), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 11;
        window_bits(&base, 2, 1, 0x7f);
        head_tns_short(&base, 5, 2);
        upper_body(&base, 2, 0, 1, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 0, 1, 100);
        put(&ext, 4, 11);
        upper_body(&ext, 2, 10, 2, 70);
        window_bits(&alone, 2, 11, 0x7f);
        head_tns_short(&alone, 5, 2);
        upper_body(&alone, 2, 10, 2, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits au_bits = {0};
            float got[1920];
            window_bits(&au_bits, 2, 11, 0x7f);
            put(&au_bits, 2, mask);
            head_tns_short(&au_bits, 5, 2);
            head_tns_short(&au_bits, 5, 1);
            upper_body(&au_bits, 2, 10, 2, 100);
            upper_body(&au_bits, 2, 10, 2, 70);
            assert(sauti_aac_scalable_init(&home, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&home, au_bits.bytes, nbytes(&au_bits), &pair, got, &why) == 1);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
        }
        {
            Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, 2);
            head_tns_short(&base, 5, 2);
            head_tns_short(&base, 5, 1);
            upper_body(&base, 2, 0, 1, 100);
            upper_body(&base, 2, 0, 1, 70);
            put(&ext, 4, 11);
            put(&ext, 2, 2);
            upper_body(&ext, 2, 10, 2, 80);
            upper_body(&ext, 2, 10, 2, 60);
            window_bits(&alone, 2, 11, 0x7f);
            put(&alone, 2, 2);
            head_tns_short(&alone, 5, 2);
            head_tns_short(&alone, 5, 1);
            upper_body(&alone, 2, 10, 2, 80);
            upper_body(&alone, 2, 10, 2, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
        }
    }
}
/* TNS przy 8 kHz, okno dlugie. Pasmo 10 to linie 120..132. Filtr
 * dlugosci 30 schodzi od 40 pasm do pasma 10, gdy max_sfb jest 11.
 * Przy 24, 16, 44,1 i 64 kHz ten filtr nie obejmuje zadnej linii.
 * Przy 96 kHz obejmuje to samo pasmo, linie 40..44.
 * Indeks 12 dzieli tablice. Pierwsze pasmo ma 12 linii. */
static void frame_960_tns8_long(void) {
    SautiAacScalableState home, alt, extra, wide_st, idx0, off0;
    SautiAacScalableState empty_on[4], empty_off[4];
    SautiAacScalableState stack, base_st, ext_st;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned empty_rate[] = {6u, 8u, 4u, 2u};
    {
        Bits on = {0}, off = {0};
        SautiAacScalableConfig r8 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r0 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig empty_cfg[4];
        float got[960], plain[960], at12[960], at0[960], off0_pcm[960], at1024[1024];
        float empty_pcm[4][960], empty_off_pcm[4][960];
        r8.frame960 = 1;
        r8.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r0.frame960 = 1;
        r0.rate_index = 0;
        r1024.rate_index = 11;
        window_bits(&on, 0, 11, 0);
        head_tns(&on, 1, 30, 2);
        upper_body(&on, 0, 10, 3, 100);
        window_bits(&off, 0, 11, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&idx0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&off0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        for (unsigned i = 0; i < 4u; i++) {
            empty_cfg[i] = mono_cfg();
            empty_cfg[i].frame960 = 1;
            empty_cfg[i].rate_index = empty_rate[i];
            assert(sauti_aac_scalable_init(&empty_on[i], 1, empty_rate[i], 0));
            assert(sauti_aac_scalable_init(&empty_off[i], 1, empty_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&idx0, on.bytes, nbytes(&on), &r0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, off.bytes, nbytes(&off), &r0, off0_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(at0, off0_pcm, sizeof at0) != 0);
            assert(memcmp(got, at0, sizeof got) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 4u; i++) {
                assert(sauti_aac_scalable_decode(&empty_on[i], on.bytes, nbytes(&on), &empty_cfg[i], empty_pcm[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&empty_off[i], off.bytes, nbytes(&off), &empty_cfg[i], empty_off_pcm[i], &why) == 1);
                assert(memcmp(empty_pcm[i], empty_off_pcm[i], sizeof empty_pcm[i]) == 0);
                assert(memcmp(got, empty_pcm[i], sizeof got) != 0);
            }
        }
    }
    {
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 11;
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 1, 30, 2);
        upper_body(&base, 0, 0, 3, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 0, 3, 100);
        put(&ext, 6, 11);
        upper_body(&ext, 0, 10, 3, 70);
        window_bits(&alone, 0, 11, 0);
        head_tns(&alone, 1, 30, 2);
        upper_body(&alone, 0, 10, 3, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits au_bits = {0};
            float got[1920];
            window_bits(&au_bits, 0, 11, 0);
            put(&au_bits, 2, mask);
            head_tns(&au_bits, 1, 30, 2);
            head_tns(&au_bits, 1, 30, 1);
            upper_body(&au_bits, 0, 10, 3, 100);
            upper_body(&au_bits, 0, 10, 3, 70);
            assert(sauti_aac_scalable_init(&home, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&home, au_bits.bytes, nbytes(&au_bits), &pair, got, &why) == 1);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
        }
        {
            Bits base = {0}, ext = {0}, alone = {0}, drop = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, 2);
            head_tns(&base, 1, 30, 2);
            head_tns(&base, 1, 30, 1);
            upper_body(&base, 0, 0, 3, 100);
            upper_body(&base, 0, 0, 3, 70);
            put(&ext, 6, 11);
            put(&ext, 2, 2);
            upper_body(&ext, 0, 10, 3, 80);
            upper_body(&ext, 0, 10, 3, 60);
            window_bits(&alone, 0, 11, 0);
            put(&alone, 2, 2);
            head_tns(&alone, 1, 30, 2);
            head_tns(&alone, 1, 30, 1);
            upper_body(&alone, 0, 10, 3, 80);
            upper_body(&alone, 0, 10, 3, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
        }
    }
}
/* LTP krotkiego okna przy 8 kHz. Pasmo 10 to linie 52..60, poza
 * osmioma pasmami, do ktorych predyktor dodaje. Wzgledne opoznienie
 * jest nieobecne. Pierwsza ramka, przy pustym buforze, jest bitowo
 * rowna ramce bez LTP. Indeksy 0, 4, 6 i 8 odrzucaja te AU, bo pasmo
 * 10 jest tam szersze niz osiem linii. Indeks 12 dzieli tablice. */
static void frame_960_ltp8(void) {
    SautiAacScalableState home, alt, lag_st, extra, wide_st, reject;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned bad_rate[] = {0u, 4u, 6u, 8u};
    {
        Bits on = {0}, lag = {0}, off = {0};
        SautiAacScalableConfig r8 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[960], plain[960], lagged[960], at12[960], at1024[1024], junk[960];
        r8.frame960 = 1;
        r8.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        window_bits(&on, 2, 11, 0x7f);
        short_payload(&on, 1024, 0, 0xffu, -1);
        upper_body(&on, 2, 10, 2, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 2, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        assert(sauti_aac_scalable_init(&lag_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag_st, lag.bytes, nbytes(&lag), &r8, lagged, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            if (frame == 0u) {
                assert(memcmp(got, plain, sizeof got) == 0);
                assert(memcmp(lagged, plain, sizeof lagged) == 0);
            } else {
                assert(memcmp(got, plain, sizeof got) != 0);
                assert(memcmp(lagged, plain, sizeof lagged) != 0);
                assert(memcmp(got, lagged, sizeof got) != 0);
            }
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, on.bytes, nbytes(&on), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits au_bits = {0};
            float got[1920];
            window_bits(&au_bits, 2, 11, 0x7f);
            put(&au_bits, 2, mask);
            short_payload(&au_bits, 1024, 0, 0xffu, -1);
            short_payload(&au_bits, 1024, 0, 0xffu, -1);
            upper_body(&au_bits, 2, 10, 2, 100);
            upper_body(&au_bits, 2, 10, 2, 70);
            assert(sauti_aac_scalable_init(&home, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&home, au_bits.bytes, nbytes(&au_bits), &pair, got, &why) == 1);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
        }
    }
}
/* Dwie ramki FSS przy wspolnej historii. Jeden obcy indeks. */
static void eq_fss_rate(SautiAacScalableState *home, SautiAacScalableState *other,
                        const uint8_t *const *au, const size_t *len,
                        const SautiAacScalableConfig *cfg, unsigned rate,
                        unsigned samples) {
    SautiAacScalableConfig alt = *cfg;
    float h[2048], p[2048];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    alt.rate_index = rate;
    assert(samples == 1920u || samples == 2048u);
    assert(sauti_aac_scalable_init(home, cfg->channels, cfg->rate_index, 0));
    assert(sauti_aac_scalable_init(other, cfg->channels, rate, 0));
    for (unsigned frame = 0; frame < 2u; frame++) {
        assert(sauti_aac_scalable_decode_fss(home, au, len, 2, 1, cfg, h, &why) == 1);
        assert(sauti_aac_scalable_decode_fss(other, au, len, 2, 1, &alt, p, &why) == 1);
        assert(memcmp(h, p, samples * sizeof(float)) == 0);
    }
}
/* FSS przy 64 kHz, bez LTP i bez TNS. Dlugie pasmo 0 to linie 0..4,
 * jedna czworka, max_sfb 1. Maska 0 ma bity roznicy 0 i 1: lewy
 * dostaje podwojone mono, prawy zostaje przy warstwie stereo.
 * Maska 2 dodaje mono do obu kanalow, zyski 100 i 70.
 * Krotkie grupowanie 0x7f, max_sfb 1, maska 0, szesnascie bitow
 * roznicy rownych 0, zyski 100 i 70. Oba kanaly dostaja podwojone
 * mono i lewy jest rowny prawemu.
 * Krotka tablica 64 kHz jest cala tablica 96 i 88,2 kHz.
 * Tablice dlugie 64 i 96 kHz schodza sie przez linie 88.
 * Pasmo 19 ma 88..100 przy 64 kHz i 88..96 przy 96 kHz.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 64 kHz i 40..48 przy 44,1 kHz.
 * Krotkie krawedzie z 44,1 kHz schodza sie przez linie 20.
 * Pasmo 5 ma 20..24 przy 64 kHz i 20..28 przy 44,1 kHz.
 * PCM jest bitowo rowne indeksom 4, 0, 1, 3 i 5
 * na obu ramkach i obu kanalach. */
static void frame_960_fss64(void) {
    SautiAacScalableState st, alone, side, wide_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned rate[] = {4u, 0u, 1u, 3u, 5u};
    {
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        mono.frame960 = 1;
        mono.rate_index = 2;
        r1024.channels = 2;
        r1024.rate_index = 2;
        wide.channels = 2;
        wide.rate_index = 2;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 1, 100);
        scalable_body(&add, 0, 1, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 1, 100);
        scalable_body(&as_main, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 2, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 2, 0));
        assert(sauti_aac_scalable_init(&side, 1, 2, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 5u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
    {
        Bits base = {0}, ms = {0}, as_ms = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        mono.frame960 = 1;
        mono.rate_index = 2;
        r1024.channels = 2;
        r1024.rate_index = 2;
        wide.channels = 2;
        wide.rate_index = 2;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 1, 100);
        scalable_body(&ms, 0, 1, 70);
        window_bits(&as_ms, 0, 1, 0);
        put(&as_ms, 2, 2);
        scalable_channel_head(&as_ms, 0);
        scalable_channel_head(&as_ms, 0);
        scalable_body(&as_ms, 0, 1, 100);
        scalable_body(&as_ms, 0, 1, 70);
        au[0] = base.bytes;
        au[1] = ms.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ms);
        assert(sauti_aac_scalable_init(&st, 2, 2, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 2, 0));
        assert(sauti_aac_scalable_init(&side, 1, 2, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_ms.bytes, nbytes(&as_ms), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + side_pcm[i];
                want[960u + i] = one[960u + i] + side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 5u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
    {
        Bits a = {0}, b = {0}, main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 2;
        mono.frame960 = 1;
        mono.rate_index = 2;
        r1024.channels = 2;
        r1024.rate_index = 2;
        wide.channels = 2;
        wide.rate_index = 2;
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
        assert(sauti_aac_scalable_init(&st, 2, 2, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 2, 0));
        assert(sauti_aac_scalable_init(&side, 1, 2, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 2, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, main.bytes, nbytes(&main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, a.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i] + 2.0f * side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) == 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 5u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
}
/* FSS przy 24 kHz, bez LTP i bez TNS. Dlugie pasmo 0 to linie 0..4,
 * jedna czworka, max_sfb 1. Maska 0 ma bity roznicy 0 i 1: lewy
 * dostaje podwojone mono, prawy zostaje przy warstwie stereo.
 * Maska 2 dodaje mono do obu kanalow, zyski 100 i 70.
 * Krotkie grupowanie 0x7f, max_sfb 1, maska 0, szesnascie bitow
 * roznicy rownych 0, zyski 100 i 70. Oba kanaly dostaja podwojone
 * mono i lewy jest rowny prawemu.
 * Indeks 7 dzieli cala dluga i krotka tablice.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 24 kHz i 40..48 przy 44,1 kHz.
 * Z tablica 64 kHz i z tablica 96 kHz schodza sie przez linie 44.
 * Pasmo 12 ma 44..52 przy 24 kHz i 44..48 przy 64 kHz.
 * Krotkie krawedzie z 44,1 kHz schodza sie przez linie 20.
 * Pasmo 5 ma 20..24 przy 24 kHz i 20..28 przy 44,1 kHz.
 * PCM jest bitowo rowne indeksom 4, 0, 1, 3, 5 i 7
 * na obu ramkach i obu kanalach. */
static void frame_960_fss24(void) {
    SautiAacScalableState st, alone, side, wide_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned rate[] = {4u, 0u, 1u, 3u, 5u, 7u};
    {
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        mono.frame960 = 1;
        mono.rate_index = 6;
        r1024.channels = 2;
        r1024.rate_index = 6;
        wide.channels = 2;
        wide.rate_index = 6;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 1, 100);
        scalable_body(&add, 0, 1, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 1, 100);
        scalable_body(&as_main, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 6, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 6, 0));
        assert(sauti_aac_scalable_init(&side, 1, 6, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 6u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
    {
        Bits base = {0}, ms = {0}, as_ms = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        mono.frame960 = 1;
        mono.rate_index = 6;
        r1024.channels = 2;
        r1024.rate_index = 6;
        wide.channels = 2;
        wide.rate_index = 6;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 1, 100);
        scalable_body(&ms, 0, 1, 70);
        window_bits(&as_ms, 0, 1, 0);
        put(&as_ms, 2, 2);
        scalable_channel_head(&as_ms, 0);
        scalable_channel_head(&as_ms, 0);
        scalable_body(&as_ms, 0, 1, 100);
        scalable_body(&as_ms, 0, 1, 70);
        au[0] = base.bytes;
        au[1] = ms.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ms);
        assert(sauti_aac_scalable_init(&st, 2, 6, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 6, 0));
        assert(sauti_aac_scalable_init(&side, 1, 6, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_ms.bytes, nbytes(&as_ms), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + side_pcm[i];
                want[960u + i] = one[960u + i] + side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 6u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
    {
        Bits a = {0}, b = {0}, main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        mono.frame960 = 1;
        mono.rate_index = 6;
        r1024.channels = 2;
        r1024.rate_index = 6;
        wide.channels = 2;
        wide.rate_index = 6;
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
        assert(sauti_aac_scalable_init(&st, 2, 6, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 6, 0));
        assert(sauti_aac_scalable_init(&side, 1, 6, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, main.bytes, nbytes(&main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, a.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i] + 2.0f * side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) == 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 6u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
}
/* FSS przy 96 kHz, bez LTP i bez TNS. Dlugie pasmo 0 to linie 0..4,
 * jedna czworka, max_sfb 1. Maska 0 ma bity roznicy 0 i 1: lewy
 * dostaje podwojone mono, prawy zostaje przy warstwie stereo.
 * Maska 2 dodaje mono do obu kanalow, zyski 100 i 70.
 * Krotkie grupowanie 0x7f, max_sfb 1, maska 0, szesnascie bitow
 * roznicy rownych 0, zyski 100 i 70. Oba kanaly dostaja podwojone
 * mono i lewy jest rowny prawemu.
 * Indeks 1 dzieli cala dluga i krotka tablice.
 * Indeks 2 dzieli cala krotka tablice.
 * Z tablica 44,1 kHz schodza sie przez linie 40.
 * Pasmo 11 ma 40..44 przy 96 kHz i 40..48 przy 44,1 kHz.
 * Z tablica 64 kHz schodza sie przez linie 88.
 * Pasmo 19 ma 88..96 przy 96 kHz i 88..100 przy 64 kHz.
 * Z tablica 24 kHz schodza sie przez linie 44.
 * Pasmo 12 ma 44..48 przy 96 kHz i 44..52 przy 24 kHz.
 * Krotkie krawedzie z 44,1 kHz schodza sie przez linie 20.
 * Pasmo 5 ma 20..24 przy 96 kHz i 20..28 przy 44,1 kHz.
 * Krotka tablica 24 kHz schodzi sie przez linie 24.
 * Pasmo 6 ma 24..32 przy 96 kHz i 24..28 przy 24 kHz.
 * PCM jest bitowo rowne indeksom 4, 1, 2, 3, 5, 6 i 7
 * na obu ramkach i obu kanalach. */
static void frame_960_fss96(void) {
    SautiAacScalableState st, alone, side, wide_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned rate[] = {4u, 1u, 2u, 3u, 5u, 6u, 7u};
    {
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 0;
        mono.frame960 = 1;
        mono.rate_index = 0;
        r1024.channels = 2;
        r1024.rate_index = 0;
        wide.channels = 2;
        wide.rate_index = 0;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 1, 100);
        scalable_body(&add, 0, 1, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 1, 100);
        scalable_body(&as_main, 0, 1, 100);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 0, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 0, 0));
        assert(sauti_aac_scalable_init(&side, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 7u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
    {
        Bits base = {0}, ms = {0}, as_ms = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 0;
        mono.frame960 = 1;
        mono.rate_index = 0;
        r1024.channels = 2;
        r1024.rate_index = 0;
        wide.channels = 2;
        wide.rate_index = 0;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 1, 100);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 1, 100);
        scalable_body(&ms, 0, 1, 70);
        window_bits(&as_ms, 0, 1, 0);
        put(&as_ms, 2, 2);
        scalable_channel_head(&as_ms, 0);
        scalable_channel_head(&as_ms, 0);
        scalable_body(&as_ms, 0, 1, 100);
        scalable_body(&as_ms, 0, 1, 70);
        au[0] = base.bytes;
        au[1] = ms.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ms);
        assert(sauti_aac_scalable_init(&st, 2, 0, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 0, 0));
        assert(sauti_aac_scalable_init(&side, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_ms.bytes, nbytes(&as_ms), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + side_pcm[i];
                want[960u + i] = one[960u + i] + side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 7u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
    {
        Bits a = {0}, b = {0}, main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig wide = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], wide_pcm[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 0;
        mono.frame960 = 1;
        mono.rate_index = 0;
        r1024.channels = 2;
        r1024.rate_index = 0;
        wide.channels = 2;
        wide.rate_index = 0;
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
        assert(sauti_aac_scalable_init(&st, 2, 0, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 0, 0));
        assert(sauti_aac_scalable_init(&side, 1, 0, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, main.bytes, nbytes(&main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, a.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, wide_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i] + 2.0f * side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) == 0);
            assert(memcmp(got, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        for (unsigned i = 0; i < 7u; i++) {
            eq_fss_rate(&st, &other, au, len, &pair, rate[i], 1920u);
            eq_fss_rate(&st, &other, au, len, &wide, rate[i], 2048u);
        }
    }
}
/* FSS przy 8 kHz, bez LTP i bez TNS. Dlugie pasmo 0 to linie 0..12,
 * trzy czworki. Krotkie pasmo 10 to linie 52..60. Bit roznicy 0 dodaje
 * 2*M, bit 1 nic nie dodaje. Maska 2 dodaje M do srodka. Przy indeksach
 * 0, 4, 6 i 8 obie jednostki sa odrzucane. Indeks 12 dzieli tablice. */
static void frame_960_fss8(void) {
    SautiAacScalableState st, alone, side, extra, wide_st, reject;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned bad_rate[] = {0u, 4u, 6u, 8u};
    {
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], at12[1920], at1024[2048];
        float junk[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        mono.frame960 = 1;
        mono.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 3, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 3, 100);
        scalable_body(&add, 0, 3, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 3, 100);
        scalable_body(&as_main, 0, 3, 100);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 11, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 11, 0));
        assert(sauti_aac_scalable_init(&side, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 2, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&extra, au, len, 2, 1, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, at1024, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_fss(&reject, au, len, 2, 1, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        Bits base = {0}, ms = {0}, as_ms = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        mono.frame960 = 1;
        mono.rate_index = 11;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 3, 100);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 3, 100);
        scalable_body(&ms, 0, 3, 70);
        window_bits(&as_ms, 0, 1, 0);
        put(&as_ms, 2, 2);
        scalable_channel_head(&as_ms, 0);
        scalable_channel_head(&as_ms, 0);
        scalable_body(&as_ms, 0, 3, 100);
        scalable_body(&as_ms, 0, 3, 70);
        au[0] = base.bytes;
        au[1] = ms.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ms);
        assert(sauti_aac_scalable_init(&st, 2, 11, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 11, 0));
        assert(sauti_aac_scalable_init(&side, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_ms.bytes, nbytes(&as_ms), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + side_pcm[i];
                want[960u + i] = one[960u + i] + side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
    }
    {
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920], at12[1920], at1024[2048];
        float junk[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        mono.frame960 = 1;
        mono.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 2, 100);
        put(&add, 4, 11);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        for (unsigned i = 0; i < 16u; i++) put(&add, 1, 0);
        upper_body(&add, 2, 10, 2, 100);
        upper_body(&add, 2, 10, 2, 70);
        window_bits(&as_main, 2, 11, 0x7f);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        upper_body(&as_main, 2, 10, 2, 100);
        upper_body(&as_main, 2, 10, 2, 70);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 11, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 11, 0));
        assert(sauti_aac_scalable_init(&side, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 2, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&extra, au, len, 2, 1, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide_st, au, len, 2, 1, &r1024, at1024, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i] + 2.0f * side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_fss(&reject, au, len, 2, 1, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
}
/* Osiem warstw przy 8 kHz, bez LTP i bez TNS. Dlugie pasmo 0 to
 * linie 0..12, trzy czworki. Krotkie pasmo 10 to linie 52..60.
 * Mono przy wezszej tablicy czyta mniej czworek. Stereo z trzema
 * czworkami na kanal jest tam odrzucane. Krotkie pasmo 10 jest
 * odrzucane tam, gdzie ma wiecej niz osiem linii. Indeks 12
 * dzieli obie tablice. */
static void frame_960_stack8_8k(void) {
    static const unsigned left_g[8] = {100u, 90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned right_g[8] = {115u, 105u, 95u, 85u, 75u, 65u, 55u, 125u};
    static const unsigned narrow[] = {8u, 4u, 6u, 0u};
    static const unsigned bad_rate[] = {0u, 4u, 6u, 8u};
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 0, 1, 0);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], 6, 1);
            scalable_body(&layer[i], 0, 3, left_g[i]);
            window_bits(&alone[i], 0, 1, 0);
            scalable_channel_head(&alone[i], 0);
            scalable_body(&alone[i], 0, 3, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableState home, extra, wide_st, narrow_st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at12[960], at1024[1024], other[4][960];
        SautiAacScalableConfig r11 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig nr[4];
        r11.frame960 = 1;
        r11.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 0, 1, 0);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], 6, 1);
            scalable_body(&layer[i], 0, 3, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        for (unsigned i = 0; i < 4u; i++) {
            nr[i] = mono_cfg();
            nr[i].frame960 = 1;
            nr[i].rate_index = narrow[i];
            assert(sauti_aac_scalable_init(&narrow_st[i], 1, narrow[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &r11, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&extra, au, len, 8, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&wide_st, au, len, 8, &r1024, at1024, &why) == 1);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            for (unsigned i = 0; i < 4u; i++) {
                assert(sauti_aac_scalable_decode_layers(&narrow_st[i], au, len, 8, &nr[i], other[i], &why) == 1);
                assert(memcmp(got, other[i], sizeof got) != 0);
            }
            assert(memcmp(other[0], other[1], sizeof other[0]) != 0);
            assert(memcmp(other[1], other[2], sizeof other[1]) == 0);
            assert(memcmp(other[1], other[3], sizeof other[1]) == 0);
        }
    }
    {
        SautiAacScalableState stack, part[8], reject;
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960], junk[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 2, 11, 0x7f);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], 4, 11);
            upper_body(&layer[i], 2, 10, 2, left_g[i]);
            window_bits(&alone[i], 2, 11, 0x7f);
            scalable_channel_head(&alone[i], 0);
            upper_body(&alone[i], 2, 10, 2, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState home, extra, wide_st;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at12[960], at1024[1024];
        SautiAacScalableConfig r11 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        r11.frame960 = 1;
        r11.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 2, 11, 0x7f);
                scalable_channel_head(&layer[i], 0);
            } else put(&layer[i], 4, 11);
            upper_body(&layer[i], 2, 10, 2, left_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &r11, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&extra, au, len, 8, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&wide_st, au, len, 8, &r1024, at1024, &why) == 1);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState stack, part[8], reject;
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], one[1920], base_pcm[1920], want[1920], junk[1920];
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) window_bits(&layer[i], 0, 1, 0);
            else put(&layer[i], 6, 1);
            put(&layer[i], 2, 0);
            if (i == 0u) {
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
            }
            scalable_body(&layer[i], 0, 3, left_g[i]);
            scalable_body(&layer[i], 0, 3, right_g[i]);
            window_bits(&alone[i], 0, 1, 0);
            put(&alone[i], 2, 0);
            scalable_channel_head(&alone[i], 0);
            scalable_channel_head(&alone[i], 0);
            scalable_body(&alone[i], 0, 3, left_g[i]);
            scalable_body(&alone[i], 0, 3, right_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState home, extra, wide_st;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], at12[1920], at1024[2048];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) window_bits(&layer[i], 0, 1, 0);
            else put(&layer[i], 6, 1);
            put(&layer[i], 2, 0);
            if (i == 0u) {
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
            }
            scalable_body(&layer[i], 0, 3, left_g[i]);
            scalable_body(&layer[i], 0, 3, right_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 2, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 2, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&extra, au, len, 8, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&wide_st, au, len, 8, &r1024, at1024, &why) == 1);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
        }
    }
    {
        SautiAacScalableState stack, part[8], reject;
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], one[1920], base_pcm[1920], want[1920], junk[1920];
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) window_bits(&layer[i], 2, 11, 0x7f);
            else put(&layer[i], 4, 11);
            put(&layer[i], 2, 0);
            if (i == 0u) {
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
            }
            upper_body(&layer[i], 2, 10, 2, left_g[i]);
            upper_body(&layer[i], 2, 10, 2, right_g[i]);
            window_bits(&alone[i], 2, 11, 0x7f);
            put(&alone[i], 2, 0);
            scalable_channel_head(&alone[i], 0);
            scalable_channel_head(&alone[i], 0);
            upper_body(&alone[i], 2, 10, 2, left_g[i]);
            upper_body(&alone[i], 2, 10, 2, right_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState home, extra, wide_st;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], at12[1920], at1024[2048];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) window_bits(&layer[i], 2, 11, 0x7f);
            else put(&layer[i], 4, 11);
            put(&layer[i], 2, 0);
            if (i == 0u) {
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
            }
            upper_body(&layer[i], 2, 10, 2, left_g[i]);
            upper_body(&layer[i], 2, 10, 2, right_g[i]);
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 2, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 2, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&extra, au, len, 8, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&wide_st, au, len, 8, &r1024, at1024, &why) == 1);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
        }
    }
}
/* Osiem warstw na ostatnim pasmie ramki 960 przy 8 kHz, bez LTP i bez TNS.
 * Warstwa 0 niesie pierwsze pasmo. Rozszerzenia niosa tylko ostatnie.
 * Dlugie mono przy indeksach 4 i 2 dekoduje sie dalej: dopelnienie bajtu
 * czyta sie jako ciche czworki, a PCM rozni sie od indeksu 11.
 * Dlugie stereo jest tam odrzucane, bo trzy czworki warstwy 0 sa poczatkiem
 * drugiego kanalu. Krotkie pasmo 14 przy indeksach 6 i 8 jest bitowo rowne.
 * Przy indeksach 0, 2 i 4 krotka jednostka jest odrzucana. Ramka 1024 tez. */
static void frame_960_stack8_8k_tail(void) {
    static const unsigned ext_l[7] = {90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned ext_r[7] = {105u, 95u, 85u, 75u, 65u, 55u, 125u};
    static const unsigned long_bad[] = {8u, 6u, 0u};
    static const unsigned stereo_bad[] = {0u, 2u, 4u, 6u, 8u};
    static const unsigned short_bad[] = {0u, 2u, 4u};
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    float long_m0[1920], short_m0[1920];
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 0, 1, 0);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 0, 3, 100);
                window_bits(&alone[i], 0, 1, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], 0, 3, 100);
            } else {
                put(&layer[i], 6, 40);
                upper_body(&layer[i], 0, 39, 4, ext_l[i - 1u]);
                window_bits(&alone[i], 0, 40, 0);
                scalable_channel_head(&alone[i], 0);
                upper_body(&alone[i], 0, 39, 4, ext_l[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableState home, extra, wide_a, wide_b, reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at12[960], other[2][960], junk[1024];
        SautiAacScalableConfig r11 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig wide[2];
        SautiAacScalableConfig r1024 = mono_cfg();
        r11.frame960 = 1;
        r11.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 0, 1, 0);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 0, 3, 100);
            } else {
                put(&layer[i], 6, 40);
                upper_body(&layer[i], 0, 39, 4, ext_l[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide_a, 1, 4, 0));
        assert(sauti_aac_scalable_init(&wide_b, 1, 2, 0));
        wide[0] = mono_cfg();
        wide[0].frame960 = 1;
        wide[0].rate_index = 4;
        wide[1] = mono_cfg();
        wide[1].frame960 = 1;
        wide[1].rate_index = 2;
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &r11, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&extra, au, len, 8, &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&wide_a, au, len, 8, &wide[0], other[0], &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&wide_b, au, len, 8, &wide[1], other[1], &why) == 1);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, other[0], sizeof got) != 0);
            assert(memcmp(got, other[1], sizeof got) != 0);
            assert(memcmp(other[0], other[1], sizeof other[0]) != 0);
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.frame960 = 1;
                bad.rate_index = long_bad[i];
                assert(sauti_aac_scalable_init(&reject, 1, long_bad[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
            assert(sauti_aac_scalable_init(&reject, 1, 11, 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState stack, part[8], reject;
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960], junk[1024];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 2, 1, 0x7f);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 2, 8, 100);
                window_bits(&alone[i], 2, 1, 0x7f);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], 2, 8, 100);
            } else {
                put(&layer[i], 4, 15);
                upper_body(&layer[i], 2, 14, 3, ext_l[i - 1u]);
                window_bits(&alone[i], 2, 15, 0x7f);
                scalable_channel_head(&alone[i], 0);
                upper_body(&alone[i], 2, 14, 3, ext_l[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.frame960 = 1;
                bad.rate_index = short_bad[i];
                assert(sauti_aac_scalable_init(&reject, 1, short_bad[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState home, same[3];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], other[3][960], junk[1024];
        SautiAacScalableConfig r11 = mono_cfg();
        SautiAacScalableConfig rs[3];
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned same_rate[3] = {12u, 6u, 8u};
        SautiAacScalableState reject;
        r11.frame960 = 1;
        r11.rate_index = 11;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 2, 1, 0x7f);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 2, 8, 100);
            } else {
                put(&layer[i], 4, 15);
                upper_body(&layer[i], 2, 14, 3, ext_l[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        for (unsigned i = 0; i < 3u; i++) {
            rs[i] = mono_cfg();
            rs[i].frame960 = 1;
            rs[i].rate_index = same_rate[i];
            assert(sauti_aac_scalable_init(&same[i], 1, same_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &r11, got, &why) == 1);
            for (unsigned i = 0; i < 3u; i++) {
                assert(sauti_aac_scalable_decode_layers(&same[i], au, len, 8, &rs[i], other[i], &why) == 1);
                assert(memcmp(got, other[i], sizeof got) == 0);
            }
            assert(sauti_aac_scalable_init(&reject, 1, 11, 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        SautiAacScalableState stack, part[8], reject;
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], one[1920], base_pcm[1920], want[1920], junk[2048];
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 0, 1, 0);
                put(&layer[i], 2, 0);
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 0, 3, 100);
                scalable_body(&layer[i], 0, 3, 100);
                window_bits(&alone[i], 0, 1, 0);
                put(&alone[i], 2, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], 0, 3, 100);
                scalable_body(&alone[i], 0, 3, 100);
            } else {
                put(&layer[i], 6, 40);
                put(&layer[i], 2, mask);
                upper_body(&layer[i], 0, 39, 4, ext_l[i - 1u]);
                upper_body(&layer[i], 0, 39, 4, ext_r[i - 1u]);
                window_bits(&alone[i], 0, 40, 0);
                put(&alone[i], 2, mask);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                upper_body(&alone[i], 0, 39, 4, ext_l[i - 1u]);
                upper_body(&alone[i], 0, 39, 4, ext_r[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
            for (unsigned i = 0; i < 5u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = stereo_bad[i];
                assert(sauti_aac_scalable_init(&reject, 2, stereo_bad[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
        if (mask == 0u) memcpy(long_m0, got, sizeof long_m0);
        else assert(memcmp(got, long_m0, sizeof got) != 0);
    }
    {
        SautiAacScalableState home, extra, reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], at12[1920], junk[2048];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 0, 1, 0);
                put(&layer[i], 2, 0);
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 0, 3, 100);
                scalable_body(&layer[i], 0, 3, 100);
            } else {
                put(&layer[i], 6, 40);
                put(&layer[i], 2, 0);
                upper_body(&layer[i], 0, 39, 4, ext_l[i - 1u]);
                upper_body(&layer[i], 0, 39, 4, ext_r[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 2, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 2, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&extra, au, len, 8, &r12, at12, &why) == 1);
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(sauti_aac_scalable_init(&reject, 2, 11, 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        SautiAacScalableState stack, part[8], reject;
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], one[1920], base_pcm[1920], want[1920], junk[2048];
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        memset(layer, 0, sizeof layer);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 2, 1, 0x7f);
                put(&layer[i], 2, 0);
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 2, 8, 100);
                scalable_body(&layer[i], 2, 8, 100);
                window_bits(&alone[i], 2, 1, 0x7f);
                put(&alone[i], 2, 0);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                scalable_body(&alone[i], 2, 8, 100);
                scalable_body(&alone[i], 2, 8, 100);
            } else {
                put(&layer[i], 4, 15);
                put(&layer[i], 2, mask);
                upper_body(&layer[i], 2, 14, 3, ext_l[i - 1u]);
                upper_body(&layer[i], 2, 14, 3, ext_r[i - 1u]);
                window_bits(&alone[i], 2, 15, 0x7f);
                put(&alone[i], 2, mask);
                scalable_channel_head(&alone[i], 0);
                scalable_channel_head(&alone[i], 0);
                upper_body(&alone[i], 2, 14, 3, ext_l[i - 1u]);
                upper_body(&alone[i], 2, 14, 3, ext_r[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &pair, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &pair, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = short_bad[i];
                assert(sauti_aac_scalable_init(&reject, 2, short_bad[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
        if (mask == 0u) memcpy(short_m0, got, sizeof short_m0);
        else assert(memcmp(got, short_m0, sizeof got) != 0);
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        SautiAacScalableState home, same[3], reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], other[3][1920], junk[2048];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig rs[3];
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned same_rate[3] = {12u, 6u, 8u};
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        r1024.channels = 2;
        r1024.rate_index = 11;
        memset(layer, 0, sizeof layer);
        for (unsigned i = 0; i < 8u; i++) {
            if (i == 0u) {
                window_bits(&layer[i], 2, 1, 0x7f);
                put(&layer[i], 2, 0);
                scalable_channel_head(&layer[i], 0);
                scalable_channel_head(&layer[i], 0);
                scalable_body(&layer[i], 2, 8, 100);
                scalable_body(&layer[i], 2, 8, 100);
            } else {
                put(&layer[i], 4, 15);
                put(&layer[i], 2, mask);
                upper_body(&layer[i], 2, 14, 3, ext_l[i - 1u]);
                upper_body(&layer[i], 2, 14, 3, ext_r[i - 1u]);
            }
            au[i] = layer[i].bytes;
            len[i] = nbytes(&layer[i]);
        }
        assert(sauti_aac_scalable_init(&home, 2, 11, 0));
        for (unsigned i = 0; i < 3u; i++) {
            rs[i] = mono_cfg();
            rs[i].channels = 2;
            rs[i].frame960 = 1;
            rs[i].rate_index = same_rate[i];
            assert(sauti_aac_scalable_init(&same[i], 2, same_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &pair, got, &why) == 1);
            for (unsigned i = 0; i < 3u; i++) {
                assert(sauti_aac_scalable_decode_layers(&same[i], au, len, 8, &rs[i], other[i], &why) == 1);
                assert(memcmp(got, other[i], sizeof got) == 0);
            }
            assert(sauti_aac_scalable_init(&reject, 2, 11, 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
}
/* LTP dlugiego okna przy 8 kHz, bez TNS. Pierwsze pasmo to linie
 * 0..12, trzy czworki, max_sfb 1. Pierwsza ramka, przy pustym
 * buforze, jest bitowo rowna ramce bez LTP. Druga rozjezdza sie
 * z przepisana referencja, bo tamta odejmuje DELAY/2. Mono przy
 * indeksach 0, 2, 4 i 6 jest bitowo rowne i rozni sie od indeksu
 * 11. Indeks 8 tez sie rozni. Stereo jest tam odrzucane: trzy
 * czworki kanalu sa poczatkiem drugiego kanalu. Indeks 12 dzieli
 * tablice. Ramka 1024 daje inny PCM. */
static void frame_960_ltp8_long(void) {
    SautiAacScalableState home, alt, lag_st, extra, wide_st, band8, same[4];
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    static const unsigned same_rate[] = {0u, 2u, 4u, 6u};
    {
        Bits on = {0}, lag = {0}, off = {0};
        SautiAacScalableConfig r8 = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig rs[4], rband = mono_cfg();
        float got[960], plain[960], lagged[960], at12[960], at8[960], at1024[1024];
        float group[4][960];
        r8.frame960 = 1;
        r8.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        rband.frame960 = 1;
        rband.rate_index = 8;
        window_bits(&on, 0, 1, 0);
        head_ltp(&on, 960, 0);
        scalable_body(&on, 0, 3, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 3, 100);
        window_bits(&off, 0, 1, 0);
        scalable_channel_head(&off, 0);
        scalable_body(&off, 0, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        assert(sauti_aac_scalable_init(&lag_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&band8, 1, 8, 0));
        for (unsigned i = 0; i < 4u; i++) {
            rs[i] = mono_cfg();
            rs[i].frame960 = 1;
            rs[i].rate_index = same_rate[i];
            assert(sauti_aac_scalable_init(&same[i], 1, same_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag_st, lag.bytes, nbytes(&lag), &r8, lagged, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_st, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&band8, on.bytes, nbytes(&on), &rband, at8, &why) == 1);
            if (frame == 0u) {
                assert(memcmp(got, plain, sizeof got) == 0);
                assert(memcmp(lagged, plain, sizeof lagged) == 0);
            } else {
                assert(memcmp(got, plain, sizeof got) != 0);
                assert(memcmp(lagged, plain, sizeof lagged) != 0);
                assert(memcmp(got, lagged, sizeof got) != 0);
            }
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 4u; i++)
                assert(sauti_aac_scalable_decode(&same[i], on.bytes, nbytes(&on), &rs[i], group[i], &why) == 1);
            assert(memcmp(group[0], group[2], sizeof group[0]) == 0);
            assert(memcmp(group[1], group[2], sizeof group[1]) == 0);
            assert(memcmp(group[3], group[2], sizeof group[3]) == 0);
            assert(memcmp(got, group[2], sizeof got) != 0);
            assert(memcmp(at8, group[2], sizeof at8) != 0);
            assert(memcmp(got, at8, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState st0, st2, lag0, lag2, off0, off2, mono, monolag;
        SautiAacScalableState extra0, extra2, wide0, wide2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 2u, 4u, 6u, 8u};
        float m0[1920], m2[1920], m0lag[1920], m2lag[1920], plain0[1920], plain2[1920];
        float mono_pcm[960], lag_pcm[960], at12[1920], at1024[2048], junk[1920];
        Bits au0 = {0}, au2 = {0}, au0lag = {0}, au2lag = {0}, au0off = {0}, au2off = {0};
        Bits mon = {0}, monlag = {0};
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        one.frame960 = 1;
        one.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        window_bits(&au0, 0, 1, 0);
        put(&au0, 2, 0);
        head_ltp(&au0, 960, 0);
        head_ltp(&au0, 960, 0);
        scalable_body(&au0, 0, 3, 100);
        scalable_body(&au0, 0, 3, 70);
        window_bits(&au2, 0, 1, 0);
        put(&au2, 2, 2);
        head_ltp(&au2, 960, 0);
        head_ltp(&au2, 960, 0);
        scalable_body(&au2, 0, 3, 100);
        scalable_body(&au2, 0, 3, 70);
        window_bits(&au0lag, 0, 1, 0);
        put(&au0lag, 2, 0);
        head_ltp(&au0lag, 256, 3);
        head_ltp(&au0lag, 256, 3);
        scalable_body(&au0lag, 0, 3, 100);
        scalable_body(&au0lag, 0, 3, 70);
        window_bits(&au2lag, 0, 1, 0);
        put(&au2lag, 2, 2);
        head_ltp(&au2lag, 256, 3);
        head_ltp(&au2lag, 256, 3);
        scalable_body(&au2lag, 0, 3, 100);
        scalable_body(&au2lag, 0, 3, 70);
        window_bits(&au0off, 0, 1, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        scalable_body(&au0off, 0, 3, 100);
        scalable_body(&au0off, 0, 3, 70);
        window_bits(&au2off, 0, 1, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        scalable_body(&au2off, 0, 3, 100);
        scalable_body(&au2off, 0, 3, 70);
        window_bits(&mon, 0, 1, 0);
        head_ltp(&mon, 960, 0);
        scalable_body(&mon, 0, 3, 100);
        window_bits(&monlag, 0, 1, 0);
        head_ltp(&monlag, 256, 3);
        scalable_body(&monlag, 0, 3, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&lag0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&lag2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 11, 0));
        assert(sauti_aac_scalable_init(&monolag, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra0, 2, 12, 0));
        assert(sauti_aac_scalable_init(&extra2, 2, 12, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag0, au0lag.bytes, nbytes(&au0lag), &pair, m0lag, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag2, au2lag.bytes, nbytes(&au2lag), &pair, m2lag, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&monolag, monlag.bytes, nbytes(&monlag), &one, lag_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra0, au0.bytes, nbytes(&au0), &r12, at12, &why) == 1);
            assert(memcmp(m0, at12, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&extra2, au2.bytes, nbytes(&au2), &r12, at12, &why) == 1);
            assert(memcmp(m2, at12, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, at1024, &why) == 1);
            assert(memcmp(m0, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, at1024, &why) == 1);
            assert(memcmp(m2, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0lag, m0lag + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2lag, m2lag + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0lag, lag_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
                assert(memcmp(m0lag, plain0, sizeof m0lag) == 0);
                assert(memcmp(m2lag, plain2, sizeof m2lag) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
                assert(memcmp(m0lag, plain0, sizeof m0lag) != 0);
                assert(memcmp(m2lag, plain2, sizeof m2lag) != 0);
                assert(memcmp(m0, m0lag, sizeof m0) != 0);
                assert(memcmp(m2, m2lag, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
            for (unsigned i = 0; i < 5u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
}
/* LTP dlugiego okna przy 8 kHz na sfb 10 i sfb 39, bez TNS.
 * Sfb 10 to linie 120..132, trzy czworki, max_sfb 11. Sfb 39
 * to linie 944..960, cztery czworki, max_sfb 40. Flaga jest
 * tylko na pasmie z energia. Pierwsza ramka jest bitowo rowna
 * ramce bez LTP. Druga rozjezdza sie, bo przepisana referencja
 * odejmuje DELAY/2. Mono na sfb 10 przy wezszych pasmach polyka
 * nadmiar. Stereo jest tam odrzucane. Sfb 39 jest odrzucane
 * takze w mono, bo pasmo jest szersze niz szesnascie linii.
 * Ramka 1024 na sfb 10 daje inny PCM. Na sfb 39 jest odrzucana.
 * Stereo ma tylko opoznienie 960. */
static void frame_960_ltp8_upper(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState home, lag_st, alt, extra, extra_lag, wide;
        SautiAacScalableState narrow[3], r4, r8, off4, off8;
        SautiAacScalableConfig r8k = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig cn[3];
        static const unsigned narrow_rate[] = {0u, 2u, 6u};
        Bits on = {0}, lag = {0}, off = {0};
        float got[960], plain[960], lagged[960], at12[960], lag12[960];
        float at4[960], at8[960], plain4[960], plain8[960], at1024[1024];
        float group[3][960];
        r8k.frame960 = 1;
        r8k.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c8.frame960 = 1;
        c8.rate_index = 8;
        window_bits(&on, 0, 11, 0);
        head_ltp_band(&on, 960, 0, 11, 10);
        upper_body(&on, 0, 10, 3, 100);
        window_bits(&lag, 0, 11, 0);
        head_ltp_band(&lag, 256, 3, 11, 10);
        upper_body(&lag, 0, 10, 3, 100);
        window_bits(&off, 0, 11, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&lag_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&extra_lag, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r8, 1, 8, 0));
        assert(sauti_aac_scalable_init(&off4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&off8, 1, 8, 0));
        for (unsigned i = 0; i < 3u; i++) {
            cn[i] = mono_cfg();
            cn[i].frame960 = 1;
            cn[i].rate_index = narrow_rate[i];
            assert(sauti_aac_scalable_init(&narrow[i], 1, narrow_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r8k, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r8k, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag_st, lag.bytes, nbytes(&lag), &r8k, lagged, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra_lag, lag.bytes, nbytes(&lag), &r12, lag12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide, on.bytes, nbytes(&on), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&r4, on.bytes, nbytes(&on), &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&off4, off.bytes, nbytes(&off), &c4, plain4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r8, on.bytes, nbytes(&on), &c8, at8, &why) == 1);
            assert(sauti_aac_scalable_decode(&off8, off.bytes, nbytes(&off), &c8, plain8, &why) == 1);
            if (frame == 0u) {
                assert(memcmp(got, plain, sizeof got) == 0);
                assert(memcmp(lagged, plain, sizeof lagged) == 0);
                assert(memcmp(at4, plain4, sizeof at4) == 0);
                assert(memcmp(at8, plain8, sizeof at8) == 0);
            } else {
                assert(memcmp(got, plain, sizeof got) != 0);
                assert(memcmp(lagged, plain, sizeof lagged) != 0);
                assert(memcmp(got, lagged, sizeof got) != 0);
                assert(memcmp(at4, plain4, sizeof at4) != 0);
                assert(memcmp(at8, plain8, sizeof at8) != 0);
            }
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(lagged, lag12, sizeof lagged) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 3u; i++)
                assert(sauti_aac_scalable_decode(&narrow[i], on.bytes, nbytes(&on), &cn[i], group[i], &why) == 1);
            assert(memcmp(group[0], group[1], sizeof group[0]) == 0);
            assert(memcmp(group[0], group[2], sizeof group[0]) == 0);
            assert(memcmp(got, group[0], sizeof got) != 0);
            assert(memcmp(at4, group[0], sizeof at4) != 0);
            assert(memcmp(got, at4, sizeof got) != 0);
            assert(memcmp(at8, at4, sizeof at8) != 0);
            assert(memcmp(got, at8, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, extra0, extra2, wide0, wide2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 2u, 4u, 6u, 8u};
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920];
        float mono_pcm[960], at12[1920], at1024[2048], junk[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        one.frame960 = 1;
        one.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        window_bits(&au0, 0, 11, 0);
        put(&au0, 2, 0);
        head_ltp_band(&au0, 960, 0, 11, 10);
        head_ltp_band(&au0, 960, 0, 11, 10);
        upper_body(&au0, 0, 10, 3, 100);
        upper_body(&au0, 0, 10, 3, 70);
        window_bits(&au2, 0, 11, 0);
        put(&au2, 2, 2);
        head_ltp_band(&au2, 960, 0, 11, 10);
        head_ltp_band(&au2, 960, 0, 11, 10);
        upper_body(&au2, 0, 10, 3, 100);
        upper_body(&au2, 0, 10, 3, 70);
        window_bits(&au0off, 0, 11, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 0, 10, 3, 100);
        upper_body(&au0off, 0, 10, 3, 70);
        window_bits(&au2off, 0, 11, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 0, 10, 3, 100);
        upper_body(&au2off, 0, 10, 3, 70);
        window_bits(&mon, 0, 11, 0);
        head_ltp_band(&mon, 960, 0, 11, 10);
        upper_body(&mon, 0, 10, 3, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra0, 2, 12, 0));
        assert(sauti_aac_scalable_init(&extra2, 2, 12, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra0, au0.bytes, nbytes(&au0), &r12, at12, &why) == 1);
            assert(memcmp(m0, at12, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&extra2, au2.bytes, nbytes(&au2), &r12, at12, &why) == 1);
            assert(memcmp(m2, at12, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, at1024, &why) == 1);
            assert(memcmp(m0, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, at1024, &why) == 1);
            assert(memcmp(m2, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
            for (unsigned i = 0; i < 5u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState home, lag_st, alt, extra, extra_lag, reject;
        SautiAacScalableConfig r8k = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 2u, 4u, 6u, 8u};
        Bits on = {0}, lag = {0}, off = {0};
        float got[960], plain[960], lagged[960], at12[960], lag12[960], junk[1024];
        r8k.frame960 = 1;
        r8k.rate_index = 11;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.rate_index = 11;
        window_bits(&on, 0, 40, 0);
        head_ltp_band(&on, 960, 0, 40, 39);
        upper_body(&on, 0, 39, 4, 100);
        window_bits(&lag, 0, 40, 0);
        head_ltp_band(&lag, 256, 3, 40, 39);
        upper_body(&lag, 0, 39, 4, 100);
        window_bits(&off, 0, 40, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 39, 4, 100);
        assert(sauti_aac_scalable_init(&home, 1, 11, 0));
        assert(sauti_aac_scalable_init(&lag_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra, 1, 12, 0));
        assert(sauti_aac_scalable_init(&extra_lag, 1, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &r8k, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &r8k, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag_st, lag.bytes, nbytes(&lag), &r8k, lagged, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra, on.bytes, nbytes(&on), &r12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra_lag, lag.bytes, nbytes(&lag), &r12, lag12, &why) == 1);
            if (frame == 0u) {
                assert(memcmp(got, plain, sizeof got) == 0);
                assert(memcmp(lagged, plain, sizeof lagged) == 0);
            } else {
                assert(memcmp(got, plain, sizeof got) != 0);
                assert(memcmp(lagged, plain, sizeof lagged) != 0);
                assert(memcmp(got, lagged, sizeof got) != 0);
            }
            assert(memcmp(got, at12, sizeof got) == 0);
            assert(memcmp(lagged, lag12, sizeof lagged) == 0);
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 5u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, on.bytes, nbytes(&on), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
            assert(sauti_aac_scalable_init(&reject, 1, 11, 0));
            assert(sauti_aac_scalable_decode(&reject, on.bytes, nbytes(&on), &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, extra0, extra2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 2u, 4u, 6u, 8u};
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920];
        float mono_pcm[960], at12[1920], junk[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        one.frame960 = 1;
        one.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r1024.channels = 2;
        r1024.rate_index = 11;
        window_bits(&au0, 0, 40, 0);
        put(&au0, 2, 0);
        head_ltp_band(&au0, 960, 0, 40, 39);
        head_ltp_band(&au0, 960, 0, 40, 39);
        upper_body(&au0, 0, 39, 4, 100);
        upper_body(&au0, 0, 39, 4, 70);
        window_bits(&au2, 0, 40, 0);
        put(&au2, 2, 2);
        head_ltp_band(&au2, 960, 0, 40, 39);
        head_ltp_band(&au2, 960, 0, 40, 39);
        upper_body(&au2, 0, 39, 4, 100);
        upper_body(&au2, 0, 39, 4, 70);
        window_bits(&au0off, 0, 40, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 0, 39, 4, 100);
        upper_body(&au0off, 0, 39, 4, 70);
        window_bits(&au2off, 0, 40, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 0, 39, 4, 100);
        upper_body(&au2off, 0, 39, 4, 70);
        window_bits(&mon, 0, 40, 0);
        head_ltp_band(&mon, 960, 0, 40, 39);
        upper_body(&mon, 0, 39, 4, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 11, 0));
        assert(sauti_aac_scalable_init(&extra0, 2, 12, 0));
        assert(sauti_aac_scalable_init(&extra2, 2, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&extra0, au0.bytes, nbytes(&au0), &r12, at12, &why) == 1);
            assert(memcmp(m0, at12, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&extra2, au2.bytes, nbytes(&au2), &r12, at12, &why) == 1);
            assert(memcmp(m2, at12, sizeof m2) == 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
            for (unsigned i = 0; i < 5u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
            assert(sauti_aac_scalable_init(&reject, 2, 11, 0));
            assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, 11, 0));
            assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &r1024, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
}
/* TNS dlugiego okna przy 16 kHz, bez LTP. Sfb 11 to linie 88..100,
 * trzy czworki, max_sfb 12. Filtr dlugosci 31 schodzi od 42 pasm
 * do pasma 11. Przy 24, 44,1 i 64 kHz ten sam filtr jest pusty.
 * Przy 96 i 8 kHz obejmuje inne linie. Indeksy 9 i 10 dziela
 * tablice. Ramka 1024 ma 43 pasma, wiec filtr jest pusty. Stereo
 * przy indeksach 0, 2, 4 i 6 jest odrzucane. */
static void frame_960_tns16(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState home, alt, r9, r10, r11, off11, r12, wide, wide_off;
        Bits on = {0}, off = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        float got[960], plain[960], at9[960], at10[960], at11[960], plain11[960], at12[960];
        float at1024[1024], off1024[1024];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.frame960 = 1;
        c12.rate_index = 12;
        c1024.rate_index = 8;
        window_bits(&on, 0, 12, 0);
        head_tns(&on, 1, 31, 2);
        upper_body(&on, 0, 11, 3, 100);
        window_bits(&off, 0, 12, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 11, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&r11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&off11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r12, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &c8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9, on.bytes, nbytes(&on), &c9, at9, &why) == 1);
            assert(sauti_aac_scalable_decode(&r10, on.bytes, nbytes(&on), &c10, at10, &why) == 1);
            assert(sauti_aac_scalable_decode(&r11, on.bytes, nbytes(&on), &c11, at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&off11, off.bytes, nbytes(&off), &c11, plain11, &why) == 1);
            assert(sauti_aac_scalable_decode(&r12, on.bytes, nbytes(&on), &c12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide, on.bytes, nbytes(&on), &c1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, off.bytes, nbytes(&off), &c1024, off1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(at9, got, sizeof at9) == 0);
            assert(memcmp(at10, got, sizeof at10) == 0);
            assert(memcmp(at11, got, sizeof at11) != 0);
            assert(memcmp(at11, plain11, sizeof at11) != 0);
            assert(memcmp(at12, at11, sizeof at12) == 0);
            assert(memcmp(at1024, off1024, sizeof at1024) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableState home, empty_on[3], empty_off[3], same, r0, r0off;
        static const unsigned empty_rate[] = {2u, 4u, 6u};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig empty_cfg[3];
        SautiAacScalableConfig c7 = mono_cfg();
        SautiAacScalableConfig c0 = mono_cfg();
        Bits on = {0}, off = {0};
        float got[960], empty_pcm[3][960], empty_off_pcm[3][960], at7[960], at0[960], plain0[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c7.frame960 = 1;
        c7.rate_index = 7;
        c0.frame960 = 1;
        c0.rate_index = 0;
        window_bits(&on, 0, 12, 0);
        head_tns(&on, 1, 31, 2);
        upper_body(&on, 0, 11, 3, 100);
        window_bits(&off, 0, 12, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 11, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&same, 1, 7, 0));
        assert(sauti_aac_scalable_init(&r0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&r0off, 1, 0, 0));
        for (unsigned i = 0; i < 3u; i++) {
            empty_cfg[i] = mono_cfg();
            empty_cfg[i].frame960 = 1;
            empty_cfg[i].rate_index = empty_rate[i];
            assert(sauti_aac_scalable_init(&empty_on[i], 1, empty_rate[i], 0));
            assert(sauti_aac_scalable_init(&empty_off[i], 1, empty_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&same, on.bytes, nbytes(&on), &c7, at7, &why) == 1);
            assert(sauti_aac_scalable_decode(&r0, on.bytes, nbytes(&on), &c0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&r0off, off.bytes, nbytes(&off), &c0, plain0, &why) == 1);
            assert(memcmp(at0, plain0, sizeof at0) != 0);
            assert(memcmp(at0, got, sizeof at0) != 0);
            for (unsigned i = 0; i < 3u; i++) {
                assert(sauti_aac_scalable_decode(&empty_on[i], on.bytes, nbytes(&on), &empty_cfg[i], empty_pcm[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&empty_off[i], off.bytes, nbytes(&off), &empty_cfg[i], empty_off_pcm[i], &why) == 1);
                assert(memcmp(empty_pcm[i], empty_off_pcm[i], sizeof empty_pcm[i]) == 0);
                assert(memcmp(got, empty_pcm[i], sizeof got) != 0);
            }
            assert(memcmp(at7, empty_pcm[2], sizeof at7) == 0);
            assert(memcmp(empty_pcm[0], empty_pcm[1], sizeof empty_pcm[0]) != 0);
            assert(memcmp(empty_pcm[0], empty_pcm[2], sizeof empty_pcm[0]) != 0);
            assert(memcmp(empty_pcm[1], empty_pcm[2], sizeof empty_pcm[1]) != 0);
        }
    }
    {
        SautiAacScalableState stack, base_st, ext_st, alt;
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 8;
        window_bits(&base, 0, 1, 0);
        head_tns(&base, 1, 31, 2);
        upper_body(&base, 0, 0, 2, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 0, 2, 100);
        put(&ext, 6, 12);
        upper_body(&ext, 0, 11, 3, 70);
        window_bits(&alone, 0, 12, 0);
        head_tns(&alone, 1, 31, 2);
        upper_body(&alone, 0, 11, 3, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, wide0, wide2, wide_off0, wide_off2;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920], mono_pcm[960];
        float at1024[2048], off1024[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        r1024.channels = 2;
        r1024.rate_index = 8;
        window_bits(&au0, 0, 12, 0);
        put(&au0, 2, 0);
        head_tns(&au0, 1, 31, 2);
        head_tns(&au0, 1, 31, 1);
        upper_body(&au0, 0, 11, 3, 100);
        upper_body(&au0, 0, 11, 3, 70);
        window_bits(&au2, 0, 12, 0);
        put(&au2, 2, 2);
        head_tns(&au2, 1, 31, 2);
        head_tns(&au2, 1, 31, 1);
        upper_body(&au2, 0, 11, 3, 100);
        upper_body(&au2, 0, 11, 3, 70);
        window_bits(&au0off, 0, 12, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 0, 11, 3, 100);
        upper_body(&au0off, 0, 11, 3, 70);
        window_bits(&au2off, 0, 12, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 0, 11, 3, 100);
        upper_body(&au2off, 0, 11, 3, 70);
        window_bits(&mon, 0, 12, 0);
        head_tns(&mon, 1, 31, 2);
        upper_body(&mon, 0, 11, 3, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off0, au0off.bytes, nbytes(&au0off), &r1024, off1024, &why) == 1);
            assert(memcmp(at1024, off1024, sizeof at1024) == 0);
            assert(memcmp(m0, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off2, au2off.bytes, nbytes(&au2off), &r1024, off1024, &why) == 1);
            assert(memcmp(at1024, off1024, sizeof at1024) == 0);
            assert(memcmp(m2, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, plain0, sizeof m0) != 0);
            assert(memcmp(m2, plain2, sizeof m2) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
        }
    }
    {
        SautiAacScalableState st0, st2, r9_0, r9_2, r10_0, r10_2, r11_0, r11_2, r12_0, r12_2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 2u, 4u, 6u};
        Bits au0 = {0}, au2 = {0};
        float m0[1920], m2[1920], at9[1920], at10[1920], at11[1920], at12[1920], junk[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        c9.channels = 2;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.channels = 2;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c11.channels = 2;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.channels = 2;
        c12.frame960 = 1;
        c12.rate_index = 12;
        window_bits(&au0, 0, 12, 0);
        put(&au0, 2, 0);
        head_tns(&au0, 1, 31, 2);
        head_tns(&au0, 1, 31, 1);
        upper_body(&au0, 0, 11, 3, 100);
        upper_body(&au0, 0, 11, 3, 70);
        window_bits(&au2, 0, 12, 0);
        put(&au2, 2, 2);
        head_tns(&au2, 1, 31, 2);
        head_tns(&au2, 1, 31, 1);
        upper_body(&au2, 0, 11, 3, 100);
        upper_body(&au2, 0, 11, 3, 70);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&r9_0, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r9_2, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r10_0, 2, 10, 0));
        assert(sauti_aac_scalable_init(&r10_2, 2, 10, 0));
        assert(sauti_aac_scalable_init(&r11_0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&r11_2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&r12_0, 2, 12, 0));
        assert(sauti_aac_scalable_init(&r12_2, 2, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9_0, au0.bytes, nbytes(&au0), &c9, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r9_2, au2.bytes, nbytes(&au2), &c9, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r10_0, au0.bytes, nbytes(&au0), &c10, at10, &why) == 1);
            assert(memcmp(at10, m0, sizeof at10) == 0);
            assert(sauti_aac_scalable_decode(&r10_2, au2.bytes, nbytes(&au2), &c10, at10, &why) == 1);
            assert(memcmp(at10, m2, sizeof at10) == 0);
            assert(sauti_aac_scalable_decode(&r11_0, au0.bytes, nbytes(&au0), &c11, at11, &why) == 1);
            assert(memcmp(at11, m0, sizeof at11) != 0);
            assert(sauti_aac_scalable_decode(&r11_2, au2.bytes, nbytes(&au2), &c11, at12, &why) == 1);
            assert(memcmp(at12, m2, sizeof at12) != 0);
            assert(sauti_aac_scalable_decode(&r12_0, au0.bytes, nbytes(&au0), &c12, at9, &why) == 1);
            assert(memcmp(at9, at11, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r12_2, au2.bytes, nbytes(&au2), &c12, at10, &why) == 1);
            assert(memcmp(at10, at12, sizeof at10) == 0);
        }
        for (unsigned i = 0; i < 4u; i++) {
            SautiAacScalableConfig bad = mono_cfg();
            bad.channels = 2;
            bad.frame960 = 1;
            bad.rate_index = bad_rate[i];
            assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        /* Stos stereo, maska 2. Pierwsze pasmo ma osiem linii, wiec baza
         * niesie dwie czworki. Rozszerzenie nie ma drugiego tns_data. */
        SautiAacScalableState stack, base_st, ext_st, alt;
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        window_bits(&base, 0, 1, 0);
        put(&base, 2, 2);
        head_tns(&base, 1, 31, 2);
        head_tns(&base, 1, 31, 1);
        upper_body(&base, 0, 0, 2, 100);
        upper_body(&base, 0, 0, 2, 70);
        window_bits(&plain, 0, 1, 0);
        put(&plain, 2, 2);
        scalable_channel_head(&plain, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 0, 2, 100);
        upper_body(&plain, 0, 0, 2, 70);
        put(&ext, 6, 12);
        put(&ext, 2, 2);
        upper_body(&ext, 0, 11, 3, 80);
        upper_body(&ext, 0, 11, 3, 60);
        window_bits(&alone, 0, 12, 0);
        put(&alone, 2, 2);
        head_tns(&alone, 1, 31, 2);
        head_tns(&alone, 1, 31, 1);
        upper_body(&alone, 0, 11, 3, 80);
        upper_body(&alone, 0, 11, 3, 60);
        put(&drop, 6, 0);
        put(&drop, 2, 0);
        scalable_body(&drop, 0, 0, 0);
        scalable_body(&drop, 0, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &pair, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 1920);
            assert(near_pcm(got, sum, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
}
/* TNS krotkiego okna przy 16 kHz, bez LTP. Pasmo 10 to linie 48..60,
 * trzy czworki na okno, max_sfb 11. Filtr dlugosci 5 schodzi od 15
 * pasm do pasma 10. Przy 96 i 64 kHz pasmo ma 28 linii, wiec jednostka
 * jest odrzucana. Przy 8 kHz ma osiem linii: mono polyka trzecia
 * czworke, stereo jest odrzucane. Indeksy 9 i 10 dziela tablice 16 kHz,
 * 3 i 5 tablice 44,1 kHz, a 7 tablice 24 kHz. Ramka 1024 ma te same
 * linie 48..60, filtr zostaje aktywny, a PCM rozni dlugosc MDCT. */
static void frame_960_tns16_short(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState home, alt, r9, r10, r11, off11, r12, wide, wide_off;
        Bits on = {0}, off = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        float got[960], plain[960], at9[960], at10[960], at11[960], plain11[960], at12[960];
        float at1024[1024], off1024[1024];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.frame960 = 1;
        c12.rate_index = 12;
        c1024.rate_index = 8;
        window_bits(&on, 2, 11, 0x7f);
        head_tns_short(&on, 5, 2);
        upper_body(&on, 2, 10, 3, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&r11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&off11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r12, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &c8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9, on.bytes, nbytes(&on), &c9, at9, &why) == 1);
            assert(sauti_aac_scalable_decode(&r10, on.bytes, nbytes(&on), &c10, at10, &why) == 1);
            assert(sauti_aac_scalable_decode(&r11, on.bytes, nbytes(&on), &c11, at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&off11, off.bytes, nbytes(&off), &c11, plain11, &why) == 1);
            assert(sauti_aac_scalable_decode(&r12, on.bytes, nbytes(&on), &c12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide, on.bytes, nbytes(&on), &c1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, off.bytes, nbytes(&off), &c1024, off1024, &why) == 1);
            assert(memcmp(got, plain, sizeof got) != 0);
            assert(memcmp(at9, got, sizeof at9) == 0);
            assert(memcmp(at10, got, sizeof at10) == 0);
            assert(memcmp(at11, got, sizeof at11) != 0);
            assert(memcmp(at11, plain11, sizeof at11) != 0);
            assert(memcmp(at12, at11, sizeof at12) == 0);
            assert(memcmp(at1024, off1024, sizeof at1024) != 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableState home, r4, r4off, r6, r6off, r3, r5, r7;
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        Bits on = {0}, off = {0};
        float got[960], at4[960], off4[960], at6[960], off6[960], at3[960], at5[960], at7[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.frame960 = 1;
        c6.rate_index = 6;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&on, 2, 11, 0x7f);
        head_tns_short(&on, 5, 2);
        upper_body(&on, 2, 10, 3, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r4off, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r6, 1, 6, 0));
        assert(sauti_aac_scalable_init(&r6off, 1, 6, 0));
        assert(sauti_aac_scalable_init(&r3, 1, 3, 0));
        assert(sauti_aac_scalable_init(&r5, 1, 5, 0));
        assert(sauti_aac_scalable_init(&r7, 1, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r4, on.bytes, nbytes(&on), &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r4off, off.bytes, nbytes(&off), &c4, off4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r6, on.bytes, nbytes(&on), &c6, at6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r6off, off.bytes, nbytes(&off), &c6, off6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3, on.bytes, nbytes(&on), &c3, at3, &why) == 1);
            assert(sauti_aac_scalable_decode(&r5, on.bytes, nbytes(&on), &c5, at5, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7, on.bytes, nbytes(&on), &c7, at7, &why) == 1);
            assert(memcmp(at4, off4, sizeof at4) != 0);
            assert(memcmp(at4, got, sizeof at4) != 0);
            assert(memcmp(at3, at4, sizeof at3) == 0);
            assert(memcmp(at5, at4, sizeof at5) == 0);
            assert(memcmp(at6, off6, sizeof at6) != 0);
            assert(memcmp(at6, got, sizeof at6) != 0);
            assert(memcmp(at6, at4, sizeof at6) != 0);
            assert(memcmp(at7, at6, sizeof at7) == 0);
        }
    }
    {
        SautiAacScalableState stack, base_st, ext_st, alt;
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        SautiAacScalableConfig cfg = mono_cfg();
        cfg.frame960 = 1;
        cfg.rate_index = 8;
        window_bits(&base, 2, 1, 0x7f);
        head_tns_short(&base, 5, 2);
        upper_body(&base, 2, 0, 1, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 0, 1, 100);
        put(&ext, 4, 11);
        upper_body(&ext, 2, 10, 3, 70);
        window_bits(&alone, 2, 11, 0x7f);
        head_tns_short(&alone, 5, 2);
        upper_body(&alone, 2, 10, 3, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, wide0, wide2, wide_off0, wide_off2;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920], mono_pcm[960];
        float at1024[2048], off1024[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        r1024.channels = 2;
        r1024.rate_index = 8;
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        head_tns_short(&au0, 5, 2);
        head_tns_short(&au0, 5, 1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        head_tns_short(&au2, 5, 2);
        head_tns_short(&au2, 5, 1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        window_bits(&au0off, 2, 11, 0x7f);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 2, 10, 3, 100);
        upper_body(&au0off, 2, 10, 3, 70);
        window_bits(&au2off, 2, 11, 0x7f);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 2, 10, 3, 100);
        upper_body(&au2off, 2, 10, 3, 70);
        window_bits(&mon, 2, 11, 0x7f);
        head_tns_short(&mon, 5, 2);
        upper_body(&mon, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off0, au0off.bytes, nbytes(&au0off), &r1024, off1024, &why) == 1);
            assert(memcmp(at1024, off1024, sizeof at1024) != 0);
            assert(memcmp(m0, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off2, au2off.bytes, nbytes(&au2off), &r1024, off1024, &why) == 1);
            assert(memcmp(at1024, off1024, sizeof at1024) != 0);
            assert(memcmp(m2, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, plain0, sizeof m0) != 0);
            assert(memcmp(m2, plain2, sizeof m2) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
        }
    }
    {
        SautiAacScalableState st0, st2, r9_0, r9_2, r10_0, r10_2, r4_0, r4_2, r6_0, r6_2;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        Bits au0 = {0}, au2 = {0};
        float m0[1920], m2[1920], at9[1920], at4[1920], at6[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        c9.channels = 2;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.channels = 2;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c4.channels = 2;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.channels = 2;
        c6.frame960 = 1;
        c6.rate_index = 6;
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        head_tns_short(&au0, 5, 2);
        head_tns_short(&au0, 5, 1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        head_tns_short(&au2, 5, 2);
        head_tns_short(&au2, 5, 1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&r9_0, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r9_2, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r10_0, 2, 10, 0));
        assert(sauti_aac_scalable_init(&r10_2, 2, 10, 0));
        assert(sauti_aac_scalable_init(&r4_0, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r4_2, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r6_0, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r6_2, 2, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9_0, au0.bytes, nbytes(&au0), &c9, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r9_2, au2.bytes, nbytes(&au2), &c9, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r10_0, au0.bytes, nbytes(&au0), &c10, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r10_2, au2.bytes, nbytes(&au2), &c10, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r4_0, au0.bytes, nbytes(&au0), &c4, at4, &why) == 1);
            assert(memcmp(at4, m0, sizeof at4) != 0);
            assert(sauti_aac_scalable_decode(&r4_2, au2.bytes, nbytes(&au2), &c4, at6, &why) == 1);
            assert(memcmp(at6, m2, sizeof at6) != 0);
            assert(sauti_aac_scalable_decode(&r6_0, au0.bytes, nbytes(&au0), &c6, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) != 0);
            assert(memcmp(at9, at4, sizeof at9) != 0);
            assert(sauti_aac_scalable_decode(&r6_2, au2.bytes, nbytes(&au2), &c6, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) != 0);
            assert(memcmp(at9, at6, sizeof at9) != 0);
        }
    }
    {
        SautiAacScalableState r4_0, r3_0, r5_0, r6_0, r7_0, r4_2, r3_2, r5_2, r6_2, r7_2;
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        Bits au0 = {0}, au2 = {0};
        float a4[1920], a3[1920], a6[1920];
        c4.channels = 2;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c3.channels = 2;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.channels = 2;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c6.channels = 2;
        c6.frame960 = 1;
        c6.rate_index = 6;
        c7.channels = 2;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        head_tns_short(&au0, 5, 2);
        head_tns_short(&au0, 5, 1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        head_tns_short(&au2, 5, 2);
        head_tns_short(&au2, 5, 1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        assert(sauti_aac_scalable_init(&r4_0, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r3_0, 2, 3, 0));
        assert(sauti_aac_scalable_init(&r5_0, 2, 5, 0));
        assert(sauti_aac_scalable_init(&r6_0, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r7_0, 2, 7, 0));
        assert(sauti_aac_scalable_init(&r4_2, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r3_2, 2, 3, 0));
        assert(sauti_aac_scalable_init(&r5_2, 2, 5, 0));
        assert(sauti_aac_scalable_init(&r6_2, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r7_2, 2, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&r4_0, au0.bytes, nbytes(&au0), &c4, a4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3_0, au0.bytes, nbytes(&au0), &c3, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r5_0, au0.bytes, nbytes(&au0), &c5, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r6_0, au0.bytes, nbytes(&au0), &c6, a6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7_0, au0.bytes, nbytes(&au0), &c7, a3, &why) == 1);
            assert(memcmp(a3, a6, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r4_2, au2.bytes, nbytes(&au2), &c4, a4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3_2, au2.bytes, nbytes(&au2), &c3, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r5_2, au2.bytes, nbytes(&au2), &c5, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r6_2, au2.bytes, nbytes(&au2), &c6, a6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7_2, au2.bytes, nbytes(&au2), &c7, a3, &why) == 1);
            assert(memcmp(a3, a6, sizeof a3) == 0);
        }
    }
    {
        /* Stos stereo, maska 2. Pierwsze pasmo ma cztery linie, wiec baza
         * niesie jedna czworke na okno. Rozszerzenie nie ma drugiego tns_data. */
        SautiAacScalableState stack, base_st, ext_st, alt;
        Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        window_bits(&base, 2, 1, 0x7f);
        put(&base, 2, 2);
        head_tns_short(&base, 5, 2);
        head_tns_short(&base, 5, 1);
        upper_body(&base, 2, 0, 1, 100);
        upper_body(&base, 2, 0, 1, 70);
        window_bits(&plain, 2, 1, 0x7f);
        put(&plain, 2, 2);
        scalable_channel_head(&plain, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 0, 1, 100);
        upper_body(&plain, 2, 0, 1, 70);
        put(&ext, 4, 11);
        put(&ext, 2, 2);
        upper_body(&ext, 2, 10, 3, 80);
        upper_body(&ext, 2, 10, 3, 60);
        window_bits(&alone, 2, 11, 0x7f);
        put(&alone, 2, 2);
        head_tns_short(&alone, 5, 2);
        head_tns_short(&alone, 5, 1);
        upper_body(&alone, 2, 10, 3, 80);
        upper_body(&alone, 2, 10, 3, 60);
        put(&drop, 4, 0);
        put(&drop, 2, 0);
        scalable_body(&drop, 2, 0, 0);
        scalable_body(&drop, 2, 0, 0);
        assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, plain.bytes, nbytes(&plain), &pair, plain_pcm, &why) == 1);
            assert(memcmp(base_pcm, plain_pcm, sizeof base_pcm) == 0);
        }
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 1920);
            assert(near_pcm(got, sum, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
        au[1] = drop.bytes;
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
    }
    {
        SautiAacScalableState reject;
        static const unsigned mono_bad[] = {0u, 2u};
        static const unsigned stereo_bad[] = {0u, 2u, 11u, 12u};
        Bits au = {0}, au0 = {0}, au2 = {0};
        float junk[1920];
        window_bits(&au, 2, 11, 0x7f);
        head_tns_short(&au, 5, 2);
        upper_body(&au, 2, 10, 3, 100);
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        head_tns_short(&au0, 5, 2);
        head_tns_short(&au0, 5, 1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        head_tns_short(&au2, 5, 2);
        head_tns_short(&au2, 5, 1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        for (unsigned i = 0; i < 2u; i++) {
            SautiAacScalableConfig bad = mono_cfg();
            bad.frame960 = 1;
            bad.rate_index = mono_bad[i];
            assert(sauti_aac_scalable_init(&reject, 1, mono_bad[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au.bytes, nbytes(&au), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
        for (unsigned i = 0; i < 4u; i++) {
            SautiAacScalableConfig bad = mono_cfg();
            bad.channels = 2;
            bad.frame960 = 1;
            bad.rate_index = stereo_bad[i];
            assert(sauti_aac_scalable_init(&reject, 2, stereo_bad[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, stereo_bad[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
}
/* LTP krotkiego okna przy 16 kHz, bez TNS, pasmo 10, linie 48..60.
 * Predyktor siega co najwyzej osmiu pasm, wiec ta energia lezy poza nim.
 * Trzy czworki na okno. Szersze pasmo przy 96 i 64 kHz jest odrzucane.
 * Przy 8 kHz mono polyka trzecia czworke, a stereo jest odrzucane.
 * Indeksy 9 i 10, 3 i 5 oraz 7 dziela tablice. Opoznienie 256 rusza
 * druga ramke. Ramka 1024 zachowuje linie 48..60 i daje inny PCM. */
static void frame_960_ltp16_short(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState home, alt, lag_st, r9, r10, wide, wide_off, wide_lag;
        Bits on = {0}, off = {0}, lag = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        float got[960], plain[960], lagged[960], at9[960], at10[960];
        float at1024[1024], off1024[1024], lag1024[1024];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c1024.rate_index = 8;
        window_bits(&on, 2, 11, 0x7f);
        short_payload(&on, 1024, 0, 0xffu, -1);
        upper_body(&on, 2, 10, 3, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 3, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 8, 0));
        assert(sauti_aac_scalable_init(&lag_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_lag, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &c8, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag_st, lag.bytes, nbytes(&lag), &c8, lagged, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9, on.bytes, nbytes(&on), &c9, at9, &why) == 1);
            assert(sauti_aac_scalable_decode(&r10, on.bytes, nbytes(&on), &c10, at10, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide, on.bytes, nbytes(&on), &c1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, off.bytes, nbytes(&off), &c1024, off1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_lag, lag.bytes, nbytes(&lag), &c1024, lag1024, &why) == 1);
            assert(memcmp(at9, got, sizeof at9) == 0);
            assert(memcmp(at10, got, sizeof at10) == 0);
            assert(memcmp(got, at1024, sizeof got) != 0);
            if (frame == 0u) {
                assert(memcmp(got, plain, sizeof got) == 0);
                assert(memcmp(lagged, plain, sizeof lagged) == 0);
                assert(memcmp(at1024, off1024, sizeof at1024) == 0);
                assert(memcmp(lag1024, at1024, sizeof lag1024) == 0);
            } else {
                assert(memcmp(lagged, plain, sizeof lagged) != 0);
                assert(memcmp(lagged, got, sizeof lagged) != 0);
                assert(memcmp(lag1024, at1024, sizeof lag1024) != 0);
            }
            assert(any_nonzero(got, 960));
        }
    }
    {
        SautiAacScalableState r4, r4off, r4lag, r6, r6off, r6lag;
        Bits on = {0}, off = {0}, lag = {0};
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        float at4[960], off4[960], lag4[960], at6[960], off6[960], lag6[960];
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.frame960 = 1;
        c6.rate_index = 6;
        window_bits(&on, 2, 11, 0x7f);
        short_payload(&on, 1024, 0, 0xffu, -1);
        upper_body(&on, 2, 10, 3, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 3, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r4off, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r4lag, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r6, 1, 6, 0));
        assert(sauti_aac_scalable_init(&r6off, 1, 6, 0));
        assert(sauti_aac_scalable_init(&r6lag, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&r4, on.bytes, nbytes(&on), &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r4off, off.bytes, nbytes(&off), &c4, off4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r4lag, lag.bytes, nbytes(&lag), &c4, lag4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r6, on.bytes, nbytes(&on), &c6, at6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r6off, off.bytes, nbytes(&off), &c6, off6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r6lag, lag.bytes, nbytes(&lag), &c6, lag6, &why) == 1);
            assert(memcmp(at6, at4, sizeof at6) != 0);
            if (frame == 0u) {
                assert(memcmp(at4, off4, sizeof at4) == 0);
                assert(memcmp(lag4, off4, sizeof lag4) == 0);
                assert(memcmp(at6, off6, sizeof at6) == 0);
                assert(memcmp(lag6, off6, sizeof lag6) == 0);
            } else {
                assert(memcmp(lag4, off4, sizeof lag4) != 0);
                assert(memcmp(lag4, at4, sizeof lag4) != 0);
                assert(memcmp(lag6, off6, sizeof lag6) != 0);
                assert(memcmp(lag6, at6, sizeof lag6) != 0);
            }
        }
    }
    {
        SautiAacScalableState home, r4, r3, r5, r6, r7;
        Bits on = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        float got[960], at4[960], at3[960], at6[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c6.frame960 = 1;
        c6.rate_index = 6;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&on, 2, 11, 0x7f);
        short_payload(&on, 1024, 0, 0xffu, -1);
        upper_body(&on, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r3, 1, 3, 0));
        assert(sauti_aac_scalable_init(&r5, 1, 5, 0));
        assert(sauti_aac_scalable_init(&r6, 1, 6, 0));
        assert(sauti_aac_scalable_init(&r7, 1, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r4, on.bytes, nbytes(&on), &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3, on.bytes, nbytes(&on), &c3, at3, &why) == 1);
            assert(memcmp(at3, at4, sizeof at3) == 0);
            assert(sauti_aac_scalable_decode(&r5, on.bytes, nbytes(&on), &c5, at3, &why) == 1);
            assert(memcmp(at3, at4, sizeof at3) == 0);
            assert(sauti_aac_scalable_decode(&r6, on.bytes, nbytes(&on), &c6, at6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7, on.bytes, nbytes(&on), &c7, at3, &why) == 1);
            assert(memcmp(at3, at6, sizeof at3) == 0);
            assert(memcmp(at4, got, sizeof at4) != 0);
            assert(memcmp(at6, got, sizeof at6) != 0);
            assert(memcmp(at6, at4, sizeof at6) != 0);
        }
    }
    {
        SautiAacScalableState home, r11, off11, lag11, r12;
        Bits on = {0}, off = {0}, lag = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        float got[960], at11[960], plain11[960], lagged11[960], at12[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.frame960 = 1;
        c12.rate_index = 12;
        window_bits(&on, 2, 11, 0x7f);
        short_payload(&on, 1024, 0, 0xffu, -1);
        upper_body(&on, 2, 10, 3, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 3, 100);
        window_bits(&off, 2, 11, 0x7f);
        scalable_channel_head(&off, 0);
        upper_body(&off, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&off11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&lag11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r12, 1, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r11, on.bytes, nbytes(&on), &c11, at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&off11, off.bytes, nbytes(&off), &c11, plain11, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag11, lag.bytes, nbytes(&lag), &c11, lagged11, &why) == 1);
            assert(sauti_aac_scalable_decode(&r12, on.bytes, nbytes(&on), &c12, at12, &why) == 1);
            assert(memcmp(at11, got, sizeof at11) != 0);
            assert(memcmp(at12, at11, sizeof at12) == 0);
            if (frame == 0u) {
                assert(memcmp(at11, plain11, sizeof at11) == 0);
                assert(memcmp(lagged11, plain11, sizeof lagged11) == 0);
            } else {
                assert(memcmp(lagged11, plain11, sizeof lagged11) != 0);
                assert(memcmp(lagged11, at11, sizeof lagged11) != 0);
            }
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, wide0, wide2, wide_off0, wide_off2;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920], mono_pcm[960];
        float at1024[2048], off1024[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        r1024.channels = 2;
        r1024.rate_index = 8;
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        window_bits(&au0off, 2, 11, 0x7f);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 2, 10, 3, 100);
        upper_body(&au0off, 2, 10, 3, 70);
        window_bits(&au2off, 2, 11, 0x7f);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 2, 10, 3, 100);
        upper_body(&au2off, 2, 10, 3, 70);
        window_bits(&mon, 2, 11, 0x7f);
        short_payload(&mon, 1024, 0, 0xffu, -1);
        upper_body(&mon, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off0, au0off.bytes, nbytes(&au0off), &r1024, off1024, &why) == 1);
            if (frame == 0u) assert(memcmp(at1024, off1024, sizeof at1024) == 0);
            assert(memcmp(m0, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off2, au2off.bytes, nbytes(&au2off), &r1024, off1024, &why) == 1);
            if (frame == 0u) assert(memcmp(at1024, off1024, sizeof at1024) == 0);
            assert(memcmp(m2, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
            }
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m2, mono_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
        }
    }
    {
        SautiAacScalableState st0, st2, r9_0, r9_2, r10_0, r10_2, r4_0, r4_2, r6_0, r6_2;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        Bits au0 = {0}, au2 = {0};
        float m0[1920], m2[1920], at9[1920], at4[1920], at6[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        c9.channels = 2;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.channels = 2;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c4.channels = 2;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.channels = 2;
        c6.frame960 = 1;
        c6.rate_index = 6;
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&r9_0, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r9_2, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r10_0, 2, 10, 0));
        assert(sauti_aac_scalable_init(&r10_2, 2, 10, 0));
        assert(sauti_aac_scalable_init(&r4_0, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r4_2, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r6_0, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r6_2, 2, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9_0, au0.bytes, nbytes(&au0), &c9, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r9_2, au2.bytes, nbytes(&au2), &c9, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r10_0, au0.bytes, nbytes(&au0), &c10, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r10_2, au2.bytes, nbytes(&au2), &c10, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) == 0);
            assert(sauti_aac_scalable_decode(&r4_0, au0.bytes, nbytes(&au0), &c4, at4, &why) == 1);
            assert(memcmp(at4, m0, sizeof at4) != 0);
            assert(sauti_aac_scalable_decode(&r4_2, au2.bytes, nbytes(&au2), &c4, at6, &why) == 1);
            assert(memcmp(at6, m2, sizeof at6) != 0);
            assert(sauti_aac_scalable_decode(&r6_0, au0.bytes, nbytes(&au0), &c6, at9, &why) == 1);
            assert(memcmp(at9, m0, sizeof at9) != 0);
            assert(memcmp(at9, at4, sizeof at9) != 0);
            assert(sauti_aac_scalable_decode(&r6_2, au2.bytes, nbytes(&au2), &c6, at9, &why) == 1);
            assert(memcmp(at9, m2, sizeof at9) != 0);
            assert(memcmp(at9, at6, sizeof at9) != 0);
        }
    }
    {
        SautiAacScalableState r4_0, r3_0, r5_0, r6_0, r7_0, r4_2, r3_2, r5_2, r6_2, r7_2;
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        Bits au0 = {0}, au2 = {0};
        float a4[1920], a3[1920], a6[1920];
        c4.channels = 2;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c3.channels = 2;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.channels = 2;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c6.channels = 2;
        c6.frame960 = 1;
        c6.rate_index = 6;
        c7.channels = 2;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        assert(sauti_aac_scalable_init(&r4_0, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r3_0, 2, 3, 0));
        assert(sauti_aac_scalable_init(&r5_0, 2, 5, 0));
        assert(sauti_aac_scalable_init(&r6_0, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r7_0, 2, 7, 0));
        assert(sauti_aac_scalable_init(&r4_2, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r3_2, 2, 3, 0));
        assert(sauti_aac_scalable_init(&r5_2, 2, 5, 0));
        assert(sauti_aac_scalable_init(&r6_2, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r7_2, 2, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&r4_0, au0.bytes, nbytes(&au0), &c4, a4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3_0, au0.bytes, nbytes(&au0), &c3, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r5_0, au0.bytes, nbytes(&au0), &c5, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r6_0, au0.bytes, nbytes(&au0), &c6, a6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7_0, au0.bytes, nbytes(&au0), &c7, a3, &why) == 1);
            assert(memcmp(a3, a6, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r4_2, au2.bytes, nbytes(&au2), &c4, a4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3_2, au2.bytes, nbytes(&au2), &c3, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r5_2, au2.bytes, nbytes(&au2), &c5, a3, &why) == 1);
            assert(memcmp(a3, a4, sizeof a3) == 0);
            assert(sauti_aac_scalable_decode(&r6_2, au2.bytes, nbytes(&au2), &c6, a6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7_2, au2.bytes, nbytes(&au2), &c7, a3, &why) == 1);
            assert(memcmp(a3, a6, sizeof a3) == 0);
        }
    }
    {
        SautiAacScalableState reject;
        static const unsigned mono_bad[] = {0u, 1u, 2u};
        static const unsigned stereo_bad[] = {0u, 1u, 2u, 11u, 12u};
        Bits au = {0}, au0 = {0}, au2 = {0};
        float junk[1920];
        window_bits(&au, 2, 11, 0x7f);
        short_payload(&au, 1024, 0, 0xffu, -1);
        upper_body(&au, 2, 10, 3, 100);
        window_bits(&au0, 2, 11, 0x7f);
        put(&au0, 2, 0);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        short_payload(&au0, 1024, 0, 0xffu, -1);
        upper_body(&au0, 2, 10, 3, 100);
        upper_body(&au0, 2, 10, 3, 70);
        window_bits(&au2, 2, 11, 0x7f);
        put(&au2, 2, 2);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        short_payload(&au2, 1024, 0, 0xffu, -1);
        upper_body(&au2, 2, 10, 3, 100);
        upper_body(&au2, 2, 10, 3, 70);
        for (unsigned i = 0; i < 3u; i++) {
            SautiAacScalableConfig bad = mono_cfg();
            bad.frame960 = 1;
            bad.rate_index = mono_bad[i];
            assert(sauti_aac_scalable_init(&reject, 1, mono_bad[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au.bytes, nbytes(&au), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
        for (unsigned i = 0; i < 5u; i++) {
            SautiAacScalableConfig bad = mono_cfg();
            bad.channels = 2;
            bad.frame960 = 1;
            bad.rate_index = stereo_bad[i];
            assert(sauti_aac_scalable_init(&reject, 2, stereo_bad[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, stereo_bad[i], 0));
            assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
}
/* FSS na ramce 960 przy 16 kHz. Dlugie pierwsze pasmo to linie 0..8,
 * dwie czworki. Krotkie pasmo 10 to linie 48..60, trzy czworki na okno.
 * Druga czworka stereo jest odrzucana tam, gdzie pierwsze pasmo ma
 * cztery linie. Przy dwunastu liniach trzecia czworka stereo jest
 * poczatkiem drugiego kanalu. Krotkie trzy czworki sa odrzucane przy
 * pasmie 28 linii i przy pasmie osmiu linii. */
static void frame_960_fss16(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState st, alone, side, r9, r10, wide;
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920];
        float at9[1920], at10[1920], at1024[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        mono.frame960 = 1;
        mono.rate_index = 8;
        c9.channels = 2;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.channels = 2;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c1024.channels = 2;
        c1024.rate_index = 8;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 2, 100);
        scalable_body(&add, 0, 2, 100);
        window_bits(&as_main, 0, 1, 0);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        scalable_body(&as_main, 0, 2, 100);
        scalable_body(&as_main, 0, 2, 100);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 8, 0));
        assert(sauti_aac_scalable_init(&side, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 2, 10, 0));
        assert(sauti_aac_scalable_init(&wide, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r9, au, len, 2, 1, &c9, at9, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r10, au, len, 2, 1, &c10, at10, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&wide, au, len, 2, 1, &c1024, at1024, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, at9, sizeof got) == 0);
            assert(memcmp(got, at10, sizeof got) == 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
    }
    {
        SautiAacScalableState st, alone, side, r9, r10, wide;
        Bits base = {0}, ms = {0}, as_ms = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920];
        float at9[1920], at1024[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        mono.frame960 = 1;
        mono.rate_index = 8;
        c9.channels = 2;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.channels = 2;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c1024.channels = 2;
        c1024.rate_index = 8;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 2, 100);
        scalable_body(&ms, 0, 2, 70);
        window_bits(&as_ms, 0, 1, 0);
        put(&as_ms, 2, 2);
        scalable_channel_head(&as_ms, 0);
        scalable_channel_head(&as_ms, 0);
        scalable_body(&as_ms, 0, 2, 100);
        scalable_body(&as_ms, 0, 2, 70);
        au[0] = base.bytes;
        au[1] = ms.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ms);
        assert(sauti_aac_scalable_init(&st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 8, 0));
        assert(sauti_aac_scalable_init(&side, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 2, 10, 0));
        assert(sauti_aac_scalable_init(&wide, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_ms.bytes, nbytes(&as_ms), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r9, au, len, 2, 1, &c9, at9, &why) == 1);
            assert(memcmp(at9, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode_fss(&r10, au, len, 2, 1, &c10, at9, &why) == 1);
            assert(memcmp(at9, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode_fss(&wide, au, len, 2, 1, &c1024, at1024, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + side_pcm[i];
                want[960u + i] = one[960u + i] + side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
    }
    {
        SautiAacScalableState reject;
        Bits base = {0}, add = {0}, ms = {0};
        const uint8_t *au0[2], *au2[2];
        size_t len0[2], len2[2];
        static const unsigned bad[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u};
        float junk[1920];
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        put(&add, 6, 1);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        put(&add, 1, 1);
        scalable_body(&add, 0, 2, 100);
        scalable_body(&add, 0, 2, 100);
        put(&ms, 6, 1);
        put(&ms, 2, 2);
        put(&ms, 1, 0);
        put(&ms, 1, 0);
        scalable_body(&ms, 0, 2, 100);
        scalable_body(&ms, 0, 2, 70);
        au0[0] = base.bytes;
        au0[1] = add.bytes;
        len0[0] = nbytes(&base);
        len0[1] = nbytes(&add);
        au2[0] = base.bytes;
        au2[1] = ms.bytes;
        len2[0] = nbytes(&base);
        len2[1] = nbytes(&ms);
        for (unsigned i = 0; i < 10u; i++) {
            SautiAacScalableConfig cfg = mono_cfg();
            cfg.channels = 2;
            cfg.frame960 = 1;
            cfg.rate_index = bad[i];
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_fss(&reject, au0, len0, 2, 1, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_fss(&reject, au2, len2, 2, 1, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState st, alone, side, r9, r10, wide;
        Bits base = {0}, add = {0}, as_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig mono = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        float got[1920], one[1920], side_pcm[960], want[1920];
        float at9[1920], at1024[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        mono.frame960 = 1;
        mono.rate_index = 8;
        c9.channels = 2;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.channels = 2;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c1024.channels = 2;
        c1024.rate_index = 8;
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 3, 100);
        put(&add, 4, 11);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        for (unsigned i = 0; i < 16u; i++) put(&add, 1, 0);
        upper_body(&add, 2, 10, 3, 100);
        upper_body(&add, 2, 10, 3, 70);
        window_bits(&as_main, 2, 11, 0x7f);
        put(&as_main, 2, 0);
        scalable_channel_head(&as_main, 0);
        scalable_channel_head(&as_main, 0);
        upper_body(&as_main, 2, 10, 3, 100);
        upper_body(&as_main, 2, 10, 3, 70);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&st, 2, 8, 0));
        assert(sauti_aac_scalable_init(&alone, 2, 8, 0));
        assert(sauti_aac_scalable_init(&side, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 2, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 2, 10, 0));
        assert(sauti_aac_scalable_init(&wide, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&st, au, len, 2, 1, &pair, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&alone, as_main.bytes, nbytes(&as_main), &pair, one, &why) == 1);
            assert(sauti_aac_scalable_decode(&side, base.bytes, len[0], &mono, side_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r9, au, len, 2, 1, &c9, at9, &why) == 1);
            assert(memcmp(at9, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode_fss(&r10, au, len, 2, 1, &c10, at9, &why) == 1);
            assert(memcmp(at9, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode_fss(&wide, au, len, 2, 1, &c1024, at1024, &why) == 1);
            for (unsigned i = 0; i < 960u; i++) {
                want[i] = one[i] + 2.0f * side_pcm[i];
                want[960u + i] = one[960u + i] + 2.0f * side_pcm[i];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
    }
    {
        SautiAacScalableState home, r4, r6, r3, r5, r7;
        Bits base = {0}, add = {0};
        const uint8_t *au[2];
        size_t len[2];
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        float got[1920], at4[1920], at6[1920], tmp[1920];
        c8.channels = 2;
        c8.frame960 = 1;
        c8.rate_index = 8;
        c4.channels = 2;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.channels = 2;
        c6.frame960 = 1;
        c6.rate_index = 6;
        c3.channels = 2;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.channels = 2;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c7.channels = 2;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 3, 100);
        put(&add, 4, 11);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        for (unsigned i = 0; i < 16u; i++) put(&add, 1, 0);
        upper_body(&add, 2, 10, 3, 100);
        upper_body(&add, 2, 10, 3, 70);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        assert(sauti_aac_scalable_init(&home, 2, 8, 0));
        assert(sauti_aac_scalable_init(&r4, 2, 4, 0));
        assert(sauti_aac_scalable_init(&r6, 2, 6, 0));
        assert(sauti_aac_scalable_init(&r3, 2, 3, 0));
        assert(sauti_aac_scalable_init(&r5, 2, 5, 0));
        assert(sauti_aac_scalable_init(&r7, 2, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_fss(&home, au, len, 2, 1, &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r4, au, len, 2, 1, &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r3, au, len, 2, 1, &c3, tmp, &why) == 1);
            assert(memcmp(tmp, at4, sizeof at4) == 0);
            assert(sauti_aac_scalable_decode_fss(&r5, au, len, 2, 1, &c5, tmp, &why) == 1);
            assert(memcmp(tmp, at4, sizeof at4) == 0);
            assert(sauti_aac_scalable_decode_fss(&r6, au, len, 2, 1, &c6, at6, &why) == 1);
            assert(sauti_aac_scalable_decode_fss(&r7, au, len, 2, 1, &c7, tmp, &why) == 1);
            assert(memcmp(tmp, at6, sizeof at6) == 0);
            assert(memcmp(at4, got, sizeof got) != 0);
            assert(memcmp(at6, got, sizeof got) != 0);
            assert(memcmp(at4, at6, sizeof at4) != 0);
        }
    }
    {
        SautiAacScalableState reject;
        Bits base = {0}, add = {0};
        const uint8_t *au[2];
        size_t len[2];
        static const unsigned bad[] = {0u, 1u, 2u, 11u, 12u};
        float junk[1920];
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 3, 100);
        put(&add, 4, 11);
        put(&add, 2, 0);
        put(&add, 1, 0);
        put(&add, 1, 0);
        for (unsigned i = 0; i < 16u; i++) put(&add, 1, 0);
        upper_body(&add, 2, 10, 3, 100);
        upper_body(&add, 2, 10, 3, 70);
        au[0] = base.bytes;
        au[1] = add.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&add);
        for (unsigned i = 0; i < 5u; i++) {
            SautiAacScalableConfig cfg = mono_cfg();
            cfg.channels = 2;
            cfg.frame960 = 1;
            cfg.rate_index = bad[i];
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_fss(&reject, au, len, 2, 1, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState home, r0, r2, r4, r6;
        Bits base = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c0 = mono_cfg();
        SautiAacScalableConfig c2 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        float got[960], at0[960], tmp[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c0.frame960 = 1;
        c0.rate_index = 0;
        c2.frame960 = 1;
        c2.rate_index = 2;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.frame960 = 1;
        c6.rate_index = 6;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&r2, 1, 2, 0));
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r6, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, base.bytes, nbytes(&base), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r0, base.bytes, nbytes(&base), &c0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&r2, base.bytes, nbytes(&base), &c2, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
            assert(sauti_aac_scalable_decode(&r4, base.bytes, nbytes(&base), &c4, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
            assert(sauti_aac_scalable_decode(&r6, base.bytes, nbytes(&base), &c6, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
            assert(memcmp(at0, got, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState r0, r1, r3, r5, r7;
        Bits base = {0};
        SautiAacScalableConfig c0 = mono_cfg();
        SautiAacScalableConfig c1 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        float at0[960], tmp[960];
        c0.frame960 = 1;
        c0.rate_index = 0;
        c1.frame960 = 1;
        c1.rate_index = 1;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        assert(sauti_aac_scalable_init(&r0, 1, 0, 0));
        assert(sauti_aac_scalable_init(&r1, 1, 1, 0));
        assert(sauti_aac_scalable_init(&r3, 1, 3, 0));
        assert(sauti_aac_scalable_init(&r5, 1, 5, 0));
        assert(sauti_aac_scalable_init(&r7, 1, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&r0, base.bytes, nbytes(&base), &c0, at0, &why) == 1);
            assert(sauti_aac_scalable_decode(&r1, base.bytes, nbytes(&base), &c1, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
            assert(sauti_aac_scalable_decode(&r3, base.bytes, nbytes(&base), &c3, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
            assert(sauti_aac_scalable_decode(&r5, base.bytes, nbytes(&base), &c5, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
            assert(sauti_aac_scalable_decode(&r7, base.bytes, nbytes(&base), &c7, tmp, &why) == 1);
            assert(memcmp(tmp, at0, sizeof at0) == 0);
        }
    }
    {
        SautiAacScalableState home, r9, r10, r11, r12, narrow;
        Bits base = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        SautiAacScalableConfig c0 = mono_cfg();
        float got[960], tmp[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.frame960 = 1;
        c12.rate_index = 12;
        c0.frame960 = 1;
        c0.rate_index = 0;
        window_bits(&base, 0, 1, 0);
        scalable_channel_head(&base, 0);
        scalable_body(&base, 0, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&r11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r12, 1, 12, 0));
        assert(sauti_aac_scalable_init(&narrow, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, base.bytes, nbytes(&base), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9, base.bytes, nbytes(&base), &c9, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode(&r10, base.bytes, nbytes(&base), &c10, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode(&r11, base.bytes, nbytes(&base), &c11, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode(&r12, base.bytes, nbytes(&base), &c12, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode(&narrow, base.bytes, nbytes(&base), &c0, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState home, r9, r10, r4, r6;
        Bits base = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        float got[960], at4[960], at6[960], tmp[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c4.frame960 = 1;
        c4.rate_index = 4;
        c6.frame960 = 1;
        c6.rate_index = 6;
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r6, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, base.bytes, nbytes(&base), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9, base.bytes, nbytes(&base), &c9, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode(&r10, base.bytes, nbytes(&base), &c10, tmp, &why) == 1);
            assert(memcmp(tmp, got, sizeof got) == 0);
            assert(sauti_aac_scalable_decode(&r4, base.bytes, nbytes(&base), &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r6, base.bytes, nbytes(&base), &c6, at6, &why) == 1);
            assert(memcmp(at4, got, sizeof got) != 0);
            assert(memcmp(at6, got, sizeof got) != 0);
            assert(memcmp(at4, at6, sizeof at4) != 0);
        }
    }
    {
        SautiAacScalableState r4, r3, r5, r6, r7;
        Bits base = {0};
        SautiAacScalableConfig c4 = mono_cfg();
        SautiAacScalableConfig c3 = mono_cfg();
        SautiAacScalableConfig c5 = mono_cfg();
        SautiAacScalableConfig c6 = mono_cfg();
        SautiAacScalableConfig c7 = mono_cfg();
        float at4[960], at6[960], tmp[960];
        c4.frame960 = 1;
        c4.rate_index = 4;
        c3.frame960 = 1;
        c3.rate_index = 3;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c6.frame960 = 1;
        c6.rate_index = 6;
        c7.frame960 = 1;
        c7.rate_index = 7;
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&r4, 1, 4, 0));
        assert(sauti_aac_scalable_init(&r3, 1, 3, 0));
        assert(sauti_aac_scalable_init(&r5, 1, 5, 0));
        assert(sauti_aac_scalable_init(&r6, 1, 6, 0));
        assert(sauti_aac_scalable_init(&r7, 1, 7, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&r4, base.bytes, nbytes(&base), &c4, at4, &why) == 1);
            assert(sauti_aac_scalable_decode(&r3, base.bytes, nbytes(&base), &c3, tmp, &why) == 1);
            assert(memcmp(tmp, at4, sizeof at4) == 0);
            assert(sauti_aac_scalable_decode(&r5, base.bytes, nbytes(&base), &c5, tmp, &why) == 1);
            assert(memcmp(tmp, at4, sizeof at4) == 0);
            assert(sauti_aac_scalable_decode(&r6, base.bytes, nbytes(&base), &c6, at6, &why) == 1);
            assert(sauti_aac_scalable_decode(&r7, base.bytes, nbytes(&base), &c7, tmp, &why) == 1);
            assert(memcmp(tmp, at6, sizeof at6) == 0);
        }
    }
    {
        SautiAacScalableState home, r11, r12, reject;
        Bits base = {0};
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        static const unsigned bad[] = {0u, 1u, 2u};
        float got[960], at11[960], tmp[960], junk[960];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.frame960 = 1;
        c12.rate_index = 12;
        window_bits(&base, 2, 11, 0x7f);
        scalable_channel_head(&base, 0);
        upper_body(&base, 2, 10, 3, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r12, 1, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, base.bytes, nbytes(&base), &c8, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&r11, base.bytes, nbytes(&base), &c11, at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&r12, base.bytes, nbytes(&base), &c12, tmp, &why) == 1);
            assert(memcmp(tmp, at11, sizeof at11) == 0);
            assert(memcmp(at11, got, sizeof got) != 0);
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig cfg = mono_cfg();
                cfg.frame960 = 1;
                cfg.rate_index = bad[i];
                assert(sauti_aac_scalable_init(&reject, 1, bad[i], 0));
                assert(sauti_aac_scalable_decode(&reject, base.bytes, nbytes(&base), &cfg, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
}
/* Ladunek osmiu warstw pierwszego pasma przy 16 kHz.
 * Dlugie okno: dwie czworki. Krotkie okno: trzy czworki na kazde z osmiu okien.
 * Rozszerzenie nie niesie okna ani naglowka kanalu. Osobna warstwa zawsze
 * jest pelnym elementem, takze dla warstw 1..7. */
static void stack16_long(Bits *dst, int extension, int stereo, unsigned gl, unsigned gr) {
    if (extension) put(dst, 6, 1);
    else window_bits(dst, 0, 1, 0);
    if (stereo) put(dst, 2, 0);
    if (!extension) {
        scalable_channel_head(dst, 0);
        if (stereo) scalable_channel_head(dst, 0);
    }
    scalable_body(dst, 0, 2, gl);
    if (stereo) scalable_body(dst, 0, 2, gr);
}
static void stack16_short(Bits *dst, int extension, int stereo, unsigned gl, unsigned gr) {
    if (extension) put(dst, 4, 11);
    else window_bits(dst, 2, 11, 0x7f);
    if (stereo) put(dst, 2, 0);
    if (!extension) {
        scalable_channel_head(dst, 0);
        if (stereo) scalable_channel_head(dst, 0);
    }
    upper_body(dst, 2, 10, 3, gl);
    if (stereo) upper_body(dst, 2, 10, 3, gr);
}
static void stack16_pack(Bits *layer, const uint8_t **au, size_t *len, int shortwin, int stereo,
                         const unsigned *left, const unsigned *right) {
    memset(layer, 0, 8u * sizeof *layer);
    for (unsigned i = 0; i < 8u; i++) {
        unsigned gr = 0u;
        if (stereo) {
            assert(right);
            gr = right[i];
        }
        if (shortwin) stack16_short(&layer[i], i != 0u, stereo, left[i], gr);
        else stack16_long(&layer[i], i != 0u, stereo, left[i], gr);
        au[i] = layer[i].bytes;
        len[i] = nbytes(&layer[i]);
    }
}
static SautiAacScalableConfig stack16_cfg(unsigned channels, unsigned rate, unsigned frame960) {
    SautiAacScalableConfig cfg = mono_cfg();
    cfg.channels = channels;
    cfg.rate_index = rate;
    cfg.frame960 = frame960;
    return cfg;
}
/* Osiem warstw na pierwszym pasmie ramki 960 przy 16 kHz, bez LTP i bez TNS.
 * Dlugie pasmo: linie 0..8, dwie czworki, max_sfb 1.
 * Krotkie pasmo 10: linie 48..60, trzy czworki na okno, max_sfb 11,
 * grupowanie 0x7f. Maska 0.
 * Dlugie mono dekoduje sie na indeksach 0..12. Indeksy 0..7 sa bitowo
 * rowne i roznia sie od indeksu 8. Indeksy 9..12 sa bitowo rowne indeksowi 8.
 * Dlugie stereo dekoduje sie na indeksach 8, 9 i 10. Na indeksach 0..7
 * oraz 11 i 12 jest odrzucane.
 * Krotkie mono jest odrzucane na indeksach 0, 1 i 2. Indeksy 3..5 sa
 * bitowo rowne, indeksy 6 i 7 sa bitowo rowne, indeksy 9 i 10 sa bitowo
 * rowne indeksowi 8, indeks 12 jest bitowo rowny indeksowi 11.
 * Krotkie stereo ma te same rownosci i jest odrzucane na 0, 1, 2, 11 i 12.
 * Ramka 1024 dekoduje sie i daje inny PCM. */
static void frame_960_stack16(void) {
    static const unsigned left_g[8] = {100u, 90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned right_g[8] = {115u, 105u, 95u, 85u, 75u, 65u, 55u, 125u};
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig cfg = stack16_cfg(1, 8, 1);
        stack16_pack(layer, au, len, 0, 0, left_g, NULL);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) stack16_long(&alone[i], 0, 0, left_g[i], 0u);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        static const unsigned rate[5] = {0u, 1u, 2u, 3u, 4u};
        SautiAacScalableState home, st[5];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at0[960], tmp[960];
        SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
        stack16_pack(layer, au, len, 0, 0, left_g, NULL);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned i = 0; i < 5u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[0], 1);
                assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &cfg, at0, &why) == 1);
            }
            for (unsigned i = 1; i < 5u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at0, sizeof at0) == 0);
            }
            assert(memcmp(at0, got, sizeof got) != 0);
        }
    }
    {
        static const unsigned rate[4] = {0u, 5u, 6u, 7u};
        SautiAacScalableState home, st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at0[960], tmp[960];
        SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
        stack16_pack(layer, au, len, 0, 0, left_g, NULL);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[0], 1);
                assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &cfg, at0, &why) == 1);
            }
            for (unsigned i = 1; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at0, sizeof at0) == 0);
            }
            assert(memcmp(at0, got, sizeof got) != 0);
        }
    }
    {
        static const unsigned rate[4] = {9u, 10u, 11u, 12u};
        SautiAacScalableState home, st[4], wide;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], tmp[960], at1024[1024];
        SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
        SautiAacScalableConfig c1024 = stack16_cfg(1, 8, 0);
        stack16_pack(layer, au, len, 0, 0, left_g, NULL);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, got, sizeof got) == 0);
            }
            assert(sauti_aac_scalable_decode_layers(&wide, au, len, 8, &c1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], one[1920], base_pcm[1920], want[1920];
        SautiAacScalableConfig cfg = stack16_cfg(2, 8, 1);
        stack16_pack(layer, au, len, 0, 1, left_g, right_g);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) stack16_long(&alone[i], 0, 1, left_g[i], right_g[i]);
        assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
    }
    {
        static const unsigned rate[2] = {9u, 10u};
        SautiAacScalableState home, st[2], wide;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], tmp[1920], at1024[2048];
        SautiAacScalableConfig c8 = stack16_cfg(2, 8, 1);
        SautiAacScalableConfig c1024 = stack16_cfg(2, 8, 0);
        stack16_pack(layer, au, len, 0, 1, left_g, right_g);
        assert(sauti_aac_scalable_init(&home, 2, 8, 0));
        for (unsigned i = 0; i < 2u; i++) assert(sauti_aac_scalable_init(&st[i], 2, rate[i], 0));
        assert(sauti_aac_scalable_init(&wide, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            for (unsigned i = 0; i < 2u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(2, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, got, sizeof got) == 0);
            }
            assert(sauti_aac_scalable_decode_layers(&wide, au, len, 8, &c1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
        }
    }
    {
        static const unsigned bad[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u};
        SautiAacScalableState reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float junk[1920];
        stack16_pack(layer, au, len, 0, 1, left_g, right_g);
        for (unsigned i = 0; i < 10u; i++) {
            SautiAacScalableConfig cfg = stack16_cfg(2, bad[i], 1);
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState mono, pair;
        Bits ml[8], sl[8];
        const uint8_t *mau[8], *sau[8];
        size_t mlen[8], slen[8];
        float one[960], got[1920];
        SautiAacScalableConfig cm = stack16_cfg(1, 8, 1);
        SautiAacScalableConfig cs = stack16_cfg(2, 8, 1);
        stack16_pack(ml, mau, mlen, 0, 0, left_g, NULL);
        stack16_pack(sl, sau, slen, 0, 1, left_g, right_g);
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&pair, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&mono, mau, mlen, 8, &cm, one, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&pair, sau, slen, 8, &cs, got, &why) == 1);
            assert(memcmp(got, one, sizeof one) == 0);
        }
    }
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig cfg = stack16_cfg(1, 8, 1);
        stack16_pack(layer, au, len, 1, 0, left_g, NULL);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) stack16_short(&alone[i], 0, 0, left_g[i], 0u);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        static const unsigned rate[2] = {9u, 10u};
        SautiAacScalableState home, st[2], wide;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], tmp[960], at1024[1024];
        SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
        SautiAacScalableConfig c1024 = stack16_cfg(1, 8, 0);
        stack16_pack(layer, au, len, 1, 0, left_g, NULL);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned i = 0; i < 2u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            for (unsigned i = 0; i < 2u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, got, sizeof got) == 0);
            }
            assert(sauti_aac_scalable_decode_layers(&wide, au, len, 8, &c1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, sizeof got) != 0);
        }
    }
    {
        static const unsigned low[3] = {3u, 4u, 5u};
        static const unsigned mid[2] = {6u, 7u};
        SautiAacScalableState home, a[3], b[2];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at3[960], at6[960], tmp[960];
        SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
        stack16_pack(layer, au, len, 1, 0, left_g, NULL);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned i = 0; i < 3u; i++) assert(sauti_aac_scalable_init(&a[i], 1, low[i], 0));
        for (unsigned i = 0; i < 2u; i++) assert(sauti_aac_scalable_init(&b[i], 1, mid[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, low[0], 1);
                assert(sauti_aac_scalable_decode_layers(&a[0], au, len, 8, &cfg, at3, &why) == 1);
            }
            for (unsigned i = 1; i < 3u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, low[i], 1);
                assert(sauti_aac_scalable_decode_layers(&a[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at3, sizeof at3) == 0);
            }
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, mid[0], 1);
                assert(sauti_aac_scalable_decode_layers(&b[0], au, len, 8, &cfg, at6, &why) == 1);
            }
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, mid[1], 1);
                assert(sauti_aac_scalable_decode_layers(&b[1], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at6, sizeof at6) == 0);
            }
            assert(memcmp(at3, got, sizeof got) != 0);
            assert(memcmp(at6, got, sizeof got) != 0);
            assert(memcmp(at3, at6, sizeof at3) != 0);
        }
    }
    {
        static const unsigned rate[2] = {11u, 12u};
        static const unsigned bad[] = {0u, 1u, 2u};
        SautiAacScalableState home, st[2], reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], at11[960], tmp[960], junk[960];
        SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
        stack16_pack(layer, au, len, 1, 0, left_g, NULL);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned i = 0; i < 2u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[0], 1);
                assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &cfg, at11, &why) == 1);
            }
            {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[1], 1);
                assert(sauti_aac_scalable_decode_layers(&st[1], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at11, sizeof at11) == 0);
            }
            assert(memcmp(at11, got, sizeof got) != 0);
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, bad[i], 1);
                assert(sauti_aac_scalable_init(&reject, 1, bad[i], 0));
                assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], one[1920], base_pcm[1920], want[1920];
        SautiAacScalableConfig cfg = stack16_cfg(2, 8, 1);
        stack16_pack(layer, au, len, 1, 1, left_g, right_g);
        memset(alone, 0, sizeof alone);
        for (unsigned i = 0; i < 8u; i++) stack16_short(&alone[i], 0, 1, left_g[i], right_g[i]);
        assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 1920));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(any_nonzero(got, 1920));
        }
    }
    {
        static const unsigned rate[2] = {9u, 10u};
        SautiAacScalableState home, st[2], wide;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], tmp[1920], at1024[2048];
        SautiAacScalableConfig c8 = stack16_cfg(2, 8, 1);
        SautiAacScalableConfig c1024 = stack16_cfg(2, 8, 0);
        stack16_pack(layer, au, len, 1, 1, left_g, right_g);
        assert(sauti_aac_scalable_init(&home, 2, 8, 0));
        for (unsigned i = 0; i < 2u; i++) assert(sauti_aac_scalable_init(&st[i], 2, rate[i], 0));
        assert(sauti_aac_scalable_init(&wide, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            for (unsigned i = 0; i < 2u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(2, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, got, sizeof got) == 0);
            }
            assert(sauti_aac_scalable_decode_layers(&wide, au, len, 8, &c1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
        }
    }
    {
        static const unsigned low[3] = {3u, 4u, 5u};
        static const unsigned mid[2] = {6u, 7u};
        SautiAacScalableState home, a[3], b[2];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], at3[1920], at6[1920], tmp[1920];
        SautiAacScalableConfig c8 = stack16_cfg(2, 8, 1);
        stack16_pack(layer, au, len, 1, 1, left_g, right_g);
        assert(sauti_aac_scalable_init(&home, 2, 8, 0));
        for (unsigned i = 0; i < 3u; i++) assert(sauti_aac_scalable_init(&a[i], 2, low[i], 0));
        for (unsigned i = 0; i < 2u; i++) assert(sauti_aac_scalable_init(&b[i], 2, mid[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&home, au, len, 8, &c8, got, &why) == 1);
            {
                SautiAacScalableConfig cfg = stack16_cfg(2, low[0], 1);
                assert(sauti_aac_scalable_decode_layers(&a[0], au, len, 8, &cfg, at3, &why) == 1);
            }
            for (unsigned i = 1; i < 3u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(2, low[i], 1);
                assert(sauti_aac_scalable_decode_layers(&a[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at3, sizeof at3) == 0);
            }
            {
                SautiAacScalableConfig cfg = stack16_cfg(2, mid[0], 1);
                assert(sauti_aac_scalable_decode_layers(&b[0], au, len, 8, &cfg, at6, &why) == 1);
            }
            {
                SautiAacScalableConfig cfg = stack16_cfg(2, mid[1], 1);
                assert(sauti_aac_scalable_decode_layers(&b[1], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, at6, sizeof at6) == 0);
            }
            assert(memcmp(at3, got, sizeof got) != 0);
            assert(memcmp(at6, got, sizeof got) != 0);
            assert(memcmp(at3, at6, sizeof at3) != 0);
        }
    }
    {
        static const unsigned bad[] = {0u, 1u, 2u, 11u, 12u};
        SautiAacScalableState reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float junk[1920];
        stack16_pack(layer, au, len, 1, 1, left_g, right_g);
        for (unsigned i = 0; i < 5u; i++) {
            SautiAacScalableConfig cfg = stack16_cfg(2, bad[i], 1);
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState mono, pair;
        Bits ml[8], sl[8];
        const uint8_t *mau[8], *sau[8];
        size_t mlen[8], slen[8];
        float one[960], got[1920];
        SautiAacScalableConfig cm = stack16_cfg(1, 8, 1);
        SautiAacScalableConfig cs = stack16_cfg(2, 8, 1);
        stack16_pack(ml, mau, mlen, 1, 0, left_g, NULL);
        stack16_pack(sl, sau, slen, 1, 1, left_g, right_g);
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&pair, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&mono, mau, mlen, 8, &cm, one, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&pair, sau, slen, 8, &cs, got, &why) == 1);
            assert(memcmp(got, one, sizeof one) == 0);
        }
    }
}
/* Ostatnie pasmo stosu. Rozszerzenie nie niesie okna.
 * alone buduje z tej samej tresci pelna ramke jednej warstwy. */
static void tail16_long_layer(Bits *dst, int extension, int alone, int stereo,
                              unsigned mask, unsigned gl, unsigned gr) {
    if (extension && !alone) put(dst, 6, 42);
    else window_bits(dst, 0, extension ? 42u : 1u, 0);
    if (stereo) put(dst, 2, mask);
    if (!extension || alone) {
        scalable_channel_head(dst, 0);
        if (stereo) scalable_channel_head(dst, 0);
    }
    if (extension) {
        upper_body(dst, 0, 41, 16, gl);
        if (stereo) upper_body(dst, 0, 41, 16, gr);
    } else {
        scalable_body(dst, 0, 2, gl);
        if (stereo) scalable_body(dst, 0, 2, gr);
    }
}
static void tail16_short_layer(Bits *dst, int extension, int alone, int stereo,
                               unsigned mask, unsigned gl, unsigned gr) {
    if (extension && !alone) put(dst, 4, 15);
    else window_bits(dst, 2, extension ? 15u : 1u, 0x7f);
    if (stereo) put(dst, 2, mask);
    if (!extension || alone) {
        scalable_channel_head(dst, 0);
        if (stereo) scalable_channel_head(dst, 0);
    }
    if (extension) {
        upper_body(dst, 2, 14, 3, gl);
        if (stereo) upper_body(dst, 2, 14, 3, gr);
    } else {
        scalable_body(dst, 2, 8, gl);
        if (stereo) scalable_body(dst, 2, 8, gr);
    }
}
static void tail16_pack(Bits *layer, const uint8_t **au, size_t *len, int shortwin, int stereo,
                        unsigned mask, const unsigned *left, const unsigned *right) {
    memset(layer, 0, 8u * sizeof *layer);
    for (unsigned i = 0; i < 8u; i++) {
        unsigned gr = 0u;
        if (stereo) gr = right[i];
        if (shortwin) tail16_short_layer(&layer[i], i != 0u, 0, stereo, mask, left[i], gr);
        else tail16_long_layer(&layer[i], i != 0u, 0, stereo, mask, left[i], gr);
        au[i] = layer[i].bytes;
        len[i] = nbytes(&layer[i]);
    }
}
static void tail16_alone(Bits *alone, int shortwin, int stereo, unsigned mask,
                         const unsigned *left, const unsigned *right) {
    memset(alone, 0, 8u * sizeof *alone);
    for (unsigned i = 0; i < 8u; i++) {
        unsigned gr = 0u;
        if (stereo) gr = right[i];
        if (shortwin) tail16_short_layer(&alone[i], i != 0u, 1, stereo, mask, left[i], gr);
        else tail16_long_layer(&alone[i], i != 0u, 1, stereo, mask, left[i], gr);
    }
}
/* Osiem warstw na ostatnim pasmie ramki 960 przy 16 kHz, bez LTP i bez TNS.
 * Dlugie ostatnie pasmo: linie 896..960, szesnascie czworek, max_sfb 42.
 * Warstwa 0 niesie pierwsze pasmo 0..8, dwie czworki, max_sfb 1.
 * Krotkie ostatnie pasmo: linie 108..120, trzy czworki na okno, max_sfb 15,
 * grupowanie 0x7f. Warstwa 0 niesie jedna czworke na okno.
 * Maska 0 i maska 2 sa na kazdej warstwie. Warstwa 0 ma wzmocnienie 100.
 * Dlugie mono dekoduje sie na indeksach 2..10. Indeks 2 rozni sie od grup
 * 3..5, 6..7 i 8..10. Te grupy roznia sie miedzy soba.
 * Indeksy 0, 1, 11 i 12 sa odrzucane.
 * Dlugie stereo dekoduje sie tylko na indeksach 8, 9 i 10.
 * Na indeksach 0..7 oraz 11 i 12 jest odrzucane.
 * Krotkie mono i obie krotkie maski sa bitowo rowne na indeksach 6..12.
 * Na indeksach 0..5 sa odrzucane.
 * Ramka 1024 dluga dekoduje sie i daje inny PCM.
 * Ramka 1024 krotka jest odrzucana. */
static void frame_960_stack16_tail(void) {
    static const unsigned left_g[8] = {100u, 90u, 80u, 70u, 60u, 50u, 40u, 110u};
    static const unsigned right_g[8] = {100u, 105u, 95u, 85u, 75u, 65u, 55u, 125u};
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig cfg = stack16_cfg(1, 8, 1);
        tail16_pack(layer, au, len, 0, 0, 0u, left_g, NULL);
        tail16_alone(alone, 0, 0, 0u, left_g, NULL);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        static const unsigned rate[4] = {2u, 3u, 6u, 8u};
        SautiAacScalableState st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float pcm[4][960];
        tail16_pack(layer, au, len, 0, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, pcm[i], &why) == 1);
            }
            for (unsigned a = 0; a < 4u; a++)
                for (unsigned b = a + 1u; b < 4u; b++)
                    assert(memcmp(pcm[a], pcm[b], sizeof pcm[a]) != 0);
        }
    }
    {
        static const unsigned rate[3] = {3u, 4u, 5u};
        SautiAacScalableState st[3];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float home[960], tmp[960];
        tail16_pack(layer, au, len, 0, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 3u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig cfg = stack16_cfg(1, rate[0], 1);
            assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &cfg, home, &why) == 1);
            for (unsigned i = 1; i < 3u; i++) {
                SautiAacScalableConfig next = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &next, tmp, &why) == 1);
                assert(memcmp(tmp, home, sizeof home) == 0);
            }
        }
    }
    {
        static const unsigned rate[2] = {6u, 7u};
        SautiAacScalableState st[2];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float a[960], b[960];
        tail16_pack(layer, au, len, 0, 0, 0u, left_g, NULL);
        assert(sauti_aac_scalable_init(&st[0], 1, rate[0], 0));
        assert(sauti_aac_scalable_init(&st[1], 1, rate[1], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig c6 = stack16_cfg(1, rate[0], 1);
            SautiAacScalableConfig c7 = stack16_cfg(1, rate[1], 1);
            assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &c6, a, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&st[1], au, len, 8, &c7, b, &why) == 1);
            assert(memcmp(a, b, sizeof a) == 0);
        }
    }
    {
        static const unsigned rate[3] = {8u, 9u, 10u};
        SautiAacScalableState st[3], wide;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], tmp[960], at1024[1024];
        SautiAacScalableConfig c1024 = stack16_cfg(1, 8, 0);
        tail16_pack(layer, au, len, 0, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 3u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig home = stack16_cfg(1, rate[0], 1);
            assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &home, got, &why) == 1);
            for (unsigned i = 1; i < 3u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, got, sizeof got) == 0);
            }
            assert(sauti_aac_scalable_decode_layers(&wide, au, len, 8, &c1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, sizeof got) != 0);
        }
    }
    {
        static const unsigned bad[] = {0u, 1u, 11u, 12u};
        SautiAacScalableState reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float junk[960];
        tail16_pack(layer, au, len, 0, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 4u; i++) {
            SautiAacScalableConfig cfg = stack16_cfg(1, bad[i], 1);
            assert(sauti_aac_scalable_init(&reject, 1, bad[i], 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        float saved[2][1920];
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            SautiAacScalableState stack, part[8];
            Bits layer[8], alone[8];
            const uint8_t *au[8];
            size_t len[8];
            float got[1920], one[1920], base_pcm[1920], want[1920];
            SautiAacScalableConfig cfg = stack16_cfg(2, 8, 1);
            tail16_pack(layer, au, len, 0, 1, mask, left_g, right_g);
            tail16_alone(alone, 0, 1, mask, left_g, right_g);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                memset(want, 0, sizeof want);
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
                for (unsigned i = 0; i < 8u; i++) {
                    assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                    if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                    for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                }
                assert(near_pcm(got, want, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
                if (mask == 0u) memcpy(saved[frame], got, sizeof got);
                else assert(memcmp(got, saved[frame], sizeof got) != 0);
            }
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        static const unsigned rate[3] = {8u, 9u, 10u};
        SautiAacScalableState st[3], wide;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[1920], tmp[1920], at1024[2048];
        SautiAacScalableConfig c1024 = stack16_cfg(2, 8, 0);
        tail16_pack(layer, au, len, 0, 1, mask, left_g, right_g);
        for (unsigned i = 0; i < 3u; i++) assert(sauti_aac_scalable_init(&st[i], 2, rate[i], 0));
        assert(sauti_aac_scalable_init(&wide, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig home = stack16_cfg(2, rate[0], 1);
            assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &home, got, &why) == 1);
            for (unsigned i = 1; i < 3u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(2, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, got, sizeof got) == 0);
            }
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode_layers(&wide, au, len, 8, &c1024, at1024, &why) == 1);
            assert(memcmp(got, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(got + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
        }
    }
    {
        SautiAacScalableState mono, pair;
        Bits ml[8], sl[8];
        const uint8_t *mau[8], *sau[8];
        size_t mlen[8], slen[8];
        float one[960], got[1920];
        SautiAacScalableConfig cm = stack16_cfg(1, 8, 1);
        SautiAacScalableConfig cs = stack16_cfg(2, 8, 1);
        tail16_pack(ml, mau, mlen, 0, 0, 0u, left_g, NULL);
        tail16_pack(sl, sau, slen, 0, 1, 0u, left_g, right_g);
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&pair, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&mono, mau, mlen, 8, &cm, one, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&pair, sau, slen, 8, &cs, got, &why) == 1);
            assert(memcmp(got, one, sizeof one) == 0);
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        static const unsigned bad[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u};
        SautiAacScalableState reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float junk[1920];
        tail16_pack(layer, au, len, 0, 1, mask, left_g, right_g);
        for (unsigned i = 0; i < 10u; i++) {
            SautiAacScalableConfig cfg = stack16_cfg(2, bad[i], 1);
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableState stack, part[8];
        Bits layer[8], alone[8];
        const uint8_t *au[8];
        size_t len[8];
        float got[960], one[960], base_pcm[960], want[960];
        SautiAacScalableConfig cfg = stack16_cfg(1, 8, 1);
        tail16_pack(layer, au, len, 1, 0, 0u, left_g, NULL);
        tail16_alone(alone, 1, 0, 0u, left_g, NULL);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            memset(want, 0, sizeof want);
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
            for (unsigned i = 0; i < 8u; i++) {
                assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                for (unsigned k = 0; k < 960u; k++) want[k] += one[k];
            }
            assert(near_pcm(got, want, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
    }
    {
        static const unsigned rate[4] = {6u, 7u, 8u, 9u};
        SautiAacScalableState st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float home[960], tmp[960];
        tail16_pack(layer, au, len, 1, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
            assert(sauti_aac_scalable_decode_layers(&st[2], au, len, 8, &c8, home, &why) == 1);
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                if (i == 2u) continue;
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, home, sizeof home) == 0);
            }
        }
    }
    {
        static const unsigned rate[4] = {8u, 10u, 11u, 12u};
        SautiAacScalableState st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float home[960], tmp[960];
        tail16_pack(layer, au, len, 1, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig c8 = stack16_cfg(1, 8, 1);
            assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &c8, home, &why) == 1);
            for (unsigned i = 1; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(1, rate[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, home, sizeof home) == 0);
            }
        }
    }
    {
        static const unsigned bad[] = {0u, 1u, 2u, 3u, 4u, 5u};
        SautiAacScalableState reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float junk[1024];
        SautiAacScalableConfig c1024 = stack16_cfg(1, 8, 0);
        tail16_pack(layer, au, len, 1, 0, 0u, left_g, NULL);
        for (unsigned i = 0; i < 6u; i++) {
            SautiAacScalableConfig cfg = stack16_cfg(1, bad[i], 1);
            assert(sauti_aac_scalable_init(&reject, 1, bad[i], 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
        assert(sauti_aac_scalable_init(&reject, 1, 8, 0));
        assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &c1024, junk, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_BAD);
    }
    {
        float saved[2][1920];
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            SautiAacScalableState stack, part[8];
            Bits layer[8], alone[8];
            const uint8_t *au[8];
            size_t len[8];
            float got[1920], one[1920], base_pcm[1920], want[1920];
            SautiAacScalableConfig cfg = stack16_cfg(2, 8, 1);
            tail16_pack(layer, au, len, 1, 1, mask, left_g, right_g);
            tail16_alone(alone, 1, 1, mask, left_g, right_g);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            for (unsigned i = 0; i < 8u; i++) assert(sauti_aac_scalable_init(&part[i], 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                memset(want, 0, sizeof want);
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 8, &cfg, got, &why) == 1);
                for (unsigned i = 0; i < 8u; i++) {
                    assert(sauti_aac_scalable_decode(&part[i], alone[i].bytes, nbytes(&alone[i]), &cfg, one, &why) == 1);
                    if (i == 0u) memcpy(base_pcm, one, sizeof base_pcm);
                    for (unsigned k = 0; k < 1920u; k++) want[k] += one[k];
                }
                assert(near_pcm(got, want, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
                if (mask == 0u) memcpy(saved[frame], got, sizeof got);
                else assert(memcmp(got, saved[frame], sizeof got) != 0);
            }
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        static const unsigned low[4] = {6u, 7u, 8u, 9u};
        SautiAacScalableState st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float home[1920], tmp[1920];
        tail16_pack(layer, au, len, 1, 1, mask, left_g, right_g);
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 2, low[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig c8 = stack16_cfg(2, 8, 1);
            assert(sauti_aac_scalable_decode_layers(&st[2], au, len, 8, &c8, home, &why) == 1);
            assert(memcmp(home, home + 960, 960u * sizeof(float)) != 0);
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(2, low[i], 1);
                if (i == 2u) continue;
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, home, sizeof home) == 0);
            }
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        static const unsigned high[4] = {8u, 10u, 11u, 12u};
        SautiAacScalableState st[4];
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float home[1920], tmp[1920];
        tail16_pack(layer, au, len, 1, 1, mask, left_g, right_g);
        for (unsigned i = 0; i < 4u; i++) assert(sauti_aac_scalable_init(&st[i], 2, high[i], 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            SautiAacScalableConfig c8 = stack16_cfg(2, 8, 1);
            assert(sauti_aac_scalable_decode_layers(&st[0], au, len, 8, &c8, home, &why) == 1);
            for (unsigned i = 1; i < 4u; i++) {
                SautiAacScalableConfig cfg = stack16_cfg(2, high[i], 1);
                assert(sauti_aac_scalable_decode_layers(&st[i], au, len, 8, &cfg, tmp, &why) == 1);
                assert(memcmp(tmp, home, sizeof home) == 0);
            }
        }
    }
    {
        SautiAacScalableState mono, pair;
        Bits ml[8], sl[8];
        const uint8_t *mau[8], *sau[8];
        size_t mlen[8], slen[8];
        float one[960], got[1920];
        SautiAacScalableConfig cm = stack16_cfg(1, 8, 1);
        SautiAacScalableConfig cs = stack16_cfg(2, 8, 1);
        tail16_pack(ml, mau, mlen, 1, 0, 0u, left_g, NULL);
        tail16_pack(sl, sau, slen, 1, 1, 0u, left_g, right_g);
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&pair, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&mono, mau, mlen, 8, &cm, one, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&pair, sau, slen, 8, &cs, got, &why) == 1);
            assert(memcmp(got, one, sizeof one) == 0);
            assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
        }
    }
    for (unsigned mask = 0; mask < 3u; mask += 2u) {
        static const unsigned bad[] = {0u, 1u, 2u, 3u, 4u, 5u};
        SautiAacScalableState reject;
        Bits layer[8];
        const uint8_t *au[8];
        size_t len[8];
        float junk[2048];
        SautiAacScalableConfig c1024 = stack16_cfg(2, 8, 0);
        tail16_pack(layer, au, len, 1, 1, mask, left_g, right_g);
        for (unsigned i = 0; i < 6u; i++) {
            SautiAacScalableConfig cfg = stack16_cfg(2, bad[i], 1);
            assert(sauti_aac_scalable_init(&reject, 2, bad[i], 0));
            assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &cfg, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
        assert(sauti_aac_scalable_init(&reject, 2, 8, 0));
        assert(sauti_aac_scalable_decode_layers(&reject, au, len, 8, &c1024, junk, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_BAD);
    }
}
static void frame_960_tns_stack(void) {
    tns_stack_mono(0, 49, 80);
    tns_stack_mono(2, 14, 70);
    tns_stack_stereo(0, 49, 80, 60);
    tns_stack_stereo(2, 14, 80, 60);
}
/* LTP dlugiego okna na pierwszym pasmie przy 16 kHz, jedna warstwa, bez TNS.
 * Pasmo to linie 0..8, dwie czworki, max_sfb 1. Pierwsza ramka jest bitowo
 * rowna ramce bez LTP. Druga sie rozjezdza, bo przepisana referencja odejmuje
 * DELAY/2. Mono przy indeksach 0..7 polyka druga czworke. Stereo jest tam
 * odrzucane, tak samo przy indeksach 11 i 12. Indeksy 9 i 10 sa rowne
 * indeksowi 8. Przy indeksie 11 pierwsza ramka LTP jest rowna indeksowi 8,
 * a druga nie. Jednostka bez LTP jest tam rowna na obu ramkach.
 * Ramka 1024 daje inny PCM. */
static void frame_960_ltp16_long(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState home, lag_st, alt, wide, wide_lag, wide_off;
        SautiAacScalableState r9, r10, lag9, off9, lag10, off10;
        SautiAacScalableState r11, lag11, off11, r12, lag12, off12, narrow[8];
        SautiAacScalableConfig home_c = mono_cfg();
        SautiAacScalableConfig c9 = mono_cfg();
        SautiAacScalableConfig c10 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c12 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        SautiAacScalableConfig cn[8];
        static const unsigned narrow_rate[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
        Bits on = {0}, lag = {0}, off = {0};
        float got[960], plain[960], lagged[960];
        float at9[960], at10[960], lag_at9[960], off_at9[960], lag_at10[960], off_at10[960];
        float at11[960], lag_at11[960], off_at11[960], at12[960], lag_at12[960], off_at12[960];
        float group[8][960], at1024[1024], lag1024[1024], off1024[1024];
        home_c.frame960 = 1;
        home_c.rate_index = 8;
        c9.frame960 = 1;
        c9.rate_index = 9;
        c10.frame960 = 1;
        c10.rate_index = 10;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c12.frame960 = 1;
        c12.rate_index = 12;
        c1024.rate_index = 8;
        window_bits(&on, 0, 1, 0);
        head_ltp(&on, 960, 0);
        scalable_body(&on, 0, 2, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 2, 100);
        window_bits(&off, 0, 1, 0);
        scalable_channel_head(&off, 0);
        scalable_body(&off, 0, 2, 100);
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        assert(sauti_aac_scalable_init(&lag_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&alt, 1, 8, 0));
        assert(sauti_aac_scalable_init(&r9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&r10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&lag9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&off9, 1, 9, 0));
        assert(sauti_aac_scalable_init(&lag10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&off10, 1, 10, 0));
        assert(sauti_aac_scalable_init(&r11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&lag11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&off11, 1, 11, 0));
        assert(sauti_aac_scalable_init(&r12, 1, 12, 0));
        assert(sauti_aac_scalable_init(&lag12, 1, 12, 0));
        assert(sauti_aac_scalable_init(&off12, 1, 12, 0));
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_lag, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        for (unsigned i = 0; i < 8u; i++) {
            cn[i] = mono_cfg();
            cn[i].frame960 = 1;
            cn[i].rate_index = narrow_rate[i];
            assert(sauti_aac_scalable_init(&narrow[i], 1, narrow_rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&home, on.bytes, nbytes(&on), &home_c, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag_st, lag.bytes, nbytes(&lag), &home_c, lagged, &why) == 1);
            assert(sauti_aac_scalable_decode(&alt, off.bytes, nbytes(&off), &home_c, plain, &why) == 1);
            assert(sauti_aac_scalable_decode(&r9, on.bytes, nbytes(&on), &c9, at9, &why) == 1);
            assert(sauti_aac_scalable_decode(&r10, on.bytes, nbytes(&on), &c10, at10, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag9, lag.bytes, nbytes(&lag), &c9, lag_at9, &why) == 1);
            assert(sauti_aac_scalable_decode(&off9, off.bytes, nbytes(&off), &c9, off_at9, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag10, lag.bytes, nbytes(&lag), &c10, lag_at10, &why) == 1);
            assert(sauti_aac_scalable_decode(&off10, off.bytes, nbytes(&off), &c10, off_at10, &why) == 1);
            assert(sauti_aac_scalable_decode(&r11, on.bytes, nbytes(&on), &c11, at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag11, lag.bytes, nbytes(&lag), &c11, lag_at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&off11, off.bytes, nbytes(&off), &c11, off_at11, &why) == 1);
            assert(sauti_aac_scalable_decode(&r12, on.bytes, nbytes(&on), &c12, at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag12, lag.bytes, nbytes(&lag), &c12, lag_at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&off12, off.bytes, nbytes(&off), &c12, off_at12, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide, on.bytes, nbytes(&on), &c1024, at1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_lag, lag.bytes, nbytes(&lag), &c1024, lag1024, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, off.bytes, nbytes(&off), &c1024, off1024, &why) == 1);
            assert(memcmp(at9, got, sizeof got) == 0);
            assert(memcmp(at10, got, sizeof got) == 0);
            assert(memcmp(lag_at9, lagged, sizeof lagged) == 0);
            assert(memcmp(lag_at10, lagged, sizeof lagged) == 0);
            assert(memcmp(off_at9, plain, sizeof plain) == 0);
            assert(memcmp(off_at10, plain, sizeof plain) == 0);
            assert(memcmp(off_at11, plain, sizeof plain) == 0);
            assert(memcmp(at12, at11, sizeof at11) == 0);
            assert(memcmp(lag_at12, lag_at11, sizeof lag_at11) == 0);
            assert(memcmp(off_at12, off_at11, sizeof off_at11) == 0);
            assert(memcmp(at1024, got, sizeof got) != 0);
            assert(memcmp(lag1024, lagged, sizeof lagged) != 0);
            assert(memcmp(off1024, plain, sizeof plain) != 0);
            if (frame == 0u) {
                assert(memcmp(got, plain, sizeof got) == 0);
                assert(memcmp(lagged, plain, sizeof lagged) == 0);
                assert(memcmp(at11, got, sizeof got) == 0);
                assert(memcmp(lag_at11, lagged, sizeof lagged) == 0);
                assert(memcmp(at1024, off1024, sizeof at1024) == 0);
                assert(memcmp(lag1024, off1024, sizeof lag1024) == 0);
            } else {
                assert(memcmp(got, plain, sizeof got) != 0);
                assert(memcmp(lagged, plain, sizeof lagged) != 0);
                assert(memcmp(got, lagged, sizeof got) != 0);
                assert(memcmp(at11, got, sizeof got) != 0);
                assert(memcmp(lag_at11, lagged, sizeof lagged) != 0);
                assert(memcmp(at11, off_at11, sizeof at11) != 0);
                assert(memcmp(lag_at11, off_at11, sizeof lag_at11) != 0);
                assert(memcmp(at11, lag_at11, sizeof at11) != 0);
                assert(memcmp(at1024, off1024, sizeof at1024) != 0);
                assert(memcmp(lag1024, off1024, sizeof lag1024) != 0);
                assert(memcmp(at1024, lag1024, sizeof at1024) != 0);
            }
            assert(any_nonzero(got, 960));
            for (unsigned i = 0; i < 8u; i++)
                assert(sauti_aac_scalable_decode(&narrow[i], on.bytes, nbytes(&on), &cn[i], group[i], &why) == 1);
            for (unsigned i = 1; i < 8u; i++)
                assert(memcmp(group[i], group[0], sizeof group[0]) == 0);
            assert(memcmp(got, group[0], sizeof got) != 0);
        }
    }
    {
        SautiAacScalableState st0, st2, lag0, lag2, off0, off2, mono, monolag;
        SautiAacScalableState e9_0, e9_2, e10_0, e10_2, wide0, wide2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r9 = mono_cfg();
        SautiAacScalableConfig r10 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u};
        float m0[1920], m2[1920], m0lag[1920], m2lag[1920], plain0[1920], plain2[1920];
        float mono_pcm[960], lag_pcm[960], at9[1920], at10[1920], at1024[2048], junk[1920];
        Bits au0 = {0}, au2 = {0}, au0lag = {0}, au2lag = {0}, au0off = {0}, au2off = {0};
        Bits mon = {0}, monlag = {0};
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        r9.channels = 2;
        r9.frame960 = 1;
        r9.rate_index = 9;
        r10.channels = 2;
        r10.frame960 = 1;
        r10.rate_index = 10;
        r1024.channels = 2;
        r1024.rate_index = 8;
        window_bits(&au0, 0, 1, 0);
        put(&au0, 2, 0);
        head_ltp(&au0, 960, 0);
        head_ltp(&au0, 960, 0);
        scalable_body(&au0, 0, 2, 100);
        scalable_body(&au0, 0, 2, 70);
        window_bits(&au2, 0, 1, 0);
        put(&au2, 2, 2);
        head_ltp(&au2, 960, 0);
        head_ltp(&au2, 960, 0);
        scalable_body(&au2, 0, 2, 100);
        scalable_body(&au2, 0, 2, 70);
        window_bits(&au0lag, 0, 1, 0);
        put(&au0lag, 2, 0);
        head_ltp(&au0lag, 256, 3);
        head_ltp(&au0lag, 256, 3);
        scalable_body(&au0lag, 0, 2, 100);
        scalable_body(&au0lag, 0, 2, 70);
        window_bits(&au2lag, 0, 1, 0);
        put(&au2lag, 2, 2);
        head_ltp(&au2lag, 256, 3);
        head_ltp(&au2lag, 256, 3);
        scalable_body(&au2lag, 0, 2, 100);
        scalable_body(&au2lag, 0, 2, 70);
        window_bits(&au0off, 0, 1, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        scalable_body(&au0off, 0, 2, 100);
        scalable_body(&au0off, 0, 2, 70);
        window_bits(&au2off, 0, 1, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        scalable_body(&au2off, 0, 2, 100);
        scalable_body(&au2off, 0, 2, 70);
        window_bits(&mon, 0, 1, 0);
        head_ltp(&mon, 960, 0);
        scalable_body(&mon, 0, 2, 100);
        window_bits(&monlag, 0, 1, 0);
        head_ltp(&monlag, 256, 3);
        scalable_body(&monlag, 0, 2, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&lag0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&lag2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&monolag, 1, 8, 0));
        assert(sauti_aac_scalable_init(&e9_0, 2, 9, 0));
        assert(sauti_aac_scalable_init(&e9_2, 2, 9, 0));
        assert(sauti_aac_scalable_init(&e10_0, 2, 10, 0));
        assert(sauti_aac_scalable_init(&e10_2, 2, 10, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag0, au0lag.bytes, nbytes(&au0lag), &pair, m0lag, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag2, au2lag.bytes, nbytes(&au2lag), &pair, m2lag, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&monolag, monlag.bytes, nbytes(&monlag), &one, lag_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&e9_0, au0.bytes, nbytes(&au0), &r9, at9, &why) == 1);
            assert(memcmp(m0, at9, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&e9_2, au2.bytes, nbytes(&au2), &r9, at9, &why) == 1);
            assert(memcmp(m2, at9, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&e10_0, au0.bytes, nbytes(&au0), &r10, at10, &why) == 1);
            assert(memcmp(m0, at10, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&e10_2, au2.bytes, nbytes(&au2), &r10, at10, &why) == 1);
            assert(memcmp(m2, at10, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, at1024, &why) == 1);
            assert(memcmp(m0, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, at1024, &why) == 1);
            assert(memcmp(m2, at1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, at1024 + 1024, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0lag, lag_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
                assert(memcmp(m0lag, plain0, sizeof m0lag) == 0);
                assert(memcmp(m2lag, plain2, sizeof m2lag) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
                assert(memcmp(m0lag, plain0, sizeof m0lag) != 0);
                assert(memcmp(m2lag, plain2, sizeof m2lag) != 0);
                assert(memcmp(m0, m0lag, sizeof m0) != 0);
                assert(memcmp(m2, m2lag, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
            for (unsigned i = 0; i < 10u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
}
/* LTP dlugiego okna na sfb 11 i sfb 39 przy 16 kHz, jedna warstwa, bez TNS.
 * Sfb 11 to linie 88..100, trzy czworki, max_sfb 12.
 * Sfb 39 to linie 772..832, pietnascie czworek, max_sfb 40.
 * Sfb 41, szesnascie czworek, max_sfb 42, jest odmowa: dlugie LTP
 * czyta co najwyzej 40 flag. To samo widmo bez LTP dekoduje sie.
 * Stereo niesie opoznienie 960. Pierwsza ramka jest bitowo rowna
 * ramce bez LTP. Druga sie rozjezdza. */
static void frame_960_ltp16_upper(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    {
        SautiAacScalableState on[5], lag[5], off[5], wide, wide_lag, wide_off;
        SautiAacScalableConfig cfg[5], c1024 = mono_cfg();
        static const unsigned rate[] = {8u, 9u, 10u, 11u, 12u};
        Bits pred = {0}, slow = {0}, plain = {0};
        float a[5][960], b[5][960], c[5][960];
        float w[1024], wl[1024], wo[1024];
        c1024.rate_index = 8;
        window_bits(&pred, 0, 12, 0);
        head_ltp_band(&pred, 960, 0, 12, 11);
        upper_body(&pred, 0, 11, 3, 100);
        window_bits(&slow, 0, 12, 0);
        head_ltp_band(&slow, 256, 3, 12, 11);
        upper_body(&slow, 0, 11, 3, 100);
        window_bits(&plain, 0, 12, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 11, 3, 100);
        for (unsigned i = 0; i < 5u; i++) {
            cfg[i] = mono_cfg();
            cfg[i].frame960 = 1;
            cfg[i].rate_index = rate[i];
            assert(sauti_aac_scalable_init(&on[i], 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&lag[i], 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&off[i], 1, rate[i], 0));
        }
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_lag, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 5u; i++) {
                assert(sauti_aac_scalable_decode(&on[i], pred.bytes, nbytes(&pred), &cfg[i], a[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&lag[i], slow.bytes, nbytes(&slow), &cfg[i], b[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&off[i], plain.bytes, nbytes(&plain), &cfg[i], c[i], &why) == 1);
            }
            assert(sauti_aac_scalable_decode(&wide, pred.bytes, nbytes(&pred), &c1024, w, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_lag, slow.bytes, nbytes(&slow), &c1024, wl, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, plain.bytes, nbytes(&plain), &c1024, wo, &why) == 1);
            assert(memcmp(a[1], a[0], sizeof a[0]) == 0);
            assert(memcmp(a[2], a[0], sizeof a[0]) == 0);
            assert(memcmp(b[1], b[0], sizeof b[0]) == 0);
            assert(memcmp(b[2], b[0], sizeof b[0]) == 0);
            assert(memcmp(c[1], c[0], sizeof c[0]) == 0);
            assert(memcmp(c[2], c[0], sizeof c[0]) == 0);
            assert(memcmp(a[4], a[3], sizeof a[0]) == 0);
            assert(memcmp(b[4], b[3], sizeof b[0]) == 0);
            assert(memcmp(c[4], c[3], sizeof c[0]) == 0);
            assert(memcmp(a[3], a[0], sizeof a[0]) != 0);
            assert(memcmp(b[3], b[0], sizeof b[0]) != 0);
            assert(memcmp(c[3], c[0], sizeof c[0]) != 0);
            assert(memcmp(a[0], w, sizeof a[0]) != 0);
            assert(memcmp(b[0], wl, sizeof b[0]) != 0);
            assert(memcmp(c[0], wo, sizeof c[0]) != 0);
            if (frame == 0u) {
                for (unsigned i = 0; i < 5u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) == 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) == 0);
                }
                assert(memcmp(w, wo, sizeof w) == 0);
                assert(memcmp(wl, wo, sizeof wl) == 0);
            } else {
                for (unsigned i = 0; i < 5u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) != 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) != 0);
                    assert(memcmp(a[i], b[i], sizeof a[0]) != 0);
                }
                assert(memcmp(w, wo, sizeof w) != 0);
                assert(memcmp(wl, wo, sizeof wl) != 0);
                assert(memcmp(w, wl, sizeof w) != 0);
            }
            assert(any_nonzero(a[0], 960));
        }
    }
    {
        SautiAacScalableState on[3], lag[3], off[3], a1, a1lag, a1off, a2, a5, a7, home;
        SautiAacScalableConfig cfg[3], c1 = mono_cfg(), c2 = mono_cfg(), c5 = mono_cfg(), c7 = mono_cfg(), c8 = mono_cfg();
        static const unsigned rep[] = {0u, 4u, 6u};
        Bits pred = {0}, slow = {0}, plain = {0};
        float a[3][960], b[3][960], c[3][960];
        float p1[960], q1[960], r1[960], p2[960], p5[960], p7[960], h[960];
        c1.frame960 = 1;
        c1.rate_index = 1;
        c2.frame960 = 1;
        c2.rate_index = 2;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c7.frame960 = 1;
        c7.rate_index = 7;
        c8.frame960 = 1;
        c8.rate_index = 8;
        window_bits(&pred, 0, 12, 0);
        head_ltp_band(&pred, 960, 0, 12, 11);
        upper_body(&pred, 0, 11, 3, 100);
        window_bits(&slow, 0, 12, 0);
        head_ltp_band(&slow, 256, 3, 12, 11);
        upper_body(&slow, 0, 11, 3, 100);
        window_bits(&plain, 0, 12, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 11, 3, 100);
        for (unsigned i = 0; i < 3u; i++) {
            cfg[i] = mono_cfg();
            cfg[i].frame960 = 1;
            cfg[i].rate_index = rep[i];
            assert(sauti_aac_scalable_init(&on[i], 1, rep[i], 0));
            assert(sauti_aac_scalable_init(&lag[i], 1, rep[i], 0));
            assert(sauti_aac_scalable_init(&off[i], 1, rep[i], 0));
        }
        assert(sauti_aac_scalable_init(&a1, 1, 1, 0));
        assert(sauti_aac_scalable_init(&a1lag, 1, 1, 0));
        assert(sauti_aac_scalable_init(&a1off, 1, 1, 0));
        assert(sauti_aac_scalable_init(&a2, 1, 2, 0));
        assert(sauti_aac_scalable_init(&a5, 1, 5, 0));
        assert(sauti_aac_scalable_init(&a7, 1, 7, 0));
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 3u; i++) {
                assert(sauti_aac_scalable_decode(&on[i], pred.bytes, nbytes(&pred), &cfg[i], a[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&lag[i], slow.bytes, nbytes(&slow), &cfg[i], b[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&off[i], plain.bytes, nbytes(&plain), &cfg[i], c[i], &why) == 1);
            }
            assert(sauti_aac_scalable_decode(&a1, pred.bytes, nbytes(&pred), &c1, p1, &why) == 1);
            assert(sauti_aac_scalable_decode(&a1lag, slow.bytes, nbytes(&slow), &c1, q1, &why) == 1);
            assert(sauti_aac_scalable_decode(&a1off, plain.bytes, nbytes(&plain), &c1, r1, &why) == 1);
            assert(sauti_aac_scalable_decode(&a2, pred.bytes, nbytes(&pred), &c2, p2, &why) == 1);
            assert(sauti_aac_scalable_decode(&a5, pred.bytes, nbytes(&pred), &c5, p5, &why) == 1);
            assert(sauti_aac_scalable_decode(&a7, pred.bytes, nbytes(&pred), &c7, p7, &why) == 1);
            assert(sauti_aac_scalable_decode(&home, pred.bytes, nbytes(&pred), &c8, h, &why) == 1);
            assert(memcmp(p1, a[0], sizeof p1) == 0);
            assert(memcmp(q1, b[0], sizeof q1) == 0);
            assert(memcmp(r1, c[0], sizeof r1) == 0);
            assert(memcmp(p2, a[0], sizeof p2) == 0);
            assert(memcmp(p5, a[1], sizeof p5) == 0);
            assert(memcmp(p7, a[2], sizeof p7) == 0);
            assert(memcmp(a[0], a[1], sizeof a[0]) != 0);
            assert(memcmp(a[1], a[2], sizeof a[0]) != 0);
            assert(memcmp(a[0], a[2], sizeof a[0]) != 0);
            assert(memcmp(b[0], b[1], sizeof b[0]) != 0);
            assert(memcmp(c[0], c[1], sizeof c[0]) != 0);
            assert(memcmp(a[0], h, sizeof a[0]) != 0);
            assert(memcmp(a[1], h, sizeof a[0]) != 0);
            assert(memcmp(a[2], h, sizeof a[0]) != 0);
            if (frame == 0u) {
                for (unsigned i = 0; i < 3u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) == 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) == 0);
                }
            } else {
                for (unsigned i = 0; i < 3u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) != 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) != 0);
                    assert(memcmp(a[i], b[i], sizeof a[0]) != 0);
                }
            }
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, e9_0, e9_2, e10_0, e10_2;
        SautiAacScalableState wide0, wide2, wide_off0, wide_off2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r9 = mono_cfg();
        SautiAacScalableConfig r10 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u};
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920];
        float mono_pcm[960], at[1920], wide[2048], offw[2048], junk[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        r9.channels = 2;
        r9.frame960 = 1;
        r9.rate_index = 9;
        r10.channels = 2;
        r10.frame960 = 1;
        r10.rate_index = 10;
        r1024.channels = 2;
        r1024.rate_index = 8;
        window_bits(&au0, 0, 12, 0);
        put(&au0, 2, 0);
        head_ltp_band(&au0, 960, 0, 12, 11);
        head_ltp_band(&au0, 960, 0, 12, 11);
        upper_body(&au0, 0, 11, 3, 100);
        upper_body(&au0, 0, 11, 3, 70);
        window_bits(&au2, 0, 12, 0);
        put(&au2, 2, 2);
        head_ltp_band(&au2, 960, 0, 12, 11);
        head_ltp_band(&au2, 960, 0, 12, 11);
        upper_body(&au2, 0, 11, 3, 100);
        upper_body(&au2, 0, 11, 3, 70);
        window_bits(&au0off, 0, 12, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 0, 11, 3, 100);
        upper_body(&au0off, 0, 11, 3, 70);
        window_bits(&au2off, 0, 12, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 0, 11, 3, 100);
        upper_body(&au2off, 0, 11, 3, 70);
        window_bits(&mon, 0, 12, 0);
        head_ltp_band(&mon, 960, 0, 12, 11);
        upper_body(&mon, 0, 11, 3, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&e9_0, 2, 9, 0));
        assert(sauti_aac_scalable_init(&e9_2, 2, 9, 0));
        assert(sauti_aac_scalable_init(&e10_0, 2, 10, 0));
        assert(sauti_aac_scalable_init(&e10_2, 2, 10, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&e9_0, au0.bytes, nbytes(&au0), &r9, at, &why) == 1);
            assert(memcmp(m0, at, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&e9_2, au2.bytes, nbytes(&au2), &r9, at, &why) == 1);
            assert(memcmp(m2, at, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&e10_0, au0.bytes, nbytes(&au0), &r10, at, &why) == 1);
            assert(memcmp(m0, at, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&e10_2, au2.bytes, nbytes(&au2), &r10, at, &why) == 1);
            assert(memcmp(m2, at, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, wide, &why) == 1);
            assert(memcmp(m0, wide, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, wide + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide_off0, au0off.bytes, nbytes(&au0off), &r1024, offw, &why) == 1);
            if (frame == 0u) assert(memcmp(wide, offw, sizeof wide) == 0);
            else assert(memcmp(wide, offw, sizeof wide) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, wide, &why) == 1);
            assert(memcmp(m2, wide, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, wide + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide_off2, au2off.bytes, nbytes(&au2off), &r1024, offw, &why) == 1);
            if (frame == 0u) assert(memcmp(wide, offw, sizeof wide) == 0);
            else assert(memcmp(wide, offw, sizeof wide) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
            for (unsigned i = 0; i < 8u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, a12_0, a12_2, home0, home2;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r12 = mono_cfg();
        SautiAacScalableConfig home = mono_cfg();
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0}, h0 = {0}, h2 = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920], mono_pcm[960], at[1920], hm0[1920], hm2[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        one.frame960 = 1;
        one.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        home.channels = 2;
        home.frame960 = 1;
        home.rate_index = 8;
        window_bits(&au0, 0, 12, 0);
        put(&au0, 2, 0);
        head_ltp_band(&au0, 960, 0, 12, 11);
        head_ltp_band(&au0, 960, 0, 12, 11);
        upper_body(&au0, 0, 11, 3, 100);
        upper_body(&au0, 0, 11, 3, 70);
        window_bits(&au2, 0, 12, 0);
        put(&au2, 2, 2);
        head_ltp_band(&au2, 960, 0, 12, 11);
        head_ltp_band(&au2, 960, 0, 12, 11);
        upper_body(&au2, 0, 11, 3, 100);
        upper_body(&au2, 0, 11, 3, 70);
        window_bits(&au0off, 0, 12, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 0, 11, 3, 100);
        upper_body(&au0off, 0, 11, 3, 70);
        window_bits(&au2off, 0, 12, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 0, 11, 3, 100);
        upper_body(&au2off, 0, 11, 3, 70);
        window_bits(&mon, 0, 12, 0);
        head_ltp_band(&mon, 960, 0, 12, 11);
        upper_body(&mon, 0, 11, 3, 100);
        window_bits(&h0, 0, 12, 0);
        put(&h0, 2, 0);
        head_ltp_band(&h0, 960, 0, 12, 11);
        head_ltp_band(&h0, 960, 0, 12, 11);
        upper_body(&h0, 0, 11, 3, 100);
        upper_body(&h0, 0, 11, 3, 70);
        window_bits(&h2, 0, 12, 0);
        put(&h2, 2, 2);
        head_ltp_band(&h2, 960, 0, 12, 11);
        head_ltp_band(&h2, 960, 0, 12, 11);
        upper_body(&h2, 0, 11, 3, 100);
        upper_body(&h2, 0, 11, 3, 70);
        assert(sauti_aac_scalable_init(&st0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 11, 0));
        assert(sauti_aac_scalable_init(&a12_0, 2, 12, 0));
        assert(sauti_aac_scalable_init(&a12_2, 2, 12, 0));
        assert(sauti_aac_scalable_init(&home0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&home2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&a12_0, au0.bytes, nbytes(&au0), &r12, at, &why) == 1);
            assert(memcmp(m0, at, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&a12_2, au2.bytes, nbytes(&au2), &r12, at, &why) == 1);
            assert(memcmp(m2, at, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&home0, h0.bytes, nbytes(&h0), &home, hm0, &why) == 1);
            assert(sauti_aac_scalable_decode(&home2, h2.bytes, nbytes(&h2), &home, hm2, &why) == 1);
            assert(memcmp(m0, hm0, sizeof m0) != 0);
            assert(memcmp(m2, hm2, sizeof m2) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
        }
    }
    {
        SautiAacScalableState on[5], lag[5], off[5], wide, wide_lag, wide_off;
        SautiAacScalableConfig cfg[5], c1024 = mono_cfg();
        static const unsigned rate[] = {8u, 9u, 10u, 11u, 12u};
        Bits pred = {0}, slow = {0}, plain = {0};
        float a[5][960], b[5][960], c[5][960];
        float w[1024], wl[1024], wo[1024];
        c1024.rate_index = 8;
        window_bits(&pred, 0, 40, 0);
        head_ltp_band(&pred, 960, 0, 40, 39);
        upper_body(&pred, 0, 39, 15, 100);
        window_bits(&slow, 0, 40, 0);
        head_ltp_band(&slow, 256, 3, 40, 39);
        upper_body(&slow, 0, 39, 15, 100);
        window_bits(&plain, 0, 40, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 39, 15, 100);
        for (unsigned i = 0; i < 5u; i++) {
            cfg[i] = mono_cfg();
            cfg[i].frame960 = 1;
            cfg[i].rate_index = rate[i];
            assert(sauti_aac_scalable_init(&on[i], 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&lag[i], 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&off[i], 1, rate[i], 0));
        }
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_lag, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 5u; i++) {
                assert(sauti_aac_scalable_decode(&on[i], pred.bytes, nbytes(&pred), &cfg[i], a[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&lag[i], slow.bytes, nbytes(&slow), &cfg[i], b[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&off[i], plain.bytes, nbytes(&plain), &cfg[i], c[i], &why) == 1);
            }
            assert(sauti_aac_scalable_decode(&wide, pred.bytes, nbytes(&pred), &c1024, w, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_lag, slow.bytes, nbytes(&slow), &c1024, wl, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, plain.bytes, nbytes(&plain), &c1024, wo, &why) == 1);
            assert(memcmp(a[1], a[0], sizeof a[0]) == 0);
            assert(memcmp(a[2], a[0], sizeof a[0]) == 0);
            assert(memcmp(b[1], b[0], sizeof b[0]) == 0);
            assert(memcmp(b[2], b[0], sizeof b[0]) == 0);
            assert(memcmp(c[1], c[0], sizeof c[0]) == 0);
            assert(memcmp(c[2], c[0], sizeof c[0]) == 0);
            assert(memcmp(a[4], a[3], sizeof a[0]) == 0);
            assert(memcmp(b[4], b[3], sizeof b[0]) == 0);
            assert(memcmp(c[4], c[3], sizeof c[0]) == 0);
            assert(memcmp(a[3], a[0], sizeof a[0]) != 0);
            assert(memcmp(b[3], b[0], sizeof b[0]) != 0);
            assert(memcmp(c[3], c[0], sizeof c[0]) != 0);
            assert(memcmp(a[0], w, sizeof a[0]) != 0);
            assert(memcmp(b[0], wl, sizeof b[0]) != 0);
            assert(memcmp(c[0], wo, sizeof c[0]) != 0);
            if (frame == 0u) {
                for (unsigned i = 0; i < 5u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) == 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) == 0);
                }
                assert(memcmp(w, wo, sizeof w) == 0);
                assert(memcmp(wl, wo, sizeof wl) == 0);
            } else {
                for (unsigned i = 0; i < 5u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) != 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) != 0);
                    assert(memcmp(a[i], b[i], sizeof a[0]) != 0);
                }
                assert(memcmp(w, wo, sizeof w) != 0);
                assert(memcmp(wl, wo, sizeof wl) != 0);
                assert(memcmp(w, wl, sizeof w) != 0);
            }
            assert(any_nonzero(a[0], 960));
        }
    }
    {
        SautiAacScalableState on[4], lag[4], off[4], a1, a1lag, a1off, a5, a7, home;
        SautiAacScalableConfig cfg[4], c1 = mono_cfg(), c5 = mono_cfg(), c7 = mono_cfg(), c8 = mono_cfg();
        static const unsigned rep[] = {0u, 2u, 4u, 6u};
        Bits pred = {0}, slow = {0}, plain = {0};
        float a[4][960], b[4][960], c[4][960];
        float p1[960], q1[960], r1[960], p5[960], p7[960], h[960];
        c1.frame960 = 1;
        c1.rate_index = 1;
        c5.frame960 = 1;
        c5.rate_index = 5;
        c7.frame960 = 1;
        c7.rate_index = 7;
        c8.frame960 = 1;
        c8.rate_index = 8;
        window_bits(&pred, 0, 40, 0);
        head_ltp_band(&pred, 960, 0, 40, 39);
        upper_body(&pred, 0, 39, 15, 100);
        window_bits(&slow, 0, 40, 0);
        head_ltp_band(&slow, 256, 3, 40, 39);
        upper_body(&slow, 0, 39, 15, 100);
        window_bits(&plain, 0, 40, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 39, 15, 100);
        for (unsigned i = 0; i < 4u; i++) {
            cfg[i] = mono_cfg();
            cfg[i].frame960 = 1;
            cfg[i].rate_index = rep[i];
            assert(sauti_aac_scalable_init(&on[i], 1, rep[i], 0));
            assert(sauti_aac_scalable_init(&lag[i], 1, rep[i], 0));
            assert(sauti_aac_scalable_init(&off[i], 1, rep[i], 0));
        }
        assert(sauti_aac_scalable_init(&a1, 1, 1, 0));
        assert(sauti_aac_scalable_init(&a1lag, 1, 1, 0));
        assert(sauti_aac_scalable_init(&a1off, 1, 1, 0));
        assert(sauti_aac_scalable_init(&a5, 1, 5, 0));
        assert(sauti_aac_scalable_init(&a7, 1, 7, 0));
        assert(sauti_aac_scalable_init(&home, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 4u; i++) {
                assert(sauti_aac_scalable_decode(&on[i], pred.bytes, nbytes(&pred), &cfg[i], a[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&lag[i], slow.bytes, nbytes(&slow), &cfg[i], b[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&off[i], plain.bytes, nbytes(&plain), &cfg[i], c[i], &why) == 1);
            }
            assert(sauti_aac_scalable_decode(&a1, pred.bytes, nbytes(&pred), &c1, p1, &why) == 1);
            assert(sauti_aac_scalable_decode(&a1lag, slow.bytes, nbytes(&slow), &c1, q1, &why) == 1);
            assert(sauti_aac_scalable_decode(&a1off, plain.bytes, nbytes(&plain), &c1, r1, &why) == 1);
            assert(sauti_aac_scalable_decode(&a5, pred.bytes, nbytes(&pred), &c5, p5, &why) == 1);
            assert(sauti_aac_scalable_decode(&a7, pred.bytes, nbytes(&pred), &c7, p7, &why) == 1);
            assert(sauti_aac_scalable_decode(&home, pred.bytes, nbytes(&pred), &c8, h, &why) == 1);
            assert(memcmp(p1, a[0], sizeof p1) == 0);
            assert(memcmp(q1, b[0], sizeof q1) == 0);
            assert(memcmp(r1, c[0], sizeof r1) == 0);
            assert(memcmp(a[0], a[1], sizeof a[0]) != 0);
            assert(memcmp(p5, a[2], sizeof p5) == 0);
            assert(memcmp(p7, a[3], sizeof p7) == 0);
            assert(memcmp(a[1], a[2], sizeof a[0]) != 0);
            assert(memcmp(a[2], a[3], sizeof a[0]) != 0);
            assert(memcmp(a[0], a[2], sizeof a[0]) != 0);
            assert(memcmp(b[0], b[1], sizeof b[0]) != 0);
            assert(memcmp(c[0], c[1], sizeof c[0]) != 0);
            for (unsigned i = 0; i < 4u; i++)
                assert(memcmp(a[i], h, sizeof a[0]) != 0);
            if (frame == 0u) {
                for (unsigned i = 0; i < 4u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) == 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) == 0);
                }
            } else {
                for (unsigned i = 0; i < 4u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) != 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) != 0);
                    assert(memcmp(a[i], b[i], sizeof a[0]) != 0);
                }
            }
        }
    }
    {
        SautiAacScalableState st0, st2, off0, off2, mono, e9_0, e9_2, e10_0, e10_2;
        SautiAacScalableState wide0, wide2, wide_off0, wide_off2, reject;
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig one = mono_cfg();
        SautiAacScalableConfig r9 = mono_cfg();
        SautiAacScalableConfig r10 = mono_cfg();
        SautiAacScalableConfig r1024 = mono_cfg();
        static const unsigned bad_rate[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 11u, 12u};
        Bits au0 = {0}, au2 = {0}, au0off = {0}, au2off = {0}, mon = {0};
        float m0[1920], m2[1920], plain0[1920], plain2[1920];
        float mono_pcm[960], at[1920], wide_pcm[2048], junk[2048];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        r9.channels = 2;
        r9.frame960 = 1;
        r9.rate_index = 9;
        r10.channels = 2;
        r10.frame960 = 1;
        r10.rate_index = 10;
        r1024.channels = 2;
        r1024.rate_index = 8;
        window_bits(&au0, 0, 40, 0);
        put(&au0, 2, 0);
        head_ltp_band(&au0, 960, 0, 40, 39);
        head_ltp_band(&au0, 960, 0, 40, 39);
        upper_body(&au0, 0, 39, 15, 100);
        upper_body(&au0, 0, 39, 15, 70);
        window_bits(&au2, 0, 40, 0);
        put(&au2, 2, 2);
        head_ltp_band(&au2, 960, 0, 40, 39);
        head_ltp_band(&au2, 960, 0, 40, 39);
        upper_body(&au2, 0, 39, 15, 100);
        upper_body(&au2, 0, 39, 15, 70);
        window_bits(&au0off, 0, 40, 0);
        put(&au0off, 2, 0);
        scalable_channel_head(&au0off, 0);
        scalable_channel_head(&au0off, 0);
        upper_body(&au0off, 0, 39, 15, 100);
        upper_body(&au0off, 0, 39, 15, 70);
        window_bits(&au2off, 0, 40, 0);
        put(&au2off, 2, 2);
        scalable_channel_head(&au2off, 0);
        scalable_channel_head(&au2off, 0);
        upper_body(&au2off, 0, 39, 15, 100);
        upper_body(&au2off, 0, 39, 15, 70);
        window_bits(&mon, 0, 40, 0);
        head_ltp_band(&mon, 960, 0, 40, 39);
        upper_body(&mon, 0, 39, 15, 100);
        assert(sauti_aac_scalable_init(&st0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&st2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&e9_0, 2, 9, 0));
        assert(sauti_aac_scalable_init(&e9_2, 2, 9, 0));
        assert(sauti_aac_scalable_init(&e10_0, 2, 10, 0));
        assert(sauti_aac_scalable_init(&e10_2, 2, 10, 0));
        assert(sauti_aac_scalable_init(&wide0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&st0, au0.bytes, nbytes(&au0), &pair, m0, &why) == 1);
            assert(sauti_aac_scalable_decode(&st2, au2.bytes, nbytes(&au2), &pair, m2, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, au0off.bytes, nbytes(&au0off), &pair, plain0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, au2off.bytes, nbytes(&au2off), &pair, plain2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mono_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&e9_0, au0.bytes, nbytes(&au0), &r9, at, &why) == 1);
            assert(memcmp(m0, at, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&e9_2, au2.bytes, nbytes(&au2), &r9, at, &why) == 1);
            assert(memcmp(m2, at, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&e10_0, au0.bytes, nbytes(&au0), &r10, at, &why) == 1);
            assert(memcmp(m0, at, sizeof m0) == 0);
            assert(sauti_aac_scalable_decode(&e10_2, au2.bytes, nbytes(&au2), &r10, at, &why) == 1);
            assert(memcmp(m2, at, sizeof m2) == 0);
            assert(sauti_aac_scalable_decode(&wide0, au0.bytes, nbytes(&au0), &r1024, wide_pcm, &why) == 1);
            assert(memcmp(m0, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(m0 + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide_off0, au0off.bytes, nbytes(&au0off), &r1024, junk, &why) == 1);
            if (frame == 0u) assert(memcmp(wide_pcm, junk, sizeof wide_pcm) == 0);
            else assert(memcmp(wide_pcm, junk, sizeof wide_pcm) != 0);
            assert(sauti_aac_scalable_decode(&wide2, au2.bytes, nbytes(&au2), &r1024, wide_pcm, &why) == 1);
            assert(memcmp(m2, wide_pcm, 960u * sizeof(float)) != 0);
            assert(memcmp(m2 + 960, wide_pcm + 1024, 960u * sizeof(float)) != 0);
            assert(sauti_aac_scalable_decode(&wide_off2, au2off.bytes, nbytes(&au2off), &r1024, junk, &why) == 1);
            if (frame == 0u) assert(memcmp(wide_pcm, junk, sizeof wide_pcm) == 0);
            else assert(memcmp(wide_pcm, junk, sizeof wide_pcm) != 0);
            assert(memcmp(m0, m0 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m2, m2 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(m0, mono_pcm, 960u * sizeof(float)) == 0);
            assert(memcmp(m0, m2, sizeof m0) != 0);
            if (frame == 0u) {
                assert(memcmp(m0, plain0, sizeof m0) == 0);
                assert(memcmp(m2, plain2, sizeof m2) == 0);
            } else {
                assert(memcmp(m0, plain0, sizeof m0) != 0);
                assert(memcmp(m2, plain2, sizeof m2) != 0);
            }
            assert(any_nonzero(m0, 1920));
            assert(any_nonzero(m2, 1920));
            for (unsigned i = 0; i < 10u; i++) {
                SautiAacScalableConfig bad = mono_cfg();
                bad.channels = 2;
                bad.frame960 = 1;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au0.bytes, nbytes(&au0), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
                assert(sauti_aac_scalable_init(&reject, 2, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode(&reject, au2.bytes, nbytes(&au2), &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableState st, plain, wide, wide_off, stereo, mask2, rate0, rate0off, rate11off;
        SautiAacScalableConfig c8 = mono_cfg();
        SautiAacScalableConfig c0 = mono_cfg();
        SautiAacScalableConfig c11 = mono_cfg();
        SautiAacScalableConfig c1024 = mono_cfg();
        SautiAacScalableConfig cst = mono_cfg();
        Bits pred = {0}, off = {0}, pair = {0}, pair2 = {0};
        float pcm[1024], junk[2048];
        c8.frame960 = 1;
        c8.rate_index = 8;
        c0.frame960 = 1;
        c0.rate_index = 0;
        c11.frame960 = 1;
        c11.rate_index = 11;
        c1024.rate_index = 8;
        cst.channels = 2;
        cst.frame960 = 1;
        cst.rate_index = 8;
        window_bits(&pred, 0, 42, 0);
        head_ltp_band(&pred, 960, 0, 42, 41);
        upper_body(&pred, 0, 41, 16, 100);
        window_bits(&off, 0, 42, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 41, 16, 100);
        window_bits(&pair, 0, 42, 0);
        put(&pair, 2, 0);
        head_ltp_band(&pair, 960, 0, 42, 41);
        head_ltp_band(&pair, 960, 0, 42, 41);
        upper_body(&pair, 0, 41, 16, 100);
        upper_body(&pair, 0, 41, 16, 70);
        window_bits(&pair2, 0, 42, 0);
        put(&pair2, 2, 2);
        head_ltp_band(&pair2, 960, 0, 42, 41);
        head_ltp_band(&pair2, 960, 0, 42, 41);
        upper_body(&pair2, 0, 41, 16, 100);
        upper_body(&pair2, 0, 41, 16, 70);
        for (unsigned rate = 0; rate < 13u; rate++) {
            SautiAacScalableConfig cfg = mono_cfg();
            cfg.frame960 = 1;
            cfg.rate_index = rate;
            assert(sauti_aac_scalable_init(&st, 1, rate, 0));
            assert(sauti_aac_scalable_decode(&st, pred.bytes, nbytes(&pred), &cfg, pcm, &why) == -1);
            assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        }
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_decode(&wide, pred.bytes, nbytes(&pred), &c1024, junk, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(sauti_aac_scalable_init(&plain, 1, 8, 0));
        assert(sauti_aac_scalable_decode(&plain, off.bytes, nbytes(&off), &c8, pcm, &why) == 1);
        assert(any_nonzero(pcm, 960));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        assert(sauti_aac_scalable_decode(&wide_off, off.bytes, nbytes(&off), &c1024, junk, &why) == 1);
        assert(any_nonzero(junk, 1024));
        assert(sauti_aac_scalable_init(&stereo, 2, 8, 0));
        assert(sauti_aac_scalable_decode(&stereo, pair.bytes, nbytes(&pair), &cst, junk, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(sauti_aac_scalable_init(&mask2, 2, 8, 0));
        assert(sauti_aac_scalable_decode(&mask2, pair2.bytes, nbytes(&pair2), &cst, junk, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(sauti_aac_scalable_init(&rate0, 1, 0, 0));
        assert(sauti_aac_scalable_decode(&rate0, pred.bytes, nbytes(&pred), &c0, pcm, &why) == -1);
        assert(why == SAUTI_AAC_SCALABLE_UNSUPPORTED);
        assert(sauti_aac_scalable_init(&rate0off, 1, 0, 0));
        assert(sauti_aac_scalable_decode(&rate0off, off.bytes, nbytes(&off), &c0, pcm, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_BAD);
        assert(sauti_aac_scalable_init(&rate11off, 1, 11, 0));
        assert(sauti_aac_scalable_decode(&rate11off, off.bytes, nbytes(&off), &c11, pcm, &why) == 0);
        assert(why == SAUTI_AAC_SCALABLE_BAD);
    }
}
/* TNS i dlugie LTP. used_sfb == max_sfb gasi kazda flage. */
static void head_tns_ltp_band(Bits *b, unsigned length, unsigned tcoef,
                               unsigned lag, unsigned lcoef,
                               unsigned max_sfb, unsigned used_sfb) {
    put(b, 1, 1);
    tns_long(b, length, tcoef);
    put(b, 1, 1);
    put(b, 11, lag);
    put(b, 3, lcoef);
    for (unsigned sfb = 0; sfb < max_sfb; sfb++)
        put(b, 1, sfb == used_sfb ? 1u : 0u);
}
/* TNS razem z dlugim LTP na sfb 11 jednej warstwy 960 przy 16 kHz.
 * Filtr dlugosci 31, rzad 1, wspolczynnik 2. Linie 88..100, trzy
 * czworki, max_sfb 12, jedna flaga na sfb 11. Pusty bufor: ramka 0
 * rowna samemu TNS. Wygaszona flaga zostaje na tej sciezce przez obie
 * ramki. Tam, gdzie filtr nie obejmuje linii, PCM zostaje przy LTP bez TNS. */
static void frame_960_ltp16_tns(void) {
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    Bits pred = {0}, slow = {0}, plain = {0}, bare = {0}, bare_lag = {0}, clear = {0};
    window_bits(&pred, 0, 12, 0);
    head_tns_ltp_band(&pred, 31, 2, 960, 0, 12, 11);
    upper_body(&pred, 0, 11, 3, 100);
    window_bits(&slow, 0, 12, 0);
    head_tns_ltp_band(&slow, 31, 2, 256, 3, 12, 11);
    upper_body(&slow, 0, 11, 3, 100);
    window_bits(&plain, 0, 12, 0);
    head_tns(&plain, 1, 31, 2);
    upper_body(&plain, 0, 11, 3, 100);
    window_bits(&bare, 0, 12, 0);
    head_ltp_band(&bare, 960, 0, 12, 11);
    upper_body(&bare, 0, 11, 3, 100);
    window_bits(&bare_lag, 0, 12, 0);
    head_ltp_band(&bare_lag, 256, 3, 12, 11);
    upper_body(&bare_lag, 0, 11, 3, 100);
    window_bits(&clear, 0, 12, 0);
    head_tns_ltp_band(&clear, 31, 2, 960, 0, 12, 12);
    upper_body(&clear, 0, 11, 3, 100);
    {
        SautiAacScalableState on[5], lag[5], off[5], wide, wide_lag, wide_off;
        SautiAacScalableConfig cfg[5], c1024 = mono_cfg();
        static const unsigned rate[] = {8u, 9u, 10u, 11u, 12u};
        float a[5][960], b[5][960], c[5][960];
        float w[1024], wl[1024], wo[1024];
        c1024.rate_index = 8;
        for (unsigned i = 0; i < 5u; i++) {
            cfg[i] = mono_cfg();
            cfg[i].frame960 = 1;
            cfg[i].rate_index = rate[i];
            assert(sauti_aac_scalable_init(&on[i], 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&lag[i], 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&off[i], 1, rate[i], 0));
        }
        assert(sauti_aac_scalable_init(&wide, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_lag, 1, 8, 0));
        assert(sauti_aac_scalable_init(&wide_off, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 5u; i++) {
                assert(sauti_aac_scalable_decode(&on[i], pred.bytes, nbytes(&pred), &cfg[i], a[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&lag[i], slow.bytes, nbytes(&slow), &cfg[i], b[i], &why) == 1);
                assert(sauti_aac_scalable_decode(&off[i], plain.bytes, nbytes(&plain), &cfg[i], c[i], &why) == 1);
            }
            assert(sauti_aac_scalable_decode(&wide, pred.bytes, nbytes(&pred), &c1024, w, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_lag, slow.bytes, nbytes(&slow), &c1024, wl, &why) == 1);
            assert(sauti_aac_scalable_decode(&wide_off, plain.bytes, nbytes(&plain), &c1024, wo, &why) == 1);
            assert(memcmp(a[1], a[0], sizeof a[0]) == 0);
            assert(memcmp(a[2], a[0], sizeof a[0]) == 0);
            assert(memcmp(b[1], b[0], sizeof b[0]) == 0);
            assert(memcmp(b[2], b[0], sizeof b[0]) == 0);
            assert(memcmp(c[1], c[0], sizeof c[0]) == 0);
            assert(memcmp(c[2], c[0], sizeof c[0]) == 0);
            assert(memcmp(a[4], a[3], sizeof a[0]) == 0);
            assert(memcmp(b[4], b[3], sizeof b[0]) == 0);
            assert(memcmp(c[4], c[3], sizeof c[0]) == 0);
            assert(memcmp(a[3], a[0], sizeof a[0]) != 0);
            assert(memcmp(b[3], b[0], sizeof b[0]) != 0);
            assert(memcmp(c[3], c[0], sizeof c[0]) != 0);
            assert(memcmp(a[0], w, sizeof a[0]) != 0);
            assert(memcmp(b[0], wl, sizeof b[0]) != 0);
            assert(memcmp(c[0], wo, sizeof c[0]) != 0);
            if (frame == 0u) {
                for (unsigned i = 0; i < 5u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) == 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) == 0);
                }
                assert(memcmp(w, wo, sizeof w) == 0);
                assert(memcmp(wl, wo, sizeof wl) == 0);
            } else {
                for (unsigned i = 0; i < 5u; i++) {
                    assert(memcmp(a[i], c[i], sizeof a[0]) != 0);
                    assert(memcmp(b[i], c[i], sizeof b[0]) != 0);
                    assert(memcmp(a[i], b[i], sizeof a[0]) != 0);
                }
                assert(memcmp(w, wo, sizeof w) != 0);
                assert(memcmp(wl, wo, sizeof wl) != 0);
                assert(memcmp(w, wl, sizeof w) != 0);
            }
            assert(any_nonzero(a[0], 960));
        }
    }
    {
        SautiAacScalableState on, lag, off, clr, nob, nlag;
        static const unsigned rate[] = {0u, 2u, 4u, 6u, 8u, 11u};
        static const int miss[] = {0, 1, 1, 1, 0, 0};
        for (unsigned i = 0; i < 6u; i++) {
            SautiAacScalableConfig cfg = mono_cfg();
            float a[960], b[960], c[960], d[960], e[960], f[960];
            cfg.frame960 = 1;
            cfg.rate_index = rate[i];
            assert(sauti_aac_scalable_init(&on, 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&lag, 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&off, 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&clr, 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&nob, 1, rate[i], 0));
            assert(sauti_aac_scalable_init(&nlag, 1, rate[i], 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&on, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode(&lag, slow.bytes, nbytes(&slow), &cfg, b, &why) == 1);
                assert(sauti_aac_scalable_decode(&off, plain.bytes, nbytes(&plain), &cfg, c, &why) == 1);
                assert(sauti_aac_scalable_decode(&clr, clear.bytes, nbytes(&clear), &cfg, d, &why) == 1);
                assert(sauti_aac_scalable_decode(&nob, bare.bytes, nbytes(&bare), &cfg, e, &why) == 1);
                assert(sauti_aac_scalable_decode(&nlag, bare_lag.bytes, nbytes(&bare_lag), &cfg, f, &why) == 1);
                assert(memcmp(d, c, sizeof a) == 0);
                if (frame == 0u) {
                    assert(memcmp(a, c, sizeof a) == 0);
                    assert(memcmp(b, c, sizeof a) == 0);
                } else {
                    assert(memcmp(a, c, sizeof a) != 0);
                    assert(memcmp(b, c, sizeof a) != 0);
                    assert(memcmp(a, b, sizeof a) != 0);
                }
                if (miss[i]) {
                    assert(memcmp(a, e, sizeof a) == 0);
                    assert(memcmp(b, f, sizeof a) == 0);
                } else {
                    assert(memcmp(a, e, sizeof a) != 0);
                    assert(memcmp(b, f, sizeof a) != 0);
                }
            }
        }
    }
    {
        SautiAacScalableState on, lag, off, clr, nob, nlag;
        SautiAacScalableConfig cfg = mono_cfg();
        float a[1024], b[1024], c[1024], d[1024], e[1024], f[1024];
        cfg.rate_index = 8;
        assert(sauti_aac_scalable_init(&on, 1, 8, 0));
        assert(sauti_aac_scalable_init(&lag, 1, 8, 0));
        assert(sauti_aac_scalable_init(&off, 1, 8, 0));
        assert(sauti_aac_scalable_init(&clr, 1, 8, 0));
        assert(sauti_aac_scalable_init(&nob, 1, 8, 0));
        assert(sauti_aac_scalable_init(&nlag, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&on, pred.bytes, nbytes(&pred), &cfg, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&lag, slow.bytes, nbytes(&slow), &cfg, b, &why) == 1);
            assert(sauti_aac_scalable_decode(&off, plain.bytes, nbytes(&plain), &cfg, c, &why) == 1);
            assert(sauti_aac_scalable_decode(&clr, clear.bytes, nbytes(&clear), &cfg, d, &why) == 1);
            assert(sauti_aac_scalable_decode(&nob, bare.bytes, nbytes(&bare), &cfg, e, &why) == 1);
            assert(sauti_aac_scalable_decode(&nlag, bare_lag.bytes, nbytes(&bare_lag), &cfg, f, &why) == 1);
            assert(memcmp(d, c, sizeof a) == 0);
            assert(memcmp(a, e, sizeof a) == 0);
            assert(memcmp(b, f, sizeof a) == 0);
            if (frame == 0u) {
                assert(memcmp(a, c, sizeof a) == 0);
                assert(memcmp(b, c, sizeof a) == 0);
            } else {
                assert(memcmp(a, c, sizeof a) != 0);
                assert(memcmp(b, c, sizeof a) != 0);
                assert(memcmp(a, b, sizeof a) != 0);
            }
        }
    }
    {
        SautiAacScalableState st[6];
        SautiAacScalableConfig cfg[6];
        static const unsigned rate[] = {0u, 2u, 4u, 6u, 8u, 11u};
        float pcm[6][960];
        for (unsigned i = 0; i < 6u; i++) {
            cfg[i] = mono_cfg();
            cfg[i].frame960 = 1;
            cfg[i].rate_index = rate[i];
            assert(sauti_aac_scalable_init(&st[i], 1, rate[i], 0));
        }
        for (unsigned frame = 0; frame < 2u; frame++) {
            for (unsigned i = 0; i < 6u; i++)
                assert(sauti_aac_scalable_decode(&st[i], pred.bytes, nbytes(&pred), &cfg[i], pcm[i], &why) == 1);
            for (unsigned i = 0; i < 6u; i++)
                for (unsigned j = i + 1u; j < 6u; j++)
                    assert(memcmp(pcm[i], pcm[j], sizeof pcm[0]) != 0);
        }
    }
    {
        static const unsigned pair[][2] = {
            {1u, 0u}, {3u, 4u}, {5u, 4u}, {7u, 6u}, {9u, 8u}, {10u, 8u}, {12u, 11u}
        };
        for (unsigned p = 0; p < 7u; p++) {
            SautiAacScalableState a_on, a_lag, a_off, b_on, b_lag, b_off;
            SautiAacScalableConfig ca = mono_cfg(), cb = mono_cfg();
            float ao[960], al[960], af[960], bo[960], bl[960], bf[960];
            ca.frame960 = 1;
            cb.frame960 = 1;
            ca.rate_index = pair[p][0];
            cb.rate_index = pair[p][1];
            assert(sauti_aac_scalable_init(&a_on, 1, pair[p][0], 0));
            assert(sauti_aac_scalable_init(&a_lag, 1, pair[p][0], 0));
            assert(sauti_aac_scalable_init(&a_off, 1, pair[p][0], 0));
            assert(sauti_aac_scalable_init(&b_on, 1, pair[p][1], 0));
            assert(sauti_aac_scalable_init(&b_lag, 1, pair[p][1], 0));
            assert(sauti_aac_scalable_init(&b_off, 1, pair[p][1], 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&a_on, pred.bytes, nbytes(&pred), &ca, ao, &why) == 1);
                assert(sauti_aac_scalable_decode(&b_on, pred.bytes, nbytes(&pred), &cb, bo, &why) == 1);
                assert(sauti_aac_scalable_decode(&a_lag, slow.bytes, nbytes(&slow), &ca, al, &why) == 1);
                assert(sauti_aac_scalable_decode(&b_lag, slow.bytes, nbytes(&slow), &cb, bl, &why) == 1);
                assert(sauti_aac_scalable_decode(&a_off, plain.bytes, nbytes(&plain), &ca, af, &why) == 1);
                assert(sauti_aac_scalable_decode(&b_off, plain.bytes, nbytes(&plain), &cb, bf, &why) == 1);
                assert(memcmp(ao, bo, sizeof ao) == 0);
                assert(memcmp(al, bl, sizeof ao) == 0);
                assert(memcmp(af, bf, sizeof ao) == 0);
            }
        }
    }
    {
        SautiAacScalableState m0, m0lag, m2, m2lag, off0, off2, mono, monol;
        SautiAacScalableConfig pair = mono_cfg(), one = mono_cfg();
        Bits s0 = {0}, s0lag = {0}, s2 = {0}, s2lag = {0}, q0 = {0}, q2 = {0}, mon = {0}, monl = {0};
        float a[1920], al[1920], b[1920], bl[1920], p0[1920], p2[1920], mo[960], ml[960];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        one.frame960 = 1;
        one.rate_index = 8;
        window_bits(&s0, 0, 12, 0);
        put(&s0, 2, 0);
        head_tns_ltp_band(&s0, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s0, 31, 1, 960, 0, 12, 11);
        upper_body(&s0, 0, 11, 3, 100);
        upper_body(&s0, 0, 11, 3, 70);
        window_bits(&s0lag, 0, 12, 0);
        put(&s0lag, 2, 0);
        head_tns_ltp_band(&s0lag, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s0lag, 31, 1, 256, 3, 12, 11);
        upper_body(&s0lag, 0, 11, 3, 100);
        upper_body(&s0lag, 0, 11, 3, 70);
        window_bits(&s2, 0, 12, 0);
        put(&s2, 2, 2);
        head_tns_ltp_band(&s2, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s2, 31, 1, 960, 0, 12, 11);
        upper_body(&s2, 0, 11, 3, 100);
        upper_body(&s2, 0, 11, 3, 70);
        window_bits(&s2lag, 0, 12, 0);
        put(&s2lag, 2, 2);
        head_tns_ltp_band(&s2lag, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s2lag, 31, 1, 256, 3, 12, 11);
        upper_body(&s2lag, 0, 11, 3, 100);
        upper_body(&s2lag, 0, 11, 3, 70);
        window_bits(&q0, 0, 12, 0);
        put(&q0, 2, 0);
        head_tns(&q0, 1, 31, 2);
        head_tns(&q0, 1, 31, 1);
        upper_body(&q0, 0, 11, 3, 100);
        upper_body(&q0, 0, 11, 3, 70);
        window_bits(&q2, 0, 12, 0);
        put(&q2, 2, 2);
        head_tns(&q2, 1, 31, 2);
        head_tns(&q2, 1, 31, 1);
        upper_body(&q2, 0, 11, 3, 100);
        upper_body(&q2, 0, 11, 3, 70);
        window_bits(&mon, 0, 12, 0);
        head_tns_ltp_band(&mon, 31, 2, 960, 0, 12, 11);
        upper_body(&mon, 0, 11, 3, 100);
        window_bits(&monl, 0, 12, 0);
        head_tns_ltp_band(&monl, 31, 2, 256, 3, 12, 11);
        upper_body(&monl, 0, 11, 3, 100);
        assert(sauti_aac_scalable_init(&m0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&m0lag, 2, 8, 0));
        assert(sauti_aac_scalable_init(&m2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&m2lag, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 8, 0));
        assert(sauti_aac_scalable_init(&monol, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&m0, s0.bytes, nbytes(&s0), &pair, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&m0lag, s0lag.bytes, nbytes(&s0lag), &pair, al, &why) == 1);
            assert(sauti_aac_scalable_decode(&m2, s2.bytes, nbytes(&s2), &pair, b, &why) == 1);
            assert(sauti_aac_scalable_decode(&m2lag, s2lag.bytes, nbytes(&s2lag), &pair, bl, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, q0.bytes, nbytes(&q0), &pair, p0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, q2.bytes, nbytes(&q2), &pair, p2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mo, &why) == 1);
            assert(sauti_aac_scalable_decode(&monol, monl.bytes, nbytes(&monl), &one, ml, &why) == 1);
            assert(memcmp(a, mo, 960u * sizeof(float)) == 0);
            assert(memcmp(al, ml, 960u * sizeof(float)) == 0);
            assert(memcmp(a, a + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(b, b + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(a, b, sizeof a) != 0);
            assert(memcmp(al, bl, sizeof a) != 0);
            assert(memcmp(b, mo, 960u * sizeof(float)) != 0);
            assert(memcmp(bl, ml, 960u * sizeof(float)) != 0);
            if (frame == 0u) {
                assert(memcmp(a, p0, sizeof a) == 0);
                assert(memcmp(al, p0, sizeof a) == 0);
                assert(memcmp(b, p2, sizeof a) == 0);
                assert(memcmp(bl, p2, sizeof a) == 0);
            } else {
                assert(memcmp(a, p0, sizeof a) != 0);
                assert(memcmp(al, p0, sizeof a) != 0);
                assert(memcmp(b, p2, sizeof a) != 0);
                assert(memcmp(bl, p2, sizeof a) != 0);
                assert(memcmp(a, al, sizeof a) != 0);
                assert(memcmp(b, bl, sizeof a) != 0);
            }
            assert(any_nonzero(a, 1920));
        }
    }
    {
        static const unsigned alias[] = {9u, 10u};
        Bits s0 = {0}, s0lag = {0}, s2 = {0}, s2lag = {0};
        window_bits(&s0, 0, 12, 0);
        put(&s0, 2, 0);
        head_tns_ltp_band(&s0, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s0, 31, 1, 960, 0, 12, 11);
        upper_body(&s0, 0, 11, 3, 100);
        upper_body(&s0, 0, 11, 3, 70);
        window_bits(&s0lag, 0, 12, 0);
        put(&s0lag, 2, 0);
        head_tns_ltp_band(&s0lag, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s0lag, 31, 1, 256, 3, 12, 11);
        upper_body(&s0lag, 0, 11, 3, 100);
        upper_body(&s0lag, 0, 11, 3, 70);
        window_bits(&s2, 0, 12, 0);
        put(&s2, 2, 2);
        head_tns_ltp_band(&s2, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s2, 31, 1, 960, 0, 12, 11);
        upper_body(&s2, 0, 11, 3, 100);
        upper_body(&s2, 0, 11, 3, 70);
        window_bits(&s2lag, 0, 12, 0);
        put(&s2lag, 2, 2);
        head_tns_ltp_band(&s2lag, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s2lag, 31, 1, 256, 3, 12, 11);
        upper_body(&s2lag, 0, 11, 3, 100);
        upper_body(&s2lag, 0, 11, 3, 70);
        for (unsigned k = 0; k < 2u; k++) {
            SautiAacScalableState h0, h0l, h2, h2l, a0, a0l, a2, a2l;
            SautiAacScalableConfig home = mono_cfg(), alt = mono_cfg();
            float ha[1920], hal[1920], hb[1920], hbl[1920];
            float aa[1920], aal[1920], ab[1920], abl[1920];
            home.channels = 2;
            home.frame960 = 1;
            home.rate_index = 8;
            alt.channels = 2;
            alt.frame960 = 1;
            alt.rate_index = alias[k];
            assert(sauti_aac_scalable_init(&h0, 2, 8, 0));
            assert(sauti_aac_scalable_init(&h0l, 2, 8, 0));
            assert(sauti_aac_scalable_init(&h2, 2, 8, 0));
            assert(sauti_aac_scalable_init(&h2l, 2, 8, 0));
            assert(sauti_aac_scalable_init(&a0, 2, alias[k], 0));
            assert(sauti_aac_scalable_init(&a0l, 2, alias[k], 0));
            assert(sauti_aac_scalable_init(&a2, 2, alias[k], 0));
            assert(sauti_aac_scalable_init(&a2l, 2, alias[k], 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode(&h0, s0.bytes, nbytes(&s0), &home, ha, &why) == 1);
                assert(sauti_aac_scalable_decode(&a0, s0.bytes, nbytes(&s0), &alt, aa, &why) == 1);
                assert(sauti_aac_scalable_decode(&h0l, s0lag.bytes, nbytes(&s0lag), &home, hal, &why) == 1);
                assert(sauti_aac_scalable_decode(&a0l, s0lag.bytes, nbytes(&s0lag), &alt, aal, &why) == 1);
                assert(sauti_aac_scalable_decode(&h2, s2.bytes, nbytes(&s2), &home, hb, &why) == 1);
                assert(sauti_aac_scalable_decode(&a2, s2.bytes, nbytes(&s2), &alt, ab, &why) == 1);
                assert(sauti_aac_scalable_decode(&h2l, s2lag.bytes, nbytes(&s2lag), &home, hbl, &why) == 1);
                assert(sauti_aac_scalable_decode(&a2l, s2lag.bytes, nbytes(&s2lag), &alt, abl, &why) == 1);
                assert(memcmp(ha, aa, sizeof ha) == 0);
                assert(memcmp(hal, aal, sizeof ha) == 0);
                assert(memcmp(hb, ab, sizeof ha) == 0);
                assert(memcmp(hbl, abl, sizeof ha) == 0);
            }
        }
    }
    {
        SautiAacScalableState m0, m0l, m2, m2l, off0, off2, mono, monol, e12, e12l, f12, f12l, home, homel;
        SautiAacScalableConfig pair = mono_cfg(), one = mono_cfg(), r12 = mono_cfg(), r8 = mono_cfg();
        Bits s0 = {0}, s0l = {0}, s2 = {0}, s2l = {0}, q0 = {0}, q2 = {0}, mon = {0}, monl = {0};
        float a[1920], al[1920], b[1920], bl[1920], p0[1920], p2[1920], mo[960], ml[960];
        float c[1920], cl[1920], d[1920], dl[1920], h[1920], hl[1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        one.frame960 = 1;
        one.rate_index = 11;
        r12.channels = 2;
        r12.frame960 = 1;
        r12.rate_index = 12;
        r8.channels = 2;
        r8.frame960 = 1;
        r8.rate_index = 8;
        window_bits(&s0, 0, 12, 0);
        put(&s0, 2, 0);
        head_tns_ltp_band(&s0, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s0, 31, 1, 960, 0, 12, 11);
        upper_body(&s0, 0, 11, 3, 100);
        upper_body(&s0, 0, 11, 3, 70);
        window_bits(&s0l, 0, 12, 0);
        put(&s0l, 2, 0);
        head_tns_ltp_band(&s0l, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s0l, 31, 1, 256, 3, 12, 11);
        upper_body(&s0l, 0, 11, 3, 100);
        upper_body(&s0l, 0, 11, 3, 70);
        window_bits(&s2, 0, 12, 0);
        put(&s2, 2, 2);
        head_tns_ltp_band(&s2, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s2, 31, 1, 960, 0, 12, 11);
        upper_body(&s2, 0, 11, 3, 100);
        upper_body(&s2, 0, 11, 3, 70);
        window_bits(&s2l, 0, 12, 0);
        put(&s2l, 2, 2);
        head_tns_ltp_band(&s2l, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s2l, 31, 1, 256, 3, 12, 11);
        upper_body(&s2l, 0, 11, 3, 100);
        upper_body(&s2l, 0, 11, 3, 70);
        window_bits(&q0, 0, 12, 0);
        put(&q0, 2, 0);
        head_tns(&q0, 1, 31, 2);
        head_tns(&q0, 1, 31, 1);
        upper_body(&q0, 0, 11, 3, 100);
        upper_body(&q0, 0, 11, 3, 70);
        window_bits(&q2, 0, 12, 0);
        put(&q2, 2, 2);
        head_tns(&q2, 1, 31, 2);
        head_tns(&q2, 1, 31, 1);
        upper_body(&q2, 0, 11, 3, 100);
        upper_body(&q2, 0, 11, 3, 70);
        window_bits(&mon, 0, 12, 0);
        head_tns_ltp_band(&mon, 31, 2, 960, 0, 12, 11);
        upper_body(&mon, 0, 11, 3, 100);
        window_bits(&monl, 0, 12, 0);
        head_tns_ltp_band(&monl, 31, 2, 256, 3, 12, 11);
        upper_body(&monl, 0, 11, 3, 100);
        assert(sauti_aac_scalable_init(&m0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&m0l, 2, 11, 0));
        assert(sauti_aac_scalable_init(&m2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&m2l, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off0, 2, 11, 0));
        assert(sauti_aac_scalable_init(&off2, 2, 11, 0));
        assert(sauti_aac_scalable_init(&mono, 1, 11, 0));
        assert(sauti_aac_scalable_init(&monol, 1, 11, 0));
        assert(sauti_aac_scalable_init(&e12, 2, 12, 0));
        assert(sauti_aac_scalable_init(&e12l, 2, 12, 0));
        assert(sauti_aac_scalable_init(&f12, 2, 12, 0));
        assert(sauti_aac_scalable_init(&f12l, 2, 12, 0));
        assert(sauti_aac_scalable_init(&home, 2, 8, 0));
        assert(sauti_aac_scalable_init(&homel, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&m0, s0.bytes, nbytes(&s0), &pair, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&m0l, s0l.bytes, nbytes(&s0l), &pair, al, &why) == 1);
            assert(sauti_aac_scalable_decode(&m2, s2.bytes, nbytes(&s2), &pair, b, &why) == 1);
            assert(sauti_aac_scalable_decode(&m2l, s2l.bytes, nbytes(&s2l), &pair, bl, &why) == 1);
            assert(sauti_aac_scalable_decode(&off0, q0.bytes, nbytes(&q0), &pair, p0, &why) == 1);
            assert(sauti_aac_scalable_decode(&off2, q2.bytes, nbytes(&q2), &pair, p2, &why) == 1);
            assert(sauti_aac_scalable_decode(&mono, mon.bytes, nbytes(&mon), &one, mo, &why) == 1);
            assert(sauti_aac_scalable_decode(&monol, monl.bytes, nbytes(&monl), &one, ml, &why) == 1);
            assert(sauti_aac_scalable_decode(&e12, s0.bytes, nbytes(&s0), &r12, c, &why) == 1);
            assert(sauti_aac_scalable_decode(&e12l, s0l.bytes, nbytes(&s0l), &r12, cl, &why) == 1);
            assert(sauti_aac_scalable_decode(&f12, s2.bytes, nbytes(&s2), &r12, d, &why) == 1);
            assert(sauti_aac_scalable_decode(&f12l, s2l.bytes, nbytes(&s2l), &r12, dl, &why) == 1);
            assert(sauti_aac_scalable_decode(&home, s0.bytes, nbytes(&s0), &r8, h, &why) == 1);
            assert(sauti_aac_scalable_decode(&homel, s2.bytes, nbytes(&s2), &r8, hl, &why) == 1);
            assert(memcmp(a, mo, 960u * sizeof(float)) == 0);
            assert(memcmp(al, ml, 960u * sizeof(float)) == 0);
            assert(memcmp(a, c, sizeof a) == 0);
            assert(memcmp(al, cl, sizeof a) == 0);
            assert(memcmp(b, d, sizeof a) == 0);
            assert(memcmp(bl, dl, sizeof a) == 0);
            assert(memcmp(a, h, sizeof a) != 0);
            assert(memcmp(b, hl, sizeof a) != 0);
            assert(memcmp(a, a + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(b, b + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(a, b, sizeof a) != 0);
            assert(memcmp(b, mo, 960u * sizeof(float)) != 0);
            if (frame == 0u) {
                assert(memcmp(a, p0, sizeof a) == 0);
                assert(memcmp(al, p0, sizeof a) == 0);
                assert(memcmp(b, p2, sizeof a) == 0);
                assert(memcmp(bl, p2, sizeof a) == 0);
            } else {
                assert(memcmp(a, p0, sizeof a) != 0);
                assert(memcmp(al, p0, sizeof a) != 0);
                assert(memcmp(b, p2, sizeof a) != 0);
                assert(memcmp(bl, p2, sizeof a) != 0);
                assert(memcmp(a, al, sizeof a) != 0);
                assert(memcmp(b, bl, sizeof a) != 0);
            }
        }
    }
    {
        SautiAacScalableState w0, w0l, w2, w2l, o0, o2, b0, b0l, b2, b2l, s0, s2;
        SautiAacScalableConfig wide = mono_cfg(), narrow = mono_cfg();
        Bits au0 = {0}, au0l = {0}, au2 = {0}, au2l = {0}, q0 = {0}, q2 = {0};
        Bits n0 = {0}, n0l = {0}, n2 = {0}, n2l = {0}, g0 = {0}, g2 = {0};
        float a[2048], al[2048], c[2048], cl[2048], p0[2048], p2[2048];
        float e[2048], el[2048], f[2048], fl[2048], n960[1920], m960[1920];
        wide.channels = 2;
        wide.rate_index = 8;
        narrow.channels = 2;
        narrow.frame960 = 1;
        narrow.rate_index = 8;
        window_bits(&au0, 0, 12, 0);
        put(&au0, 2, 0);
        head_tns_ltp_band(&au0, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&au0, 31, 1, 960, 0, 12, 11);
        upper_body(&au0, 0, 11, 3, 100);
        upper_body(&au0, 0, 11, 3, 70);
        window_bits(&au0l, 0, 12, 0);
        put(&au0l, 2, 0);
        head_tns_ltp_band(&au0l, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&au0l, 31, 1, 256, 3, 12, 11);
        upper_body(&au0l, 0, 11, 3, 100);
        upper_body(&au0l, 0, 11, 3, 70);
        window_bits(&au2, 0, 12, 0);
        put(&au2, 2, 2);
        head_tns_ltp_band(&au2, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&au2, 31, 1, 960, 0, 12, 11);
        upper_body(&au2, 0, 11, 3, 100);
        upper_body(&au2, 0, 11, 3, 70);
        window_bits(&au2l, 0, 12, 0);
        put(&au2l, 2, 2);
        head_tns_ltp_band(&au2l, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&au2l, 31, 1, 256, 3, 12, 11);
        upper_body(&au2l, 0, 11, 3, 100);
        upper_body(&au2l, 0, 11, 3, 70);
        window_bits(&q0, 0, 12, 0);
        put(&q0, 2, 0);
        head_tns(&q0, 1, 31, 2);
        head_tns(&q0, 1, 31, 1);
        upper_body(&q0, 0, 11, 3, 100);
        upper_body(&q0, 0, 11, 3, 70);
        window_bits(&q2, 0, 12, 0);
        put(&q2, 2, 2);
        head_tns(&q2, 1, 31, 2);
        head_tns(&q2, 1, 31, 1);
        upper_body(&q2, 0, 11, 3, 100);
        upper_body(&q2, 0, 11, 3, 70);
        window_bits(&n0, 0, 12, 0);
        put(&n0, 2, 0);
        head_ltp_band(&n0, 960, 0, 12, 11);
        head_ltp_band(&n0, 960, 0, 12, 11);
        upper_body(&n0, 0, 11, 3, 100);
        upper_body(&n0, 0, 11, 3, 70);
        window_bits(&n0l, 0, 12, 0);
        put(&n0l, 2, 0);
        head_ltp_band(&n0l, 256, 3, 12, 11);
        head_ltp_band(&n0l, 256, 3, 12, 11);
        upper_body(&n0l, 0, 11, 3, 100);
        upper_body(&n0l, 0, 11, 3, 70);
        window_bits(&n2, 0, 12, 0);
        put(&n2, 2, 2);
        head_ltp_band(&n2, 960, 0, 12, 11);
        head_ltp_band(&n2, 960, 0, 12, 11);
        upper_body(&n2, 0, 11, 3, 100);
        upper_body(&n2, 0, 11, 3, 70);
        window_bits(&n2l, 0, 12, 0);
        put(&n2l, 2, 2);
        head_ltp_band(&n2l, 256, 3, 12, 11);
        head_ltp_band(&n2l, 256, 3, 12, 11);
        upper_body(&n2l, 0, 11, 3, 100);
        upper_body(&n2l, 0, 11, 3, 70);
        window_bits(&g0, 0, 12, 0);
        put(&g0, 2, 0);
        head_tns_ltp_band(&g0, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&g0, 31, 1, 960, 0, 12, 11);
        upper_body(&g0, 0, 11, 3, 100);
        upper_body(&g0, 0, 11, 3, 70);
        window_bits(&g2, 0, 12, 0);
        put(&g2, 2, 2);
        head_tns_ltp_band(&g2, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&g2, 31, 1, 960, 0, 12, 11);
        upper_body(&g2, 0, 11, 3, 100);
        upper_body(&g2, 0, 11, 3, 70);
        assert(sauti_aac_scalable_init(&w0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&w0l, 2, 8, 0));
        assert(sauti_aac_scalable_init(&w2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&w2l, 2, 8, 0));
        assert(sauti_aac_scalable_init(&o0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&o2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&b0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&b0l, 2, 8, 0));
        assert(sauti_aac_scalable_init(&b2, 2, 8, 0));
        assert(sauti_aac_scalable_init(&b2l, 2, 8, 0));
        assert(sauti_aac_scalable_init(&s0, 2, 8, 0));
        assert(sauti_aac_scalable_init(&s2, 2, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode(&w0, au0.bytes, nbytes(&au0), &wide, a, &why) == 1);
            assert(sauti_aac_scalable_decode(&w0l, au0l.bytes, nbytes(&au0l), &wide, al, &why) == 1);
            assert(sauti_aac_scalable_decode(&w2, au2.bytes, nbytes(&au2), &wide, c, &why) == 1);
            assert(sauti_aac_scalable_decode(&w2l, au2l.bytes, nbytes(&au2l), &wide, cl, &why) == 1);
            assert(sauti_aac_scalable_decode(&o0, q0.bytes, nbytes(&q0), &wide, p0, &why) == 1);
            assert(sauti_aac_scalable_decode(&o2, q2.bytes, nbytes(&q2), &wide, p2, &why) == 1);
            assert(sauti_aac_scalable_decode(&b0, n0.bytes, nbytes(&n0), &wide, e, &why) == 1);
            assert(sauti_aac_scalable_decode(&b0l, n0l.bytes, nbytes(&n0l), &wide, el, &why) == 1);
            assert(sauti_aac_scalable_decode(&b2, n2.bytes, nbytes(&n2), &wide, f, &why) == 1);
            assert(sauti_aac_scalable_decode(&b2l, n2l.bytes, nbytes(&n2l), &wide, fl, &why) == 1);
            assert(sauti_aac_scalable_decode(&s0, g0.bytes, nbytes(&g0), &narrow, n960, &why) == 1);
            assert(sauti_aac_scalable_decode(&s2, g2.bytes, nbytes(&g2), &narrow, m960, &why) == 1);
            assert(memcmp(a, e, sizeof a) == 0);
            assert(memcmp(al, el, sizeof a) == 0);
            assert(memcmp(c, f, sizeof a) == 0);
            assert(memcmp(cl, fl, sizeof a) == 0);
            assert(memcmp(a, n960, 960u * sizeof(float)) != 0);
            assert(memcmp(a + 1024, n960 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(c, m960, 960u * sizeof(float)) != 0);
            assert(memcmp(c + 1024, m960 + 960, 960u * sizeof(float)) != 0);
            assert(memcmp(a, a + 1024, 1024u * sizeof(float)) != 0);
            assert(memcmp(c, c + 1024, 1024u * sizeof(float)) != 0);
            assert(memcmp(a, c, sizeof a) != 0);
            if (frame == 0u) {
                assert(memcmp(a, p0, sizeof a) == 0);
                assert(memcmp(al, p0, sizeof a) == 0);
                assert(memcmp(c, p2, sizeof a) == 0);
                assert(memcmp(cl, p2, sizeof a) == 0);
            } else {
                assert(memcmp(a, p0, sizeof a) != 0);
                assert(memcmp(al, p0, sizeof a) != 0);
                assert(memcmp(c, p2, sizeof a) != 0);
                assert(memcmp(cl, p2, sizeof a) != 0);
                assert(memcmp(a, al, sizeof a) != 0);
                assert(memcmp(c, cl, sizeof a) != 0);
            }
        }
    }
    {
        SautiAacScalableState reject;
        float junk[1920];
        Bits s0 = {0}, s2 = {0}, s0l = {0}, s2l = {0};
        window_bits(&s0, 0, 12, 0);
        put(&s0, 2, 0);
        head_tns_ltp_band(&s0, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s0, 31, 1, 960, 0, 12, 11);
        upper_body(&s0, 0, 11, 3, 100);
        upper_body(&s0, 0, 11, 3, 70);
        window_bits(&s0l, 0, 12, 0);
        put(&s0l, 2, 0);
        head_tns_ltp_band(&s0l, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s0l, 31, 1, 256, 3, 12, 11);
        upper_body(&s0l, 0, 11, 3, 100);
        upper_body(&s0l, 0, 11, 3, 70);
        window_bits(&s2, 0, 12, 0);
        put(&s2, 2, 2);
        head_tns_ltp_band(&s2, 31, 2, 960, 0, 12, 11);
        head_tns_ltp_band(&s2, 31, 1, 960, 0, 12, 11);
        upper_body(&s2, 0, 11, 3, 100);
        upper_body(&s2, 0, 11, 3, 70);
        window_bits(&s2l, 0, 12, 0);
        put(&s2l, 2, 2);
        head_tns_ltp_band(&s2l, 31, 2, 256, 3, 12, 11);
        head_tns_ltp_band(&s2l, 31, 1, 256, 3, 12, 11);
        upper_body(&s2l, 0, 11, 3, 100);
        upper_body(&s2l, 0, 11, 3, 70);
        for (unsigned rate = 0; rate < 8u; rate++) {
            SautiAacScalableConfig bad = mono_cfg();
            bad.channels = 2;
            bad.frame960 = 1;
            bad.rate_index = rate;
            assert(sauti_aac_scalable_init(&reject, 2, rate, 0));
            assert(sauti_aac_scalable_decode(&reject, s0.bytes, nbytes(&s0), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, rate, 0));
            assert(sauti_aac_scalable_decode(&reject, s0l.bytes, nbytes(&s0l), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, rate, 0));
            assert(sauti_aac_scalable_decode(&reject, s2.bytes, nbytes(&s2), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
            assert(sauti_aac_scalable_init(&reject, 2, rate, 0));
            assert(sauti_aac_scalable_decode(&reject, s2l.bytes, nbytes(&s2l), &bad, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
}
/* LTP dlugiego okna na stosie dwoch warstw ramki 960 przy 16 kHz.
 * Pierwsze pasmo to linie 0..8, dwie czworki, max_sfb 1, jedna flaga.
 * Rozszerzenie nie niesie ltp_data. Predykcja zostaje na warstwie 0.
 * Pierwsza ramka jest bitowo rowna stosowi bez LTP. Druga sie rozjezdza. */
static void frame_960_ltp16_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 8;
    wide.rate_index = 8;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 1, 0);
        head_ltp(&base, 960, 0);
        scalable_body(&base, 0, 2, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 2, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 2, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 2, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 2, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 2, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 2, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            head_ltp(&base, 960, 0);
            head_ltp(&base, 960, 0);
            scalable_body(&base, 0, 2, 100);
            scalable_body(&base, 0, 2, 70);
            window_bits(&plain, 0, 1, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 0, 2, 100);
            scalable_body(&plain, 0, 2, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 2, 80);
            scalable_body(&ext, 0, 2, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 2, 80);
            scalable_body(&alone, 0, 2, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 2, 80);
            upper_body(&raised, 0, 1, 2, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 2, 80);
            upper_body(&raised_main, 0, 1, 2, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
        }
    }
}
/* LTP dlugiego okna na stosie dwoch warstw ramki 960 przy 8 kHz.
 * Pierwsze pasmo to linie 0..12, trzy czworki, max_sfb 1, jedna flaga.
 * Drugie pasmo to linie 12..24. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0.
 * Pierwsza ramka jest bitowo rowna stosowi bez LTP. Druga sie rozjezdza. */
static void frame_960_ltp8_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    float mono_ref[2][960];
    cfg.frame960 = 1;
    cfg.rate_index = 11;
    wide.rate_index = 11;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 1, 0);
        head_ltp(&base, 960, 0);
        scalable_body(&base, 0, 3, 100);
        window_bits(&lag, 0, 1, 0);
        head_ltp(&lag, 256, 3);
        scalable_body(&lag, 0, 3, 100);
        window_bits(&plain, 0, 1, 0);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 0, 3, 100);
        put(&ext, 6, 1);
        scalable_body(&ext, 0, 3, 70);
        window_bits(&alone, 0, 1, 0);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 0, 3, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 2);
        upper_body(&raised, 0, 1, 3, 70);
        window_bits(&raised_main, 0, 2, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 1, 3, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            memcpy(mono_ref[frame], got, sizeof got);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 1, 0);
            put(&base, 2, mask);
            head_ltp(&base, 960, 0);
            head_ltp(&base, 960, 0);
            scalable_body(&base, 0, 3, 100);
            scalable_body(&base, 0, 3, 70);
            window_bits(&plain, 0, 1, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 0, 3, 100);
            scalable_body(&plain, 0, 3, 70);
            put(&ext, 6, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 0, 3, 80);
            scalable_body(&ext, 0, 3, 60);
            window_bits(&alone, 0, 1, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 0, 3, 80);
            scalable_body(&alone, 0, 3, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                if (mask == 0u)
                    assert(memcmp(got, mono_ref[frame], 960u * sizeof(float)) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask != 2u) continue;
            put(&raised, 6, 2);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 1, 3, 80);
            upper_body(&raised, 0, 1, 3, 60);
            window_bits(&raised_main, 0, 2, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 1, 3, 80);
            upper_body(&raised_main, 0, 1, 3, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
            }
        }
    }
}
/* TNS razem z dlugim LTP na stosie dwoch warstw ramki 960 przy 16 kHz.
 * Sfb 11 to linie 88..100, trzy czworki, max_sfb 12, filtr dlugosci 31.
 * Jedna flaga na sfb 11. Rozszerzenie nie niesie tns_data ani ltp_data.
 * Pierwsza ramka jest bitowo rowna stosowi z samym TNS. Druga sie rozjezdza.
 * Ramka 1024 nie ma linii w filtrze i zostaje przy stosie bez TNS. */
static void frame_960_ltp16_tns_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    float mono_ref[2][960];
    cfg.frame960 = 1;
    cfg.rate_index = 8;
    wide.rate_index = 8;
    {
        Bits base = {0}, lag = {0}, plain = {0}, bare = {0}, bare_lag = {0};
        Bits ext = {0}, alone = {0}, drop = {0}, off = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        float wide_pcm[1024], other_pcm[960], bare_pcm[1024], off_pcm[1024];
        window_bits(&base, 0, 12, 0);
        head_tns_ltp_band(&base, 31, 2, 960, 0, 12, 11);
        upper_body(&base, 0, 11, 3, 100);
        window_bits(&lag, 0, 12, 0);
        head_tns_ltp_band(&lag, 31, 2, 256, 3, 12, 11);
        upper_body(&lag, 0, 11, 3, 100);
        window_bits(&plain, 0, 12, 0);
        head_tns(&plain, 1, 31, 2);
        upper_body(&plain, 0, 11, 3, 100);
        window_bits(&bare, 0, 12, 0);
        head_ltp_band(&bare, 960, 0, 12, 11);
        upper_body(&bare, 0, 11, 3, 100);
        window_bits(&bare_lag, 0, 12, 0);
        head_ltp_band(&bare_lag, 256, 3, 12, 11);
        upper_body(&bare_lag, 0, 11, 3, 100);
        put(&ext, 6, 12);
        upper_body(&ext, 0, 11, 3, 70);
        window_bits(&alone, 0, 12, 0);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 0, 11, 3, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        window_bits(&off, 0, 12, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 11, 3, 100);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {plain.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&plain), len[1]};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            memcpy(mono_ref[frame], got, sizeof got);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(!near_pcm(got, sum, 960));
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = bare.bytes;
        len[0] = nbytes(&bare);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        /* max_sfb 0 gasi filtr. Pierwsza ramka zostaje przy warstwie bez TNS i bez LTP. */
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&plain_st, off.bytes, nbytes(&off), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
        }
        {
            const uint8_t *wau[2] = {base.bytes, ext.bytes};
            const uint8_t *bau[2] = {bare.bytes, ext.bytes};
            const uint8_t *oau[2] = {plain.bytes, ext.bytes};
            size_t wlen[2] = {nbytes(&base), nbytes(&ext)};
            size_t blen[2] = {nbytes(&bare), nbytes(&ext)};
            size_t olen[2] = {nbytes(&plain), nbytes(&ext)};
            assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, wau, wlen, 2, &wide, wide_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, bau, blen, 2, &wide, bare_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&plain_st, oau, olen, 2, &wide, off_pcm, &why) == 1);
                assert(memcmp(wide_pcm, bare_pcm, sizeof wide_pcm) == 0);
                if (frame == 0u) assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) == 0);
                else assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) != 0);
            }
        }
        {
            const uint8_t *lau[2] = {lag.bytes, ext.bytes};
            const uint8_t *bau[2] = {bare_lag.bytes, ext.bytes};
            const uint8_t *rau[2] = {base.bytes, ext.bytes};
            size_t llen[2] = {nbytes(&lag), nbytes(&ext)};
            size_t blen[2] = {nbytes(&bare_lag), nbytes(&ext)};
            size_t rlen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, lau, llen, 2, &wide, wide_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, bau, blen, 2, &wide, bare_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&plain_st, rau, rlen, 2, &wide, off_pcm, &why) == 1);
                assert(memcmp(wide_pcm, bare_pcm, sizeof wide_pcm) == 0);
                if (frame == 0u) assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) == 0);
                else assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) != 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig wide_pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        wide_pair.channels = 2;
        wide_pair.rate_index = 8;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, bare = {0}, ext = {0}, alone = {0}, drop = {0}, off = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float wide_pcm[2048], bare_pcm[2048];
            window_bits(&base, 0, 12, 0);
            put(&base, 2, mask);
            head_tns_ltp_band(&base, 31, 2, 960, 0, 12, 11);
            head_tns_ltp_band(&base, 31, 1, 960, 0, 12, 11);
            upper_body(&base, 0, 11, 3, 100);
            upper_body(&base, 0, 11, 3, 70);
            window_bits(&plain, 0, 12, 0);
            put(&plain, 2, mask);
            head_tns(&plain, 1, 31, 2);
            head_tns(&plain, 1, 31, 1);
            upper_body(&plain, 0, 11, 3, 100);
            upper_body(&plain, 0, 11, 3, 70);
            window_bits(&bare, 0, 12, 0);
            put(&bare, 2, mask);
            head_ltp_band(&bare, 960, 0, 12, 11);
            head_ltp_band(&bare, 960, 0, 12, 11);
            upper_body(&bare, 0, 11, 3, 100);
            upper_body(&bare, 0, 11, 3, 70);
            put(&ext, 6, 12);
            put(&ext, 2, mask);
            upper_body(&ext, 0, 11, 3, 80);
            upper_body(&ext, 0, 11, 3, 60);
            window_bits(&alone, 0, 12, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 0, 11, 3, 80);
            upper_body(&alone, 0, 11, 3, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            window_bits(&off, 0, 12, 0);
            put(&off, 2, mask);
            scalable_channel_head(&off, 0);
            scalable_channel_head(&off, 0);
            upper_body(&off, 0, 11, 3, 100);
            upper_body(&off, 0, 11, 3, 70);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2] = {plain.bytes, ext.bytes};
                size_t plen[2] = {nbytes(&plain), len[1]};
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(!near_pcm(got, sum, 1920));
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                if (mask == 0u)
                    assert(memcmp(got, mono_ref[frame], 960u * sizeof(float)) != 0);
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[0] = bare.bytes;
            len[0] = nbytes(&bare);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&other, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2] = {base.bytes, ext.bytes};
                size_t plen[2] = {nbytes(&base), nbytes(&ext)};
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                assert(memcmp(got, plain_pcm, sizeof got) != 0);
            }
            {
                const uint8_t *wau[2] = {base.bytes, ext.bytes};
                const uint8_t *bau[2] = {bare.bytes, ext.bytes};
                size_t wlen[2] = {nbytes(&base), nbytes(&ext)};
                size_t blen[2] = {nbytes(&bare), nbytes(&ext)};
                assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, wau, wlen, 2, &wide_pair, wide_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, bau, blen, 2, &wide_pair, bare_pcm, &why) == 1);
                    assert(memcmp(wide_pcm, bare_pcm, sizeof wide_pcm) == 0);
                    assert(memcmp(wide_pcm, got, 960u * sizeof(float)) != 0);
                }
            }
            /* max_sfb 0 gasi filtr. Pierwsza ramka zostaje przy warstwie bez TNS i bez LTP. */
            au[0] = base.bytes;
            au[1] = drop.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&plain_st, off.bytes, nbytes(&off), &pair, plain_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            }
        }
    }
}
/* TNS i dlugie LTP na stosie dwoch warstw przy 8 kHz, sfb 11.
 * Linie 132..144. Filtr dlugosci 31 obejmuje pasma 9..11
 * na ramce 960 i na ramce 1024. */
static void frame_960_ltp8_tns_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    float mono_ref[2][960];
    cfg.frame960 = 1;
    cfg.rate_index = 11;
    wide.rate_index = 11;
    {
        Bits base = {0}, lag = {0}, plain = {0}, bare = {0}, bare_lag = {0};
        Bits ext = {0}, alone = {0}, drop = {0}, off = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960];
        float wide_pcm[1024], other_pcm[960], bare_pcm[1024], off_pcm[1024];
        window_bits(&base, 0, 12, 0);
        head_tns_ltp_band(&base, 31, 2, 960, 0, 12, 11);
        upper_body(&base, 0, 11, 3, 100);
        window_bits(&lag, 0, 12, 0);
        head_tns_ltp_band(&lag, 31, 2, 256, 3, 12, 11);
        upper_body(&lag, 0, 11, 3, 100);
        window_bits(&plain, 0, 12, 0);
        head_tns(&plain, 1, 31, 2);
        upper_body(&plain, 0, 11, 3, 100);
        window_bits(&bare, 0, 12, 0);
        head_ltp_band(&bare, 960, 0, 12, 11);
        upper_body(&bare, 0, 11, 3, 100);
        window_bits(&bare_lag, 0, 12, 0);
        head_ltp_band(&bare_lag, 256, 3, 12, 11);
        upper_body(&bare_lag, 0, 11, 3, 100);
        put(&ext, 6, 12);
        upper_body(&ext, 0, 11, 3, 70);
        window_bits(&alone, 0, 12, 0);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 0, 11, 3, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        window_bits(&off, 0, 12, 0);
        scalable_channel_head(&off, 0);
        upper_body(&off, 0, 11, 3, 100);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {plain.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&plain), len[1]};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            memcpy(mono_ref[frame], got, sizeof got);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(!near_pcm(got, sum, 960));
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = bare.bytes;
        len[0] = nbytes(&bare);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        /* max_sfb 0 gasi filtr. Pierwsza ramka zostaje przy warstwie bez TNS i bez LTP. */
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&plain_st, off.bytes, nbytes(&off), &cfg, plain_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
        }
        {
            const uint8_t *wau[2] = {base.bytes, ext.bytes};
            const uint8_t *bau[2] = {bare.bytes, ext.bytes};
            const uint8_t *oau[2] = {plain.bytes, ext.bytes};
            size_t wlen[2] = {nbytes(&base), nbytes(&ext)};
            size_t blen[2] = {nbytes(&bare), nbytes(&ext)};
            size_t olen[2] = {nbytes(&plain), nbytes(&ext)};
            assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
            assert(sauti_aac_scalable_init(&other, 1, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, wau, wlen, 2, &wide, wide_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, bau, blen, 2, &wide, bare_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&plain_st, oau, olen, 2, &wide, off_pcm, &why) == 1);
                assert(memcmp(wide_pcm, bare_pcm, sizeof wide_pcm) != 0);
                if (frame == 0u) assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) == 0);
                else assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) != 0);
            }
        }
        {
            const uint8_t *lau[2] = {lag.bytes, ext.bytes};
            const uint8_t *bau[2] = {bare_lag.bytes, ext.bytes};
            const uint8_t *rau[2] = {base.bytes, ext.bytes};
            size_t llen[2] = {nbytes(&lag), nbytes(&ext)};
            size_t blen[2] = {nbytes(&bare_lag), nbytes(&ext)};
            size_t rlen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
            assert(sauti_aac_scalable_init(&other, 1, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, lau, llen, 2, &wide, wide_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, bau, blen, 2, &wide, bare_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&plain_st, rau, rlen, 2, &wide, off_pcm, &why) == 1);
                assert(memcmp(wide_pcm, bare_pcm, sizeof wide_pcm) != 0);
                if (frame == 0u) assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) == 0);
                else assert(memcmp(wide_pcm, off_pcm, sizeof wide_pcm) != 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig wide_pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        wide_pair.channels = 2;
        wide_pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, bare = {0}, ext = {0}, alone = {0}, drop = {0}, off = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float wide_pcm[2048], bare_pcm[2048];
            window_bits(&base, 0, 12, 0);
            put(&base, 2, mask);
            head_tns_ltp_band(&base, 31, 2, 960, 0, 12, 11);
            head_tns_ltp_band(&base, 31, 1, 960, 0, 12, 11);
            upper_body(&base, 0, 11, 3, 100);
            upper_body(&base, 0, 11, 3, 70);
            window_bits(&plain, 0, 12, 0);
            put(&plain, 2, mask);
            head_tns(&plain, 1, 31, 2);
            head_tns(&plain, 1, 31, 1);
            upper_body(&plain, 0, 11, 3, 100);
            upper_body(&plain, 0, 11, 3, 70);
            window_bits(&bare, 0, 12, 0);
            put(&bare, 2, mask);
            head_ltp_band(&bare, 960, 0, 12, 11);
            head_ltp_band(&bare, 960, 0, 12, 11);
            upper_body(&bare, 0, 11, 3, 100);
            upper_body(&bare, 0, 11, 3, 70);
            put(&ext, 6, 12);
            put(&ext, 2, mask);
            upper_body(&ext, 0, 11, 3, 80);
            upper_body(&ext, 0, 11, 3, 60);
            window_bits(&alone, 0, 12, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 0, 11, 3, 80);
            upper_body(&alone, 0, 11, 3, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            window_bits(&off, 0, 12, 0);
            put(&off, 2, mask);
            scalable_channel_head(&off, 0);
            scalable_channel_head(&off, 0);
            upper_body(&off, 0, 11, 3, 100);
            upper_body(&off, 0, 11, 3, 70);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2] = {plain.bytes, ext.bytes};
                size_t plen[2] = {nbytes(&plain), len[1]};
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(!near_pcm(got, sum, 1920));
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                if (mask == 0u)
                    assert(memcmp(got, mono_ref[frame], 960u * sizeof(float)) != 0);
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[0] = bare.bytes;
            len[0] = nbytes(&bare);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&other, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2] = {base.bytes, ext.bytes};
                size_t plen[2] = {nbytes(&base), nbytes(&ext)};
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                assert(memcmp(got, plain_pcm, sizeof got) != 0);
            }
            {
                const uint8_t *wau[2] = {base.bytes, ext.bytes};
                const uint8_t *bau[2] = {bare.bytes, ext.bytes};
                size_t wlen[2] = {nbytes(&base), nbytes(&ext)};
                size_t blen[2] = {nbytes(&bare), nbytes(&ext)};
                assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                assert(sauti_aac_scalable_init(&other, 2, 11, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, wau, wlen, 2, &wide_pair, wide_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, bau, blen, 2, &wide_pair, bare_pcm, &why) == 1);
                    assert(memcmp(wide_pcm, bare_pcm, sizeof wide_pcm) != 0);
                    assert(memcmp(wide_pcm, got, 960u * sizeof(float)) != 0);
                }
            }
            /* max_sfb 0 gasi filtr. Pierwsza ramka zostaje przy warstwie bez TNS i bez LTP. */
            au[0] = base.bytes;
            au[1] = drop.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&plain_st, off.bytes, nbytes(&off), &pair, plain_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            }
        }
    }
}
/* LTP dlugiego okna na stosie dwoch warstw przy 16 kHz, sfb 39.
 * Linie 772..832, pietnascie czworek, max_sfb 40, jedna flaga.
 * Sasiednie pasmo to linie 832..896, szesnascie czworek, max_sfb 41, bez ltp_data.
 * Rozszerzenie nie niesie ltp_data. Predykcja zostaje na warstwie 0.
 * Pierwsza ramka jest bitowo rowna stosowi bez LTP. Druga sie rozjezdza. */
static void frame_960_ltp16_sfb39_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    float mono_ref[2][960];
    cfg.frame960 = 1;
    cfg.rate_index = 8;
    wide.rate_index = 8;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 0, 40, 0);
        head_ltp_band(&base, 960, 0, 40, 39);
        upper_body(&base, 0, 39, 15, 100);
        window_bits(&lag, 0, 40, 0);
        head_ltp_band(&lag, 256, 3, 40, 39);
        upper_body(&lag, 0, 39, 15, 100);
        window_bits(&plain, 0, 40, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 39, 15, 100);
        put(&ext, 6, 40);
        upper_body(&ext, 0, 39, 15, 70);
        window_bits(&alone, 0, 40, 0);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 0, 39, 15, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        put(&raised, 6, 41);
        upper_body(&raised, 0, 40, 16, 70);
        window_bits(&raised_main, 0, 41, 0);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 0, 40, 16, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            memcpy(mono_ref[frame], got, sizeof got);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *oau[2] = {plain.bytes, raised.bytes};
            size_t olen[2] = {nbytes(&plain), nbytes(&raised)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
            assert(memcmp(got, mono_ref[frame], sizeof got) != 0);
            assert(sauti_aac_scalable_decode_layers(&plain_st, oau, olen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        float mask0_pcm[2][1920], mask2_pcm[2][1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            window_bits(&base, 0, 40, 0);
            put(&base, 2, mask);
            head_ltp_band(&base, 960, 0, 40, 39);
            head_ltp_band(&base, 960, 0, 40, 39);
            upper_body(&base, 0, 39, 15, 100);
            upper_body(&base, 0, 39, 15, 70);
            window_bits(&plain, 0, 40, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            upper_body(&plain, 0, 39, 15, 100);
            upper_body(&plain, 0, 39, 15, 70);
            put(&ext, 6, 40);
            put(&ext, 2, mask);
            upper_body(&ext, 0, 39, 15, 80);
            upper_body(&ext, 0, 39, 15, 60);
            window_bits(&alone, 0, 40, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 0, 39, 15, 80);
            upper_body(&alone, 0, 39, 15, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                if (mask == 0u) {
                    memcpy(mask0_pcm[frame], got, sizeof got);
                    assert(memcmp(got, mono_ref[frame], 960u * sizeof(float)) != 0);
                } else {
                    assert(memcmp(got, mask0_pcm[frame], sizeof got) != 0);
                    memcpy(mask2_pcm[frame], got, sizeof got);
                }
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask != 2u) continue;
            put(&raised, 6, 41);
            put(&raised, 2, 2);
            upper_body(&raised, 0, 40, 16, 80);
            upper_body(&raised, 0, 40, 16, 60);
            window_bits(&raised_main, 0, 41, 0);
            put(&raised_main, 2, 2);
            scalable_channel_head(&raised_main, 0);
            scalable_channel_head(&raised_main, 0);
            upper_body(&raised_main, 0, 40, 16, 80);
            upper_body(&raised_main, 0, 40, 16, 60);
            au[1] = raised.bytes;
            len[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *oau[2] = {plain.bytes, raised.bytes};
                size_t olen[2] = {nbytes(&plain), nbytes(&raised)};
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                assert(memcmp(got, base_pcm, sizeof got) != 0);
                assert(memcmp(got, mask2_pcm[frame], sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&plain_st, oau, olen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            }
        }
    }
}
/* LTP dlugiego okna na stosie dwoch warstw przy 8 kHz, sfb 39.
 * Linie 944..960, cztery czworki, max_sfb 40, jedna flaga.
 * Tablica ma 40 pasm, wiec to ostatnie pasmo. Rozszerzenie nie
 * niesie ltp_data. Predykcja zostaje na warstwie 0.
 * Pierwsza ramka jest bitowo rowna stosowi bez LTP. Druga sie rozjezdza.
 * Ramka 1024 ma tu 80 linii i odrzuca cztery czworki. */
static void frame_960_ltp8_sfb39_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    float mono_ref[2][960];
    cfg.frame960 = 1;
    cfg.rate_index = 11;
    wide.rate_index = 11;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], other_pcm[960];
        float junk[1024];
        window_bits(&base, 0, 40, 0);
        head_ltp_band(&base, 960, 0, 40, 39);
        upper_body(&base, 0, 39, 4, 100);
        window_bits(&lag, 0, 40, 0);
        head_ltp_band(&lag, 256, 3, 40, 39);
        upper_body(&lag, 0, 39, 4, 100);
        window_bits(&plain, 0, 40, 0);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 0, 39, 4, 100);
        put(&ext, 6, 40);
        upper_body(&ext, 0, 39, 4, 70);
        window_bits(&alone, 0, 40, 0);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 0, 39, 4, 70);
        put(&drop, 6, 0);
        scalable_body(&drop, 0, 0, 0);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            memcpy(mono_ref[frame], got, sizeof got);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        {
            const uint8_t *wau[2] = {base.bytes, ext.bytes};
            size_t wlen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_init(&other, 1, 11, 0));
            assert(sauti_aac_scalable_decode_layers(&other, wau, wlen, 2, &wide, junk, &why) == 0);
            assert(why == SAUTI_AAC_SCALABLE_BAD);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        SautiAacScalableConfig wide_pair = mono_cfg();
        float mask0_pcm[2][1920];
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        wide_pair.channels = 2;
        wide_pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 0, 40, 0);
            put(&base, 2, mask);
            head_ltp_band(&base, 960, 0, 40, 39);
            head_ltp_band(&base, 960, 0, 40, 39);
            upper_body(&base, 0, 39, 4, 100);
            upper_body(&base, 0, 39, 4, 70);
            window_bits(&plain, 0, 40, 0);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            upper_body(&plain, 0, 39, 4, 100);
            upper_body(&plain, 0, 39, 4, 70);
            put(&ext, 6, 40);
            put(&ext, 2, mask);
            upper_body(&ext, 0, 39, 4, 80);
            upper_body(&ext, 0, 39, 4, 60);
            window_bits(&alone, 0, 40, 0);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 0, 39, 4, 80);
            upper_body(&alone, 0, 39, 4, 60);
            put(&drop, 6, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 0, 0, 0);
            scalable_body(&drop, 0, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                if (mask == 0u) {
                    memcpy(mask0_pcm[frame], got, sizeof got);
                    assert(memcmp(got, mono_ref[frame], 960u * sizeof(float)) != 0);
                } else assert(memcmp(got, mask0_pcm[frame], sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            {
                const uint8_t *wau[2] = {base.bytes, ext.bytes};
                size_t wlen[2] = {nbytes(&base), nbytes(&ext)};
                assert(sauti_aac_scalable_init(&other, 2, 11, 0));
                assert(sauti_aac_scalable_decode_layers(&other, wau, wlen, 2, &wide_pair, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
}
/* LTP okna krotkiego na stosie dwoch warstw przy 16 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. PCM jest bitowo rowny stosowi przy 44,1 kHz.
 * Ramka 1024 ma te same linie 0..4, a PCM jest inny. */
static void frame_960_short_ltp16_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 8;
    wide.rate_index = 8;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 4;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&other, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 8;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 4;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 24 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy w pierwszych osmiu pasmach, wiec druga
 * ramka opoznienia 1024 jest sprawdzana przez near_pcm.
 * PCM jest bitowo rowny stosowi przy 44,1 kHz.
 * Indeks 7 dzieli tablice i jest bitowo rowny indeksowi 6.
 * Od pasma 5 tablica 24 kHz ma 20..24, a tablica 44,1 kHz ma 20..28.
 * Ramka 1024 ma te same linie 0..4 i 4..8. PCM rozni sie od ramki 960
 * i jest bitowo rowne ramce 1024 przy indeksie 4 i przy indeksie 7. */

static void frame_960_short_ltp24_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 6;
    wide.rate_index = 6;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&other, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&other, 1, 6, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 4;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 7;
            wide4.rate_index = 4;
            wide7.rate_index = 7;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, 7, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 7, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, 7, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 7, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&other, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 6;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 4;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 7;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 6;
                w4.rate_index = 4;
                w7.rate_index = 7;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                assert(sauti_aac_scalable_init(&other, 2, 7, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 7, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 7, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 7, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }
        }
    }
}


/* LTP okna krotkiego na stosie dwoch warstw przy 96 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy w pierwszych osmiu pasmach, wiec druga
 * ramka opoznienia 1024 jest sprawdzana przez near_pcm.
 * PCM jest bitowo rowny stosowi przy 44,1 kHz.
 * Indeksy 1 i 2 dziela tablice i sa bitowo rowne indeksowi 0.
 * Od pasma 5 tablica 96 kHz ma 20..24, a tablica 44,1 kHz ma 20..28.
 * Ramka 1024 zachowuje linie przez 92. PCM rozni sie od ramki 960
 * i jest bitowo rowne ramce 1024 przy indeksie 4 oraz przy indeksach 1 i 2. */

static void frame_960_short_ltp96_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 0;
    wide.rate_index = 0;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&other, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&other, 1, 0, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 0, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 0, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 4;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 1;
            wide4.rate_index = 4;
            wide7.rate_index = 1;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 1, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 1, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 1, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 1, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 2;
            wide4.rate_index = 4;
            wide7.rate_index = 2;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 0, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 2, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 0;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 0, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 0, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 0, 0));
            assert(sauti_aac_scalable_init(&other, 2, 0, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 0;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 0, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 0, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 0, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 4;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 1;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 0;
                w4.rate_index = 4;
                w7.rate_index = 1;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                assert(sauti_aac_scalable_init(&other, 2, 1, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 1, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 1, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 1, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 2;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 0;
                w4.rate_index = 4;
                w7.rate_index = 2;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                assert(sauti_aac_scalable_init(&other, 2, 2, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 2, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 0, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 2, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }
        }
    }
}



/* LTP okna krotkiego na stosie dwoch warstw przy 48 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy w pierwszych osmiu pasmach, wiec druga
 * ramka opoznienia 1024 jest sprawdzana przez near_pcm.
 * PCM jest bitowo rowny stosowi przy 44,1 kHz.
 * Indeks 5 dzieli cala krotka tablice z indeksami 3 i 4.
 * Pasmo 5 ma te same linie 20..28. Ramka 1024 tez dzieli te tablice.
 * PCM rozni sie od ramki 960 i jest bitowo rowne ramce 1024
 * przy indeksie 4 oraz przy indeksie 5. */

static void frame_960_short_ltp48_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 3;
    wide.rate_index = 3;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 3, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 3, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 3, 0));
        assert(sauti_aac_scalable_init(&other, 1, 3, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
        assert(sauti_aac_scalable_init(&other, 1, 3, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 3, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 3, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 3, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 4;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 5;
            wide4.rate_index = 4;
            wide7.rate_index = 5;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
            assert(sauti_aac_scalable_init(&other, 1, 5, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 5, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
            assert(sauti_aac_scalable_init(&other, 1, 5, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 3, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 5, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 3;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 3, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 3, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 3, 0));
            assert(sauti_aac_scalable_init(&other, 2, 3, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 3;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 3, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 3, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 3, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 4;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 5;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 3;
                w4.rate_index = 4;
                w7.rate_index = 5;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                assert(sauti_aac_scalable_init(&other, 2, 5, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 5, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 5, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 3, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 5, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 12 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy w pierwszych osmiu pasmach, wiec druga
 * ramka opoznienia 1024 jest sprawdzana przez near_pcm.
 * PCM jest bitowo rowny stosowi przy 44,1 kHz.
 * Indeksy 8 i 10 dziela cala krotka tablice i sa bitowo rowne indeksowi 9.
 * Od pasma 5 tablica 12 kHz ma 20..24, a tablica 44,1 kHz ma 20..28.
 * Ramka 1024 zachowuje wspolne linie przez 20. PCM rozni sie od ramki 960
 * i jest bitowo rowne ramce 1024 przy indeksie 4 oraz przy indeksach 8 i 10. */

static void frame_960_short_ltp12_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 9;
    wide.rate_index = 9;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 9, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 9, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 9, 0));
        assert(sauti_aac_scalable_init(&other, 1, 9, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
        assert(sauti_aac_scalable_init(&other, 1, 9, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 9, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 9, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 9, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 4;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 10;
            wide4.rate_index = 4;
            wide7.rate_index = 10;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 10, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 10, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 10, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 10, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 8;
            wide4.rate_index = 4;
            wide7.rate_index = 8;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 9, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 9;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 9, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 9, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 9, 0));
            assert(sauti_aac_scalable_init(&other, 2, 9, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 9;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 9, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 9, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 9, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 4;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 10;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 9;
                w4.rate_index = 4;
                w7.rate_index = 10;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                assert(sauti_aac_scalable_init(&other, 2, 10, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 10, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 10, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 10, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 8;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 9;
                w4.rate_index = 4;
                w7.rate_index = 8;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 9, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 7,35 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy w pierwszych osmiu pasmach, wiec druga
 * ramka opoznienia 1024 jest sprawdzana przez near_pcm.
 * PCM jest bitowo rowny stosowi przy 44,1 kHz.
 * Indeks 11 dzieli cala krotka tablice i jest bitowo rowny indeksowi 12.
 * Indeks 8 jest bitowo rowny indeksowi 12.
 * Od pasma 5 tablica 7,35 kHz ma 20..24, a tablica 44,1 kHz ma 20..28.
 * Od pasma 7 tablica 7,35 kHz ma 28..36, a tablica 16 kHz ma 28..32.
 * Ramka 1024 zachowuje wspolne linie przez 20 wobec 44,1 kHz.
 * PCM rozni sie od ramki 960 i jest bitowo rowne ramce 1024
 * przy indeksie 4 oraz przy indeksach 11 i 8. */

static void frame_960_short_ltp735_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 12;
    wide.rate_index = 12;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 12, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 12, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 12, 0));
        assert(sauti_aac_scalable_init(&other, 1, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
        assert(sauti_aac_scalable_init(&other, 1, 12, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 12, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 12, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 4;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 11;
            wide4.rate_index = 4;
            wide7.rate_index = 11;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }

        {
            SautiAacScalableConfig twin = cfg;
            SautiAacScalableConfig wide4 = wide, wide7 = wide;
            float a[960], b[960], p[1024], q[1024], r[1024];
            const uint8_t *pau[2];
            size_t plen[2];
            twin.rate_index = 8;
            wide4.rate_index = 4;
            wide7.rate_index = 8;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
                assert(memcmp(p, a, 960u * sizeof(float)) != 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            assert(sauti_aac_scalable_init(&stack, 1, 12, 0));
            assert(sauti_aac_scalable_init(&other, 1, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &wide, p, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &wide4, q, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &wide7, r, &why) == 1);
                assert(memcmp(p, q, sizeof p) == 0);
                assert(memcmp(p, r, sizeof p) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 12;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 12, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 12, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 12, 0));
            assert(sauti_aac_scalable_init(&other, 2, 12, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 12;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 12, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 12, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 12, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 4;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 11;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 12;
                w4.rate_index = 4;
                w7.rate_index = 11;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                assert(sauti_aac_scalable_init(&other, 2, 11, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 11, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }

            {
                SautiAacScalableConfig twin = pair;
                SautiAacScalableConfig w6 = mono_cfg(), w4 = mono_cfg(), w7 = mono_cfg();
                float a7[1920], b7[1920], p[2048], q[2048], r[2048];
                const uint8_t *pau[2];
                size_t plen[2];
                twin.rate_index = 8;
                w6.channels = 2;
                w4.channels = 2;
                w7.channels = 2;
                w6.rate_index = 12;
                w4.rate_index = 4;
                w7.rate_index = 8;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                    assert(memcmp(a7, b7, sizeof a7) == 0);
                }
                assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                    assert(memcmp(p, q, sizeof p) == 0);
                    assert(memcmp(p, r, sizeof p) == 0);
                    assert(memcmp(p, a7, sizeof a7) != 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a7, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &twin, b7, &why) == 1);
                        assert(memcmp(a7, b7, sizeof a7) == 0);
                    }
                    assert(sauti_aac_scalable_init(&stack, 2, 12, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &w6, p, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &w4, q, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &w7, r, &why) == 1);
                        assert(memcmp(p, q, sizeof p) == 0);
                        assert(memcmp(p, r, sizeof p) == 0);
                    }
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 8 kHz.
 * Pierwsze pasmo to linie 0..4, jedna czworka na okno, max_sfb 1.
 * Drugie pasmo to linie 4..8. Rozszerzenie nie niesie ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. PCM jest bitowo rowny stosowi przy 16 kHz i przy 44,1 kHz.
 * Od pasma 7 tablica 8 kHz rozchodzi sie z tablica 16 kHz.
 * Ramka 1024 ma te same linie 0..4, a PCM jest inny. */
static void frame_960_short_ltp8_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 11;
    wide.rate_index = 11;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 1, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        scalable_body(&base, 2, 8, 100);
        window_bits(&lag, 2, 1, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        scalable_body(&lag, 2, 8, 100);
        window_bits(&plain, 2, 1, 0x7f);
        scalable_channel_head(&plain, 0);
        scalable_body(&plain, 2, 8, 100);
        put(&ext, 4, 1);
        scalable_body(&ext, 2, 8, 70);
        window_bits(&alone, 2, 1, 0x7f);
        scalable_channel_head(&alone, 0);
        scalable_body(&alone, 2, 8, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 2);
        upper_body(&raised, 2, 1, 1, 70);
        window_bits(&raised_main, 2, 2, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 1, 1, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(!near_pcm(got, plain_pcm, 960));
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = 8;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
            assert(sauti_aac_scalable_init(&other, 1, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 1, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            scalable_body(&base, 2, 8, 100);
            scalable_body(&base, 2, 8, 70);
            window_bits(&plain, 2, 1, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            scalable_body(&plain, 2, 8, 100);
            scalable_body(&plain, 2, 8, 70);
            put(&ext, 4, 1);
            put(&ext, 2, mask);
            scalable_body(&ext, 2, 8, 80);
            scalable_body(&ext, 2, 8, 60);
            window_bits(&alone, 2, 1, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            scalable_body(&alone, 2, 8, 80);
            scalable_body(&alone, 2, 8, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&other, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 11;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(!near_pcm(got, plain_pcm, 1920));
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 2);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 1, 1, 80);
                upper_body(&raised, 2, 1, 1, 60);
                window_bits(&raised_main, 2, 2, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 1, 1, 80);
                upper_body(&raised_main, 2, 1, 1, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = 8;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                    assert(sauti_aac_scalable_init(&other, 2, 8, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 16 kHz, pasmo 10.
 * Linie 48..60, trzy czworki na okno, max_sfb 11.
 * Nastepne pasmo to linie 60..72, max_sfb 12, bez ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy poza pierwszymi osmioma pasmami.
 * Druga ramka opoznienia 1024 rozni sie od stosu bez LTP
 * ponizej progu near_pcm, wiec sprawdzenie jest memcmp.
 * Indeksy 9 i 10 sa bitowo rowne indeksowi 8.
 * Ramka 1024 ma te same linie 48..60, a PCM jest inny. */
static void frame_960_short_ltp16_b10_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 8;
    wide.rate_index = 8;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 11, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        upper_body(&base, 2, 10, 3, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 3, 100);
        window_bits(&plain, 2, 11, 0x7f);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 10, 3, 100);
        put(&ext, 4, 11);
        upper_body(&ext, 2, 10, 3, 70);
        window_bits(&alone, 2, 11, 0x7f);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 2, 10, 3, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 12);
        upper_body(&raised, 2, 11, 3, 70);
        window_bits(&raised_main, 2, 12, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 11, 3, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&other, 1, 8, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 8, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 8, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        for (unsigned rate = 9; rate <= 10u; rate++) {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = rate;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 8, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 8;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 11, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            upper_body(&base, 2, 10, 3, 100);
            upper_body(&base, 2, 10, 3, 70);
            window_bits(&plain, 2, 11, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            upper_body(&plain, 2, 10, 3, 100);
            upper_body(&plain, 2, 10, 3, 70);
            put(&ext, 4, 11);
            put(&ext, 2, mask);
            upper_body(&ext, 2, 10, 3, 80);
            upper_body(&ext, 2, 10, 3, 60);
            window_bits(&alone, 2, 11, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 2, 10, 3, 80);
            upper_body(&alone, 2, 10, 3, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 8, 0));
            assert(sauti_aac_scalable_init(&other, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 8;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 12);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 11, 3, 80);
                upper_body(&raised, 2, 11, 3, 60);
                window_bits(&raised_main, 2, 12, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 11, 3, 80);
                upper_body(&raised_main, 2, 11, 3, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 8, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 8, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            for (unsigned rate = 9; rate <= 10u; rate++) {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = rate;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 8, 0));
                    assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 8 kHz, pasmo 10.
 * Linie 52..60, dwie czworki na okno, max_sfb 11.
 * Nastepne pasmo to linie 60..72, trzy czworki, max_sfb 12, bez ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy poza pierwszymi osmioma pasmami.
 * Druga ramka opoznienia 1024 rozni sie od stosu bez LTP
 * ponizej progu near_pcm, wiec sprawdzenie jest memcmp.
 * Indeks 12 jest bitowo rowny indeksowi 11.
 * Sauti odrzuca indeksy 0, 4, 6 i 8.
 * Ramka 1024 zachowuje linie 52..60 i 60..72, a PCM jest inny. */
static void frame_960_short_ltp8_b10_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 11;
    wide.rate_index = 11;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 11, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        upper_body(&base, 2, 10, 2, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 2, 100);
        window_bits(&plain, 2, 11, 0x7f);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 10, 2, 100);
        put(&ext, 4, 11);
        upper_body(&ext, 2, 10, 2, 70);
        window_bits(&alone, 2, 11, 0x7f);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 2, 10, 2, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 12);
        upper_body(&raised, 2, 11, 3, 70);
        window_bits(&raised_main, 2, 12, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 11, 3, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&other, 1, 11, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 11, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 11, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        for (unsigned rate = 12; rate <= 12u; rate++) {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = rate;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 11, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            static const unsigned bad_rate[] = {0u, 4u, 6u, 8u};
            float junk[960];
            const uint8_t *pau[2];
            size_t plen[2];
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            for (unsigned i = 0; i < 4u; i++) {
                SautiAacScalableConfig bad = cfg;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&other, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 11;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 11, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            upper_body(&base, 2, 10, 2, 100);
            upper_body(&base, 2, 10, 2, 70);
            window_bits(&plain, 2, 11, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            upper_body(&plain, 2, 10, 2, 100);
            upper_body(&plain, 2, 10, 2, 70);
            put(&ext, 4, 11);
            put(&ext, 2, mask);
            upper_body(&ext, 2, 10, 2, 80);
            upper_body(&ext, 2, 10, 2, 60);
            window_bits(&alone, 2, 11, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 2, 10, 2, 80);
            upper_body(&alone, 2, 10, 2, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 11, 0));
            assert(sauti_aac_scalable_init(&other, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 11;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 12);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 11, 3, 80);
                upper_body(&raised, 2, 11, 3, 60);
                window_bits(&raised_main, 2, 12, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 11, 3, 80);
                upper_body(&raised_main, 2, 11, 3, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 11, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 11, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            for (unsigned rate = 12; rate <= 12u; rate++) {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = rate;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 11, 0));
                    assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }
            {
                static const unsigned bad_rate[] = {0u, 4u, 6u, 8u};
                const uint8_t *rej[2];
                size_t rej_len[2];
                rej[0] = base.bytes;
                rej[1] = ext.bytes;
                rej_len[0] = nbytes(&base);
                rej_len[1] = nbytes(&ext);
                for (unsigned i = 0; i < 4u; i++) {
                    SautiAacScalableConfig bad = pair;
                    bad.rate_index = bad_rate[i];
                    assert(sauti_aac_scalable_init(&other, 2, bad_rate[i], 0));
                    assert(sauti_aac_scalable_decode_layers(&other, rej, rej_len, 2, &bad, junk, &why) == 0);
                    assert(why == SAUTI_AAC_SCALABLE_BAD);
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 24 kHz, pasmo 10.
 * Linie 52..64, trzy czworki na okno, max_sfb 11.
 * Nastepne pasmo to linie 64..76, trzy czworki, max_sfb 12, bez ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy poza pierwszymi osmioma pasmami.
 * Druga ramka opoznienia 1024 rozni sie od stosu bez LTP
 * ponizej progu near_pcm, wiec sprawdzenie jest memcmp.
 * Indeks 7 jest bitowo rowny indeksowi 6.
 * Sauti odrzuca indeksy 0, 1 i 2.
 * Ramka 1024 zachowuje linie 52..64 i 64..76, a PCM jest inny. */
static void frame_960_short_ltp24_b10_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 6;
    wide.rate_index = 6;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 11, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        upper_body(&base, 2, 10, 3, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 3, 100);
        window_bits(&plain, 2, 11, 0x7f);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 10, 3, 100);
        put(&ext, 4, 11);
        upper_body(&ext, 2, 10, 3, 70);
        window_bits(&alone, 2, 11, 0x7f);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 2, 10, 3, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 12);
        upper_body(&raised, 2, 11, 3, 70);
        window_bits(&raised_main, 2, 12, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 11, 3, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&other, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&other, 1, 6, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 6, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 6, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        for (unsigned rate = 7; rate <= 7u; rate++) {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = rate;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 6, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            static const unsigned bad_rate[] = {0u, 1u, 2u};
            float junk[960];
            const uint8_t *pau[2];
            size_t plen[2];
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig bad = cfg;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&other, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 6;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 11, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            upper_body(&base, 2, 10, 3, 100);
            upper_body(&base, 2, 10, 3, 70);
            window_bits(&plain, 2, 11, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            upper_body(&plain, 2, 10, 3, 100);
            upper_body(&plain, 2, 10, 3, 70);
            put(&ext, 4, 11);
            put(&ext, 2, mask);
            upper_body(&ext, 2, 10, 3, 80);
            upper_body(&ext, 2, 10, 3, 60);
            window_bits(&alone, 2, 11, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 2, 10, 3, 80);
            upper_body(&alone, 2, 10, 3, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 6, 0));
            assert(sauti_aac_scalable_init(&other, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 6;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 12);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 11, 3, 80);
                upper_body(&raised, 2, 11, 3, 60);
                window_bits(&raised_main, 2, 12, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 11, 3, 80);
                upper_body(&raised_main, 2, 11, 3, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 6, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 6, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            for (unsigned rate = 7; rate <= 7u; rate++) {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = rate;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 6, 0));
                    assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }
            {
                static const unsigned bad_rate[] = {0u, 1u, 2u};
                const uint8_t *rej[2];
                size_t rej_len[2];
                rej[0] = base.bytes;
                rej[1] = ext.bytes;
                rej_len[0] = nbytes(&base);
                rej_len[1] = nbytes(&ext);
                for (unsigned i = 0; i < 3u; i++) {
                    SautiAacScalableConfig bad = pair;
                    bad.rate_index = bad_rate[i];
                    assert(sauti_aac_scalable_init(&other, 2, bad_rate[i], 0));
                    assert(sauti_aac_scalable_decode_layers(&other, rej, rej_len, 2, &bad, junk, &why) == 0);
                    assert(why == SAUTI_AAC_SCALABLE_BAD);
                }
            }
        }
    }
}

/* LTP okna krotkiego na stosie dwoch warstw przy 44,1 kHz, pasmo 10.
 * Linie 68..80, trzy czworki na okno, max_sfb 11.
 * Nastepne pasmo to linie 80..96, cztery czworki, max_sfb 12, bez ltp_data.
 * Predykcja zostaje na warstwie 0. Krotki predyktor nie odejmuje
 * DELAY/2. Energia lezy poza pierwszymi osmioma pasmami.
 * Druga ramka opoznienia 1024 rozni sie od stosu bez LTP
 * ponizej progu near_pcm, wiec sprawdzenie jest memcmp.
 * Indeksy 3 i 5 sa bitowo rowne indeksowi 4.
 * Sauti odrzuca indeksy 0, 1 i 2.
 * Przy indeksach 11 i 12 mono polyka trzecia czworke.
 * Stereo przy tych indeksach jest odrzucane.
 * Ramka 1024 zachowuje linie 68..80 i 80..96, a PCM jest inny. */
static void frame_960_short_ltp44_b10_stack(void) {
    SautiAacScalableConfig cfg = mono_cfg();
    SautiAacScalableConfig wide = mono_cfg();
    SautiAacScalableState stack, base_st, ext_st, plain_st, other;
    SautiAacScalableReason why = SAUTI_AAC_SCALABLE_OK;
    cfg.frame960 = 1;
    cfg.rate_index = 4;
    wide.rate_index = 4;
    {
        Bits base = {0}, lag = {0}, plain = {0}, ext = {0}, alone = {0};
        Bits drop = {0}, raised = {0}, raised_main = {0};
        const uint8_t *au[2];
        size_t len[2];
        float got[960], base_pcm[960], ext_pcm[960], sum[960], plain_pcm[960], wide_pcm[1024];
        float other_pcm[960];
        window_bits(&base, 2, 11, 0x7f);
        short_payload(&base, 1024, 0, 0xffu, -1);
        upper_body(&base, 2, 10, 3, 100);
        window_bits(&lag, 2, 11, 0x7f);
        short_payload(&lag, 256, 3, 0xffu, -1);
        upper_body(&lag, 2, 10, 3, 100);
        window_bits(&plain, 2, 11, 0x7f);
        scalable_channel_head(&plain, 0);
        upper_body(&plain, 2, 10, 3, 100);
        put(&ext, 4, 11);
        upper_body(&ext, 2, 10, 3, 70);
        window_bits(&alone, 2, 11, 0x7f);
        scalable_channel_head(&alone, 0);
        upper_body(&alone, 2, 10, 3, 70);
        put(&drop, 4, 0);
        scalable_body(&drop, 2, 0, 0);
        put(&raised, 4, 12);
        upper_body(&raised, 2, 11, 4, 70);
        window_bits(&raised_main, 2, 12, 0x7f);
        scalable_channel_head(&raised_main, 0);
        upper_body(&raised_main, 2, 11, 4, 70);
        au[0] = base.bytes;
        au[1] = ext.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&ext);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&plain_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2];
            size_t plen[2];
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            pau[0] = plain.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&plain);
            plen[1] = len[1];
            assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &cfg, plain_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
            else assert(memcmp(got, plain_pcm, sizeof got) != 0);
            assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide, wide_pcm, &why) == 1);
            assert(memcmp(got, wide_pcm, sizeof got) != 0);
            assert(any_nonzero(got, 960));
        }
        au[0] = lag.bytes;
        len[0] = nbytes(&lag);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&other, 1, 4, 0));
        au[1] = ext.bytes;
        for (unsigned frame = 0; frame < 2u; frame++) {
            const uint8_t *pau[2] = {base.bytes, ext.bytes};
            size_t plen[2] = {nbytes(&base), nbytes(&ext)};
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &cfg, other_pcm, &why) == 1);
            if (frame == 0u) assert(memcmp(got, other_pcm, sizeof got) == 0);
            else assert(memcmp(got, other_pcm, sizeof got) != 0);
        }
        au[0] = base.bytes;
        au[1] = drop.bytes;
        len[0] = nbytes(&base);
        len[1] = nbytes(&drop);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &cfg, base_pcm, &why) == 1);
            assert(memcmp(got, base_pcm, sizeof got) == 0);
        }
        au[1] = raised.bytes;
        len[1] = nbytes(&raised);
        assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
        assert(sauti_aac_scalable_init(&base_st, 1, 4, 0));
        assert(sauti_aac_scalable_init(&ext_st, 1, 4, 0));
        for (unsigned frame = 0; frame < 2u; frame++) {
            assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &cfg, got, &why) == 1);
            assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &cfg, base_pcm, &why) == 1);
            assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &cfg, ext_pcm, &why) == 1);
            add_pcm(sum, base_pcm, ext_pcm, 960);
            assert(near_pcm(got, sum, 960));
            assert(memcmp(got, base_pcm, sizeof got) != 0);
        }
        for (unsigned rate = 3; rate <= 5u; rate += 2u) {
            SautiAacScalableConfig fast = cfg;
            float a[960], b[960];
            const uint8_t *pau[2];
            size_t plen[2];
            fast.rate_index = rate;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
            pau[1] = raised.bytes;
            plen[1] = nbytes(&raised);
            assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
            assert(sauti_aac_scalable_init(&other, 1, rate, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, a, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                assert(memcmp(a, b, sizeof a) == 0);
            }
        }

        {
            static const unsigned bad_rate[] = {0u, 1u, 2u};
            float junk[960];
            const uint8_t *pau[2];
            size_t plen[2];
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            for (unsigned i = 0; i < 3u; i++) {
                SautiAacScalableConfig bad = cfg;
                bad.rate_index = bad_rate[i];
                assert(sauti_aac_scalable_init(&other, 1, bad_rate[i], 0));
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &bad, junk, &why) == 0);
                assert(why == SAUTI_AAC_SCALABLE_BAD);
            }
        }

        {
            float home[960], narrow11[1920], narrow12[1920];
            const uint8_t *pau[2];
            size_t plen[2];
            SautiAacScalableConfig r11 = cfg, r12 = cfg;
            pau[0] = base.bytes;
            pau[1] = ext.bytes;
            plen[0] = nbytes(&base);
            plen[1] = nbytes(&ext);
            r11.rate_index = 11;
            r12.rate_index = 12;
            assert(sauti_aac_scalable_init(&stack, 1, 4, 0));
            assert(sauti_aac_scalable_init(&other, 1, 11, 0));
            assert(sauti_aac_scalable_init(&base_st, 1, 12, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &cfg, home, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &r11, narrow11 + frame * 960, &why) == 1);
                assert(sauti_aac_scalable_decode_layers(&base_st, pau, plen, 2, &r12, narrow12 + frame * 960, &why) == 1);
                assert(memcmp(narrow11 + frame * 960, home, sizeof home) != 0);
                assert(memcmp(narrow12 + frame * 960, home, sizeof home) != 0);
            }
            assert(memcmp(narrow11, narrow12, sizeof narrow11) == 0);
        }
    }
    {
        SautiAacScalableConfig pair = mono_cfg();
        pair.channels = 2;
        pair.frame960 = 1;
        pair.rate_index = 4;
        for (unsigned mask = 0; mask < 3u; mask += 2u) {
            Bits base = {0}, plain = {0}, ext = {0}, alone = {0}, drop = {0};
            Bits raised = {0}, raised_main = {0};
            const uint8_t *au[2];
            size_t len[2];
            float got[1920], base_pcm[1920], ext_pcm[1920], sum[1920], plain_pcm[1920];
            float junk[2048];
            window_bits(&base, 2, 11, 0x7f);
            put(&base, 2, mask);
            short_payload(&base, 1024, 0, 0xffu, -1);
            short_payload(&base, 1024, 0, 0xffu, -1);
            upper_body(&base, 2, 10, 3, 100);
            upper_body(&base, 2, 10, 3, 70);
            window_bits(&plain, 2, 11, 0x7f);
            put(&plain, 2, mask);
            scalable_channel_head(&plain, 0);
            scalable_channel_head(&plain, 0);
            upper_body(&plain, 2, 10, 3, 100);
            upper_body(&plain, 2, 10, 3, 70);
            put(&ext, 4, 11);
            put(&ext, 2, mask);
            upper_body(&ext, 2, 10, 3, 80);
            upper_body(&ext, 2, 10, 3, 60);
            window_bits(&alone, 2, 11, 0x7f);
            put(&alone, 2, mask);
            scalable_channel_head(&alone, 0);
            scalable_channel_head(&alone, 0);
            upper_body(&alone, 2, 10, 3, 80);
            upper_body(&alone, 2, 10, 3, 60);
            put(&drop, 4, 0);
            put(&drop, 2, 0);
            scalable_body(&drop, 2, 0, 0);
            scalable_body(&drop, 2, 0, 0);
            au[0] = base.bytes;
            au[1] = ext.bytes;
            len[0] = nbytes(&base);
            len[1] = nbytes(&ext);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&plain_st, 2, 4, 0));
            assert(sauti_aac_scalable_init(&other, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                const uint8_t *pau[2];
                size_t plen[2];
                SautiAacScalableConfig wide_pair = mono_cfg();
                wide_pair.channels = 2;
                wide_pair.rate_index = 4;
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, len[0], &pair, base_pcm, &why) == 1);
                assert(sauti_aac_scalable_decode(&ext_st, alone.bytes, nbytes(&alone), &pair, ext_pcm, &why) == 1);
                add_pcm(sum, base_pcm, ext_pcm, 1920);
                assert(near_pcm(got, sum, 1920));
                pau[0] = plain.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&plain);
                plen[1] = len[1];
                assert(sauti_aac_scalable_decode_layers(&plain_st, pau, plen, 2, &pair, plain_pcm, &why) == 1);
                if (frame == 0u) assert(memcmp(got, plain_pcm, sizeof got) == 0);
                else assert(memcmp(got, plain_pcm, sizeof got) != 0);
                assert(memcmp(got, got + 960, 960u * sizeof(float)) != 0);
                assert(sauti_aac_scalable_decode_layers(&other, au, len, 2, &wide_pair, junk, &why) == 1);
                assert(memcmp(got, junk, sizeof got) != 0);
                assert(any_nonzero(got, 1920));
            }
            au[1] = drop.bytes;
            len[1] = nbytes(&drop);
            assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
            assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
            for (unsigned frame = 0; frame < 2u; frame++) {
                assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                assert(memcmp(got, base_pcm, sizeof got) == 0);
            }
            if (mask == 2u) {
                put(&raised, 4, 12);
                put(&raised, 2, 2);
                upper_body(&raised, 2, 11, 4, 80);
                upper_body(&raised, 2, 11, 4, 60);
                window_bits(&raised_main, 2, 12, 0x7f);
                put(&raised_main, 2, 2);
                scalable_channel_head(&raised_main, 0);
                scalable_channel_head(&raised_main, 0);
                upper_body(&raised_main, 2, 11, 4, 80);
                upper_body(&raised_main, 2, 11, 4, 60);
                au[1] = raised.bytes;
                len[1] = nbytes(&raised);
                assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
                assert(sauti_aac_scalable_init(&base_st, 2, 4, 0));
                assert(sauti_aac_scalable_init(&ext_st, 2, 4, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, au, len, 2, &pair, got, &why) == 1);
                    assert(sauti_aac_scalable_decode(&base_st, base.bytes, nbytes(&base), &pair, base_pcm, &why) == 1);
                    assert(sauti_aac_scalable_decode(&ext_st, raised_main.bytes, nbytes(&raised_main), &pair, ext_pcm, &why) == 1);
                    add_pcm(sum, base_pcm, ext_pcm, 1920);
                    assert(near_pcm(got, sum, 1920));
                    assert(memcmp(got, base_pcm, sizeof got) != 0);
                }
            }
            for (unsigned rate = 3; rate <= 5u; rate += 2u) {
                SautiAacScalableConfig fast = pair;
                float a[1920], b[1920];
                const uint8_t *pau[2];
                size_t plen[2];
                fast.rate_index = rate;
                pau[0] = base.bytes;
                pau[1] = ext.bytes;
                plen[0] = nbytes(&base);
                plen[1] = nbytes(&ext);
                assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
                assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                for (unsigned frame = 0; frame < 2u; frame++) {
                    assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                    assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                    assert(memcmp(a, b, sizeof a) == 0);
                }
                if (mask == 2u) {
                    pau[1] = raised.bytes;
                    plen[1] = nbytes(&raised);
                    assert(sauti_aac_scalable_init(&stack, 2, 4, 0));
                    assert(sauti_aac_scalable_init(&other, 2, rate, 0));
                    for (unsigned frame = 0; frame < 2u; frame++) {
                        assert(sauti_aac_scalable_decode_layers(&stack, pau, plen, 2, &pair, a, &why) == 1);
                        assert(sauti_aac_scalable_decode_layers(&other, pau, plen, 2, &fast, b, &why) == 1);
                        assert(memcmp(a, b, sizeof a) == 0);
                    }
                }
            }
            {
                static const unsigned bad_rate[] = {0u, 1u, 2u};
                const uint8_t *rej[2];
                size_t rej_len[2];
                rej[0] = base.bytes;
                rej[1] = ext.bytes;
                rej_len[0] = nbytes(&base);
                rej_len[1] = nbytes(&ext);
                for (unsigned i = 0; i < 3u; i++) {
                    SautiAacScalableConfig bad = pair;
                    bad.rate_index = bad_rate[i];
                    assert(sauti_aac_scalable_init(&other, 2, bad_rate[i], 0));
                    assert(sauti_aac_scalable_decode_layers(&other, rej, rej_len, 2, &bad, junk, &why) == 0);
                    assert(why == SAUTI_AAC_SCALABLE_BAD);
                }
            }

            {
                static const unsigned narrow[] = {11u, 12u};
                const uint8_t *rej[2];
                size_t rej_len[2];
                rej[0] = base.bytes;
                rej[1] = ext.bytes;
                rej_len[0] = nbytes(&base);
                rej_len[1] = nbytes(&ext);
                for (unsigned i = 0; i < 2u; i++) {
                    SautiAacScalableConfig bad = pair;
                    bad.rate_index = narrow[i];
                    assert(sauti_aac_scalable_init(&other, 2, narrow[i], 0));
                    assert(sauti_aac_scalable_decode_layers(&other, rej, rej_len, 2, &bad, junk, &why) == 0);
                    assert(why == SAUTI_AAC_SCALABLE_BAD);
                }
            }

        }
    }
}

/* Same spectral data as AOT 6, but ER carries complete channel instances
 * and moves filter coefficients between scale factors and spectrum. */
static void er_base(void) {
    for (unsigned mode=0; mode<3; ++mode)
    for (unsigned short_frame=0; short_frame<2; ++short_frame)
    for (unsigned tns=0; tns<2; ++tns) {
        unsigned channels=mode ? 2 : 1;
        Bits asc={0}, er={0}, plain={0};
        put(&asc,5,20); put(&asc,4,4); put(&asc,4,channels);
        put(&asc,1,short_frame); put(&asc,1,0); put(&asc,1,1);
        put(&asc,3,0); put(&asc,3,0); put(&asc,1,0); put(&asc,2,0);
        SautiAacScalableConfig cfg={0};
        SautiAacScalableReason why;
        for (size_t i=0;i<nbytes(&asc);++i)
            assert(!sauti_aac_scalable_er_asc_parse(asc.bytes,i,&cfg,&why));
        for (unsigned bit=16;bit<25;++bit) {
            Bits bad=asc;
            bad.bytes[bit/8] |= 128u>>(bit%8);
            assert(sauti_aac_scalable_er_asc_parse(bad.bytes,nbytes(&bad),&cfg,&why)==-1);
        }
        assert(!sauti_aac_scalable_asc_parse(asc.bytes,nbytes(&asc),&cfg,&why));
        assert(sauti_aac_scalable_er_asc_parse(asc.bytes,nbytes(&asc),&cfg,&why)==1);
        assert(cfg.channels==channels && cfg.frame960==short_frame && cfg.rate_index==4);
        window_bits(&er,0,1,0);
        if (mode) put(&er,2,mode==2 ? 2 : 0);
        plain=er;
        for (unsigned ch=0;ch<channels;++ch) {
            head_tns(&plain,tns,49,2-ch);
            put(&er,1,tns); put(&er,1,0);
            put(&er,8,ch ? 70 : 100);
            put(&er,4,1); put(&er,5,1); codeword(&er,0,60);
            if (tns) tns_long(&er,49,2-ch);
            codeword(&er,1,0);
        }
        for (unsigned ch=0;ch<channels;++ch) scalable_body(&plain,0,1,ch ? 70 : 100);
        SautiAacScalableState a,b,saved;
        assert(sauti_aac_scalable_init(&a,channels,4,0));
        assert(sauti_aac_scalable_init(&b,channels,4,0));
        float actual[2048]={0},expected[2048]={0};
        for (unsigned frame=0;frame<2;++frame) {
            memcpy(&saved,&a,sizeof a);
            for (size_t cut=0;cut<nbytes(&er);++cut) {
                assert(sauti_aac_scalable_er_decode(&a,er.bytes,cut,&cfg,actual,&why)!=1);
                assert(!memcmp(&saved,&a,sizeof a) && !memcmp(actual,expected,sizeof actual));
            }
            assert(sauti_aac_scalable_er_decode(&a,er.bytes,nbytes(&er),&cfg,actual,&why)==1);
            assert(sauti_aac_scalable_decode(&b,plain.bytes,nbytes(&plain),&cfg,expected,&why)==1);
            assert(!memcmp(actual,expected,sizeof actual) && any_nonzero(actual,960));
        }
    }
    puts("PASS ER Scalable base: 12 configurations, PCM equivalence, truncation rollback");
}

static void er_vcb11_limits(void){
    static const unsigned max[]={15,31,47,63,95,127,159,191,223,255,319,383,511,767,1023,2047};
    const uint8_t asc[]={0xa2,0x09,0x10,0};
    SautiAacErScalableConfig cfg;
    assert(sauti_aac_scalable_er_config(asc,sizeof asc,&cfg,NULL)==1 && cfg.vcb11);
    for(unsigned book=16;book<=31;book++)for(unsigned sign=0;sign<2;sign++){
        SautiAacScalableState st,saved;
        assert(sauti_aac_scalable_init(&st,1,4,0));
        float pcm[1024]={0},last[1024];
        for(unsigned excess=0;excess<2;excess++){
            unsigned x=max[book-16]+excess;
            Bits b={0};
            window_bits(&b,0,1,0);
            put(&b,2,0); put(&b,8,100); put(&b,5,book); put(&b,1,0);
            codeword(&b,11,(x<16?x:16)*17);
            put(&b,1,sign);
            if(x>=16){
                unsigned width=4;
                while(x>=(2u<<width)){put(&b,1,1);width++;}
                put(&b,1,0); put(&b,width,x-(1u<<width));
            }
            codeword(&b,11,0);
            memcpy(&saved,&st,sizeof st);
            memcpy(last,pcm,sizeof pcm);
            int r=sauti_aac_scalable_er_frame(&st,b.bytes,nbytes(&b),&cfg,pcm,NULL);
            if(!excess)assert(r==1 && any_nonzero(pcm,1024));
            else assert(!r && !memcmp(&saved,&st,sizeof st) && !memcmp(last,pcm,sizeof pcm));
        }
    }
    puts("PASS ER Scalable VCB11: both signs, 16 magnitude limits and atomic refusals");
}

static void er_rvlc_errors(void){
    const uint8_t asc[]={0xa2,0x09,8,0};
    SautiAacErScalableConfig cfg;
    assert(sauti_aac_scalable_er_config(asc,sizeof asc,&cfg,NULL)==1 && cfg.rvlc);
    SautiAacScalableState st,saved;
    assert(sauti_aac_scalable_init(&st,1,4,0));
    float pcm[1024]={0},last[1024];
    Bits b={0};
    window_bits(&b,0,1,0);
    put(&b,2,0);put(&b,8,100);put(&b,4,1);put(&b,5,1);
    put(&b,1,0);
    size_t header=b.bits;
    put(&b,8,108);put(&b,9,7);put(&b,1,1);put(&b,8,2);
    put(&b,7,99);put(&b,2,0); /* +7 and escape +1 */
    codeword(&b,1,0);
    assert(sauti_aac_scalable_er_frame(&st,b.bytes,nbytes(&b),&cfg,pcm,NULL)==1);
    memcpy(&saved,&st,sizeof st);
    memcpy(last,pcm,sizeof pcm);
    for(size_t i=0;i<26+nbytes(&b);i++){
        Bits bad=b;
        size_t len=nbytes(&b);
        if(i<26)bad.bytes[(header+i)/8]^=128u>>((header+i)%8);
        else len=i-26;
        assert(sauti_aac_scalable_er_frame(&st,bad.bytes,len,&cfg,pcm,NULL)!=1);
        assert(!memcmp(&saved,&st,sizeof st) && !memcmp(last,pcm,sizeof pcm));
    }
    puts("PASS ER RVLC reverse gain, bit budgets, escape flag and truncation rollback");
}

/* Mixed spectral and PNS bands. The two noise levels are gain and gain+1,
 * so the last level relative to reverse gain has the same raw offset. */
static void er_rvlc_noise(void){
    for(unsigned small=0;small<2;small++)for(unsigned v=0;v<2;v++)
    for(unsigned mode=0;mode<4;mode++){
        unsigned channels=mode?2:1,mask=mode?mode-1:0;
        SautiAacScalableState st[2],saved;
        SautiAacErScalableConfig cfg[2]={0};
        Bits b[2]={0};
        size_t endpoint=0;
        for(unsigned r=0;r<2;r++){
            uint8_t asc[]={0xa2,(uint8_t)(channels*8+small*4+1),(uint8_t)(16*v+8*r),0};
            assert(sauti_aac_scalable_er_config(asc,4,&cfg[r],NULL)==1);
            assert(sauti_aac_scalable_init(&st[r],channels,4,0));
            window_bits(&b[r],0,3,0);
            if(mode)put(&b[r],2,mask);
            if(mask==1)put(&b[r],3,3);
            for(unsigned c=0;c<channels;c++){
                put(&b[r],2,0);put(&b[r],8,160);
                put(&b[r],4+v,1);put(&b[r],5,1);
                put(&b[r],4+v,13);put(&b[r],5,2);
                if(r){
                    put(&b[r],1,0);put(&b[r],8,161);put(&b[r],9,15);
                    put(&b[r],9,346);put(&b[r],1,0);
                    endpoint=b[r].bits;
                    put(&b[r],9,346);put(&b[r],3,7);put(&b[r],3,7);
                }else{
                    codeword(&b[r],0,61);put(&b[r],9,346);codeword(&b[r],0,61);
                }
                codeword(&b[r],1,0);
            }
        }
        float pcm[2][2048]={{0}};
        for(unsigned frame=0;frame<3;frame++){
            for(unsigned r=0;r<2;r++)
                assert(sauti_aac_scalable_er_frame(&st[r],b[r].bytes,nbytes(&b[r]),&cfg[r],pcm[r],NULL)==1);
            assert(!memcmp(pcm[0],pcm[1],sizeof pcm[0]) && any_nonzero(pcm[0],960));
            assert(st[0].channel[0].pns_seed==st[1].channel[0].pns_seed);
        }
        memcpy(&saved,&st[1],sizeof saved);
        b[1].bytes[endpoint/8]^=128u>>(endpoint%8);
        assert(!sauti_aac_scalable_er_frame(&st[1],b[1].bytes,nbytes(&b[1]),&cfg[1],pcm[1],NULL));
        assert(!memcmp(&saved,&st[1],sizeof saved) && !memcmp(pcm[0],pcm[1],sizeof pcm[0]));
    }
    puts("PASS ER RVLC PNS: level endpoints, PCM, seed and rollback");
}

static void er_hcr_split(void){
    const uint8_t asc[]={0xa2,0x09,4,0};
    SautiAacErScalableConfig cfg;
    assert(sauti_aac_scalable_er_config(asc,sizeof asc,&cfg,NULL)==1 && cfg.hcr);
    SautiAacScalableState st,ref,saved;
    assert(sauti_aac_scalable_init(&st,1,4,0));
    assert(sauti_aac_scalable_init(&ref,1,4,0));
    float pcm[1024],expected[1024];
    Bits b={0};
    window_bits(&b,0,4,0);
    put(&b,2,0);put(&b,8,165);put(&b,4,1);put(&b,5,4);put(&b,4,0);
    Bits plain=b;
    codeword(&plain,1,40);codeword(&plain,1,40);
    codeword(&plain,1,0);codeword(&plain,1,0);
    size_t header=b.bits;
    put(&b,14,24);put(&b,6,11);
    put(&b,11,255);put(&b,13,255);
    assert(sauti_aac_scalable_er_decode(&ref,plain.bytes,nbytes(&plain),&cfg.base,expected,NULL)==1);
    assert(sauti_aac_scalable_er_frame(&st,b.bytes,nbytes(&b),&cfg,pcm,NULL)==1);
    assert(any_nonzero(pcm,1024) && !memcmp(pcm,expected,sizeof pcm));
    memcpy(&saved,&st,sizeof saved);
    for(size_t i=0;i<20+nbytes(&b);i++){
        Bits bad=b;
        size_t len=nbytes(&b);
        if(i<20)bad.bytes[(header+i)/8]^=128u>>((header+i)%8);
        else len=i-20;
        assert(sauti_aac_scalable_er_frame(&st,bad.bytes,len,&cfg,pcm,NULL)!=1);
        assert(!memcmp(&saved,&st,sizeof st) && !memcmp(pcm,expected,sizeof pcm));
    }
    puts("PASS ER HCR split word, PCM, invalid lengths and atomic truncation");
}

static void er_ep1_joined(void){
    for(unsigned small=0;small<2;small++){
        uint8_t asc[]={0xa2,(uint8_t)(0x11+4*small),0,0x80};
        SautiAacErScalableConfig cfg;
        assert(sauti_aac_scalable_er_config(asc,sizeof asc,&cfg,NULL)==-1);
        assert(sauti_aac_scalable_ep1_config(asc,sizeof asc,&cfg,NULL)==1);
        SautiAacErScalableConfig saved_cfg=cfg;
        for(unsigned ep=0;ep<4;ep++){
            asc[2]=(uint8_t)((ep>>1)|(ep==1?8:0));
            asc[3]=(uint8_t)((ep&1)<<7);
            assert(sauti_aac_scalable_ep1_config(asc,sizeof asc,&cfg,NULL)==-1);
            assert(!memcmp(&saved_cfg,&cfg,sizeof cfg));
        }
        Bits joined={0},plain={0};
        window_bits(&joined,0,1,0);put(&joined,2,0);
        plain=joined;
        for(unsigned c=0;c<2;c++){
            put(&joined,2,2);put(&joined,8,175-5*c);
            put(&joined,4,1);put(&joined,5,1);codeword(&joined,0,60);
            put(&plain,2,2);put(&plain,8,175-5*c);
            put(&plain,4,1);put(&plain,5,1);codeword(&plain,0,60);
            tns_long(&plain,49,2-c);codeword(&plain,1,c?8:0);
        }
        tns_long(&joined,49,2);tns_long(&joined,49,1);
        codeword(&joined,1,0);codeword(&joined,1,8);
        Bits fields[4]={0};
        size_t edges[]={0,12,52,90,joined.bits};
        SautiAacScalableClasses parts;
        SautiAacScalableSpan *span[]={&parts.window_ms,&parts.channel_side,
                                      &parts.filters,&parts.spectrum};
        for(unsigned k=0;k<4;k++){
            for(size_t j=edges[k];j<edges[k+1];j++)
                put(&fields[k],1,(joined.bytes[j/8]>>(7-j%8))&1);
            *span[k]=(SautiAacScalableSpan){fields[k].bytes,nbytes(&fields[k]),fields[k].bits};
        }
        SautiAacScalableState st,ref,saved;
        assert(sauti_aac_scalable_init(&st,2,4,0));
        assert(sauti_aac_scalable_init(&ref,2,4,0));
        float actual[2048]={0},expected[2048]={0};
        for(unsigned frame=0;frame<3;frame++){
            memcpy(&saved,&st,sizeof saved);
            for(size_t cut=0;cut<nbytes(&joined);cut++){
                assert(sauti_aac_scalable_ep1_frame(&st,joined.bytes,cut,&cfg,actual,NULL)!=1);
                assert(!memcmp(&saved,&st,sizeof st) && !memcmp(actual,expected,sizeof actual));
            }
            SautiAacScalableState split=st;
            for(unsigned k=0;k<4;k++){
                SautiAacScalableSpan good=*span[k];
                for(unsigned fault=0;fault<5;fault++){
                    *span[k]=good;
                    switch(fault){
                    case 0: span[k]->bits--; break;
                    case 1: span[k]->bits++; span[k]->bytes=(span[k]->bits+7)/8; break;
                    case 2: span[k]->bytes--; break;
                    case 3: span[k]->data=NULL; break;
                    default: span[k]->bytes=SIZE_MAX; break;
                    }
                    assert(sauti_aac_scalable_ep1_classes(&split,&parts,&cfg,actual,NULL)!=1);
                    assert(!memcmp(&saved,&split,sizeof split) && !memcmp(actual,expected,sizeof actual));
                }
                *span[k]=good;
            }
            assert(sauti_aac_scalable_ep1_classes(&split,&parts,&cfg,actual,NULL)==1);
            float separate[2048];
            memcpy(separate,actual,sizeof separate);
            assert(sauti_aac_scalable_ep1_frame(&st,joined.bytes,nbytes(&joined),&cfg,actual,NULL)==1);
            assert(sauti_aac_scalable_er_decode(&ref,plain.bytes,nbytes(&plain),&cfg.base,expected,NULL)==1);
            assert(!memcmp(actual,separate,sizeof actual));
            assert(!memcmp(actual,expected,sizeof actual) && any_nonzero(actual,960));
        }
    }
    puts("PASS ER epConfig 1: joined and split stereo TNS, class boundaries, PCM and rollback");
}

static void er_layers(void){
    for(unsigned small=0;small<=1;small++)for(unsigned channels=1;channels<=2;channels++){
        SautiAacErScalableConfig cfg[8];
        Bits er[8]={0},plain[8]={0};
        const uint8_t *au[8],*reference[8];
        size_t sizes[8],lengths[8];
        for(unsigned i=0;i<8;i++){
            /* Each layer uses a different combination of resilience flags. */
            uint8_t asc[]={0xa2,(channels<<3)|(small<<2)|1,(i<<5)|(i<<2),0};
            SautiAacErScalableConfig tmp={0},saved=tmp;
            assert(sauti_aac_scalable_er_layer_config(asc,sizeof asc,i^1,&tmp,NULL)==-1);
            assert(!memcmp(&tmp,&saved,sizeof tmp));
            if(i)assert(sauti_aac_scalable_er_config(asc,sizeof asc,&tmp,NULL)==-1);
            assert(sauti_aac_scalable_er_layer_config(asc,sizeof asc,i,&cfg[i],NULL)==1);
            if(i)put(&er[i],6,1);
            else window_bits(&er[i],0,1,0);
            if(channels==2)put(&er[i],2,i?0:2);
            plain[i]=er[i];
            if(!i)for(unsigned c=0;c<channels;c++)head_tns(&plain[i],1,49,2-c);
            for(unsigned c=0;c<channels;c++){
                unsigned gain=156-3*i-7*c;
                scalable_body(&plain[i],0,1,gain);
                if(!i)put(&er[i],2,2);
                put(&er[i],8,gain);
                put(&er[i],cfg[i].vcb11?5:4,1);put(&er[i],5,1);
                if(cfg[i].rvlc){
                    put(&er[i],1,0);put(&er[i],8,gain);put(&er[i],9,1);put(&er[i],1,0);
                }else codeword(&er[i],0,60);
                if(cfg[i].hcr){put(&er[i],14,11);put(&er[i],6,11);}
                if(cfg[i].rvlc)put(&er[i],1,0);
                if(!i)tns_long(&er[i],49,2-c);
                codeword(&er[i],1,0);
            }
            au[i]=er[i].bytes;sizes[i]=nbytes(&er[i]);
            reference[i]=plain[i].bytes;lengths[i]=nbytes(&plain[i]);
        }
        for(unsigned count=1;count<=8;count++){
            SautiAacScalableState st,ref,saved;
            assert(sauti_aac_scalable_init(&st,channels,4,0));
            ref=st;
            float pcm[2048]={0},expected[2048]={0};
            for(unsigned frame=0;frame<3;frame++){
                memcpy(&saved,&st,sizeof saved);
                unsigned last=count-1;
                size_t full=sizes[last];
                for(size_t cut=0;cut<full;cut++){
                    sizes[last]=cut;
                    assert(sauti_aac_scalable_er_layers(&st,au,sizes,count,cfg,pcm,NULL)!=1);
                    assert(!memcmp(&saved,&st,sizeof st) && !memcmp(pcm,expected,sizeof pcm));
                }
                sizes[last]=full;
                cfg[last].base.frame960^=1;
                if(count>1)assert(!sauti_aac_scalable_er_layers(&st,au,sizes,count,cfg,pcm,NULL));
                cfg[last].base.frame960^=1;
                assert(!sauti_aac_scalable_er_layers(&st,au,sizes,9,cfg,pcm,NULL));
                assert(!memcmp(&saved,&st,sizeof st) && !memcmp(pcm,expected,sizeof pcm));
                assert(sauti_aac_scalable_er_layers(&st,au,sizes,count,cfg,pcm,NULL)==1);
                assert(sauti_aac_scalable_decode_layers(&ref,reference,lengths,count,&cfg[0].base,expected,NULL)==1);
                assert(!memcmp(pcm,expected,sizeof pcm) && any_nonzero(pcm,960));
            }
        }
    }
    puts("PASS ER epConfig 0: 1-8 layers, mixed tools, TNS and rollback");
}

int main(void) {
    er_layers();
    er_ep1_joined();
    er_hcr_split();
    er_rvlc_noise();
    er_rvlc_errors();
    er_vcb11_limits();
    er_base();
    explicit_rate_cases();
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
    mono_ltp();
    stereo_ltp();
    short_ltp();
    frame_960();
    frame_960_upper();
    frame_960_tns_upper();
    frame_960_tns_short_sfb5();
    frame_960_short_ltp();
    frame_960_short_ltp_upper();
    frame_960_tns_short_ltp();
    frame_960_ltp_upper();
    frame_960_tns_ltp();
    frame_960_tns_reference();
    frame_960_layers();
    frame_960_stack_tail();
    frame_960_stack8();
    frame_960_stack8_64();
    frame_960_stack8_24();
    frame_960_stack8_96();
    frame_960_stack8_tail();
    frame_960_stack8_64_tail();
    frame_960_stack8_24_tail();
    frame_960_long_ltp_stack();
    frame_960_long_ltp64_stack();
    frame_960_long_ltp24_stack();
    frame_960_long_ltp96_stack();
    frame_960_short_ltp_stack();
    frame_960_other_rates();
    frame_960_rate_tables();
    frame_960_tns_rates();
    frame_960_tns64();
    frame_960_tns8();
    frame_960_tns8_long();
    frame_960_ltp8();
    frame_960_fss8();
    frame_960_stack8_8k();
    frame_960_stack8_8k_tail();
    frame_960_ltp8_long();
    frame_960_ltp8_upper();
    frame_960_tns16();
    frame_960_tns16_short();
    frame_960_ltp16_short();
    frame_960_fss16();
    frame_960_fss64();
    frame_960_fss24();
    frame_960_fss96();
    frame_960_stack16();
    frame_960_stack16_tail();
    frame_960_ltp16_long();
    frame_960_ltp16_upper();
    frame_960_ltp16_tns();
    frame_960_ltp16_stack();
    frame_960_ltp8_stack();
    frame_960_ltp16_tns_stack();
    frame_960_ltp8_tns_stack();
    frame_960_ltp16_sfb39_stack();
    frame_960_ltp8_sfb39_stack();
    frame_960_short_ltp16_stack();
    frame_960_short_ltp8_stack();
    frame_960_short_ltp24_stack();
    frame_960_short_ltp96_stack();
    frame_960_short_ltp48_stack();
    frame_960_short_ltp12_stack();
    frame_960_short_ltp735_stack();
    frame_960_short_ltp16_b10_stack();
    frame_960_short_ltp8_b10_stack();
    frame_960_short_ltp24_b10_stack();
    frame_960_short_ltp44_b10_stack();
    frame_960_tns_stack();
    printf("PASS aac scalable one layer\n");
    return 0;
}
