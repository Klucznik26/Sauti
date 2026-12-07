/* ER TwinVQ (AOT 21) base layer. The fixtures are the AOT 7 access units in tests/data/twinvq/.
 * Their fields after the common header are shape, Bark envelope, gain, LSP. AOT 21 sends gain, LSP,
 * envelope, then the shape vectors (ISO/IEC 14496-3, the order in the reference BitUnPack). This test
 * rewrites that order and checks the PCM against the same reference waveforms. Two classes (epConfig 1)
 * split the rewritten frame at the shape vectors, each padded to a byte. Enhancement-layer PCM is not
 * compared here: there is no scalable reference waveform in the repository. */
#include "sauti_aac_twinvq.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
#include "sauti_aac_latm.h"
#include "sauti_aac_mp4.h"
#include "maktabasauti/maktabasauti.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;
#define CHECK(c, ...) do { if (!(c)) { g_failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { const char *name; unsigned rate_index, channels, block; } Fixture;
static const Fixture fixtures[] = {
    { "m22k", 7, 1, 1024 }, { "m12k", 9, 1, 1024 }, { "m8k", 11, 1, 1024 }, { "s44k", 4, 2, 1024 }, { "m88k_960", 1, 1, 960 }, { "m8k_960", 11, 1, 960 }, { "s24k", 6, 2, 1024 },
};

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); uint8_t *b; long len;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET); b = (uint8_t *)malloc((size_t)len + 1u);
    if (!b || fread(b, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(b); return NULL; }
    fclose(f); *n = (size_t)len; return b;
}
static size_t split(const uint8_t *d, size_t n, const uint8_t **au, size_t *len, size_t max) {
    size_t at = 0, k = 0;
    while (at + 4u <= n && k < max) {
        const size_t l = ((size_t)d[at] << 24) | ((size_t)d[at + 1] << 16) | ((size_t)d[at + 2] << 8) | d[at + 3];
        if (at + 4u + l > n) break;
        au[k] = d + at + 4u; len[k] = l; k++; at += 4u + l;
    }
    return k;
}
static double worst_step(const float *pcm, const int16_t *gold, size_t n) {
    double w = 0;
    for (size_t i = 0; i < n; i++) { if (!isfinite(pcm[i])) return INFINITY; const double e = fabs((double)pcm[i] * 32768.0 - (double)gold[i]); if (e > w) w = e; }
    return w;
}

typedef struct { const uint8_t *p; size_t nbits, pos; int bad; } Br;
static unsigned getb(Br *b, unsigned n) {
    unsigned v = 0;
    if (b->pos + n > b->nbits) { b->bad = 1; b->pos = b->nbits; return 0; }
    while (n--) { v = (v << 1) | ((b->p[b->pos >> 3] >> (7u - (b->pos & 7u))) & 1u); b->pos++; }
    return v;
}
static int bit_at(const uint8_t *p, size_t i) { return (p[i >> 3] >> (7u - (i & 7u))) & 1; }
static void bit_put(uint8_t *p, size_t i, int bit) {
    const uint8_t m = (uint8_t)(1u << (7u - (i & 7u)));
    if (bit) p[i >> 3] |= m; else p[i >> 3] &= (uint8_t)~m;
}
static void copy_bits(uint8_t *dst, size_t *at, const uint8_t *src, size_t from, size_t n) {
    for (size_t i = 0; i < n; i++) bit_put(dst, (*at)++, bit_at(src, from + i));
}

static int band_edge(unsigned rate_index, unsigned channels, unsigned block, size_t au_bytes, double *upper) {
    static const unsigned rates[13] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    if (rate_index > 12u || !channels || !block) return 0;
    const unsigned rate = rates[rate_index];
    const unsigned isampf = (unsigned)((int)((float)rate + 0.5f) / 1000);
    if (isampf < 4u) return 0;
    float brate = (float)(au_bytes * 8u);
    brate = brate * (float)rate / (float)block;
    const int ibps = (int)brate;
    const float bps = ((float)ibps - 0.0f) / (float)channels;
    float ftmp = (float)(block * channels) * bps;
    ftmp /= (float)rate; ftmp += 0.5f;
    int nbits_fr = (int)ftmp;
    nbits_fr = ((nbits_fr + 7) / 8) * 8;
    int bps_i = nbits_fr * (int)rate / (int)block / (int)channels;
    int up = (95 * bps_i) / (int)isampf;
    if (up > 100000) up = 100000;
    up *= 16384; up += 1562; up /= 3125;
    *upper = (double)up / 16384.0 / 32.0;
    return *upper > 0.0 && *upper <= 1.0;
}

/* Locate the four reordered groups. Returns 0 when the header does not parse. */
static int groups_of(const Fixture *fx, const uint8_t *au, size_t length,
                     size_t *prefix, size_t *shape, size_t *env, size_t *gain, size_t *lsp) {
    double upper;
    if (!band_edge(fx->rate_index, fx->channels, fx->block, length, &upper)) return 0;
    Br br = {au, length * 8u, 0, 0};
    const unsigned ws = getb(&br, 2), ch = fx->channels, block = fx->block, longf = ws != 2u;
    (void)getb(&br, 1);
    const unsigned idx = SAUTI_AAC_IDX(fx->rate_index, block == 960u ? SAUTI_AAC_LAYOUT_960 : SAUTI_AAC_LAYOUT_1024);
    const uint16_t *off = NULL; unsigned nb = 0;
    if (!sauti_aac_band_offsets(idx, longf ? 0u : 1u, &off, &nb)) return 0;
    float ft = (float)upper; ft *= (float)(longf ? block : block / 8u);
    const unsigned max_line = (unsigned)(int)ft;
    unsigned sb_ind = 1, max_sfb;
    for (unsigned sb = 1; sb <= nb && off[sb] < max_line; sb++) sb_ind = sb + 1u;
    max_sfb = sb_ind > nb ? nb : sb_ind;
    if (ch > 1u) {
        const unsigned ms = getb(&br, 2);
        if (ms == 1u) {
            unsigned ng = 1, glen[8] = {1};
            if (!longf) {
                const unsigned group = getb(&br, 7);
                unsigned rl = 1; ng = 0;
                for (unsigned m = 0; m < 7u; m++) { if (((group >> (6u - m)) & 1u) == 0u) { glen[ng++] = rl; rl = 0; } rl++; }
                glen[ng++] = rl;
            }
            unsigned win = 0;
            for (unsigned g = 0; g < ng; g++) {
                for (unsigned sfb = 0; sfb < max_sfb; sfb++) (void)getb(&br, 1);
                win += glen[g];
            }
            (void)win;
        }
    }
    for (unsigned c = 0; c < ch; c++) {
        const unsigned used = getb(&br, 1);
        if (used) {
            (void)getb(&br, 11); (void)getb(&br, 3);
            if (longf) {
                const unsigned last = (max_sfb < 40u ? max_sfb : 40u) + 1u;
                for (unsigned i = 1; i < last; i++) (void)getb(&br, 1);
            } else {
                for (unsigned i = 0; i < 8u; i++) if (getb(&br, 1) && getb(&br, 1)) (void)getb(&br, 5);
            }
        }
        if (getb(&br, 1)) {
            const unsigned nsub = longf ? 1u : 8u;
            for (unsigned w = 0; w < nsub; w++) {
                const unsigned nbits = longf ? 2u : 1u;
                const unsigned nfilt = getb(&br, nbits);
                if (!nfilt) continue;
                const unsigned coef_res = getb(&br, 1) + 3u;
                for (unsigned f = 0; f < nfilt; f++) {
                    (void)getb(&br, longf ? 6u : 4u);
                    const unsigned order = getb(&br, longf ? 5u : 3u);
                    if (!order) continue;
                    const unsigned compress = (getb(&br, 1), getb(&br, 1));
                    const unsigned res2 = coef_res - compress;
                    if (res2 < 2u || res2 > 4u) return 0;
                    for (unsigned k = 0; k < order; k++) (void)getb(&br, res2);
                }
            }
        }
    }
    if (br.bad || br.pos >= br.nbits) return 0;
    unsigned avail = (unsigned)(br.nbits - br.pos), vq = avail, pitch_q = 0, bandlimit;
    if (longf) {
        bandlimit = getb(&br, 1); pitch_q = getb(&br, 1); (void)getb(&br, 1);
        const unsigned side = (19u + 9u + (6u * 7u + 1u)) * ch + 3u;
        if (vq <= side) return 0;
        vq -= side;
        if (pitch_q) { const unsigned pb = (28u + 8u + 7u) * ch; if (vq <= pb) return 0; vq -= pb; }
    } else {
        bandlimit = getb(&br, 1);
        const unsigned side = (19u + (9u + 4u * 8u)) * ch + 1u;
        if (vq <= side) return 0;
        vq -= side;
    }
    if (bandlimit == 1u) { const unsigned bb = 3u * ch; if (vq <= bb) return 0; vq -= bb; }
    for (unsigned c = 0; c < ch; c++) if (bandlimit == 1u) { (void)getb(&br, 2); (void)getb(&br, 1); }
    if (longf && pitch_q) {
        const unsigned nd = 2u * ch;
        unsigned bits[8], len[8];
        for (unsigned i = 0; i < nd; i++) { bits[i] = (28u * ch + nd - 1u - i) / nd; len[i] = (20u * ch + nd - 1u - i) / nd; (void)len[i]; }
        for (unsigned i = 0; i < nd; i++) { (void)getb(&br, (bits[i] + 1u) / 2u); (void)getb(&br, bits[i] / 2u); }
        for (unsigned c = 0; c < ch; c++) { (void)getb(&br, 8); (void)getb(&br, 7); }
    }
    if (br.bad) return 0;
    *prefix = br.pos;
    *shape = vq;
    *env = longf ? (6u * 7u + 1u) * ch : 0u;
    *gain = longf ? 9u * ch : (9u + 4u * 8u) * ch;
    *lsp = 19u * ch;
    if (*prefix + *shape + *env + *gain + *lsp > br.nbits) return 0;
    return 1;
}

static int rewrite(const uint8_t *au, size_t length, size_t prefix, size_t shape, size_t env, size_t gain, size_t lsp, uint8_t *out) {
    const size_t nbits = length * 8u;
    size_t at = 0;
    memset(out, 0, length);
    copy_bits(out, &at, au, 0, prefix);
    copy_bits(out, &at, au, prefix + shape + env, gain);
    copy_bits(out, &at, au, prefix + shape + env + gain, lsp);
    copy_bits(out, &at, au, prefix + shape, env);
    copy_bits(out, &at, au, prefix, shape);
    if (prefix + shape + env + gain + lsp < nbits) copy_bits(out, &at, au, prefix + shape + env + gain + lsp, nbits - (prefix + shape + env + gain + lsp));
    return at == nbits;
}

static void put_class(uint8_t *dst, size_t nbytes, const uint8_t *src, size_t from, size_t nbits) {
    size_t at = 0;
    memset(dst, 0, nbytes);
    copy_bits(dst, &at, src, from, nbits);
}

static void test_reorder(void) {
    for (size_t f = 0; f < sizeof fixtures / sizeof fixtures[0]; f++) {
        char path[256]; size_t na, ng, nau; const uint8_t *au[64]; size_t len[64];
        const Fixture *x = &fixtures[f];
        snprintf(path, sizeof path, "tests/data/twinvq/twinvq_%s.aus", x->name);
        uint8_t *aus = slurp(path, &na);
        snprintf(path, sizeof path, "tests/data/twinvq/twinvq_%s.s16", x->name);
        int16_t *gold = (int16_t *)slurp(path, &ng);
        if (!aus || !gold) { CHECK(0, "%s: fixtures missing", x->name); free(aus); free(gold); continue; }
        nau = split(aus, na, au, len, 64);
        const size_t per = (size_t)x->block * x->channels;
        CHECK(nau && nau * per * 2u == ng, "%s: fixture size", x->name);
        SautiAacTwinVq *er = sauti_aac_twinvq_new(x->rate_index, x->channels, x->block, len[0]);
        SautiAacTwinVq *two = NULL;
        float *pcm = (float *)malloc(per * sizeof(float));
        uint8_t *rew = (uint8_t *)malloc(len[0] > 16u ? len[0] : 16u);
        double worst = 0, worst2 = 0;
        unsigned classes = 0;
        CHECK(er && pcm && rew, "%s: setup", x->name);
        if (er) sauti_aac_twinvq_set_er(er);
        for (size_t k = 0; er && k < nau; k++) {
            size_t prefix, shape, env, gain, lsp;
            SautiAacReason why;
            if (len[k] > len[0]) { uint8_t *bigger = (uint8_t *)realloc(rew, len[k]); if (!bigger) { CHECK(0, "realloc"); break; } rew = bigger; }
            CHECK(groups_of(x, au[k], len[k], &prefix, &shape, &env, &gain, &lsp), "%s: unit %zu header", x->name, k);
            CHECK(rewrite(au[k], len[k], prefix, shape, env, gain, lsp, rew), "%s: unit %zu rewrite", x->name, k);
            if (!sauti_aac_twinvq_decode(er, rew, len[k], pcm, &why)) { CHECK(0, "%s: ER unit %zu refused (%d)", x->name, k, (int)why); break; }
            { const double w = worst_step(pcm, gold + k * per, per); if (w > worst) worst = w; CHECK(w <= 0.502, "%s: ER unit %zu differs by %.3f steps", x->name, k, w); }
            {
                const size_t shape_at = prefix + gain + lsp + env;
                const size_t n0 = (shape_at + 7u) / 8u, n1 = (shape + 7u) / 8u;
                uint8_t *c0 = (uint8_t *)malloc(n0 + n1 + 2u), *c1 = c0 + n0;
                size_t merged;
                if (!c0) { CHECK(0, "class alloc"); break; }
                put_class(c0, n0, rew, 0, shape_at);
                put_class(c1, n1, rew, shape_at, shape);
                merged = sauti_aac_twinvq_frame_bytes_classes(x->rate_index, x->channels, x->block, c0, n0, c1, n1);
                if (k == 0) {
                    CHECK(merged == len[0], "%s: two-class merged size %zu, frame is %zu", x->name, merged, len[0]);
                    if (merged) { two = sauti_aac_twinvq_new(x->rate_index, x->channels, x->block, merged); if (two) sauti_aac_twinvq_set_er(two); }
                    CHECK(two != NULL, "%s: two-class decoder", x->name);
                }
                if (two && merged == len[0]) {
                    SautiAacTwinVqUnit u = {c0, n0, c1, n1};
                    if (!sauti_aac_twinvq_decode_layers(two, &u, 1u, pcm, &why)) CHECK(0, "%s: two-class unit %zu refused", x->name, k);
                    else { const double w = worst_step(pcm, gold + k * per, per); if (w > worst2) worst2 = w; CHECK(w <= 0.502, "%s: two-class unit %zu differs by %.3f steps", x->name, k, w); classes++; }
                }
                free(c0);
            }
        }
        printf("ER TwinVQ %-9s %zu units: one buffer %.4f step, two classes %u frames %.4f step\n", x->name, nau, worst, classes, worst2);
        sauti_aac_twinvq_free(er); sauti_aac_twinvq_free(two); free(pcm); free(rew); free(aus); free(gold);
    }
}

static void test_refusals(void) {
    SautiAacReason why = SAUTI_AAC_REASON_OK;
    SautiAacTwinVq *plain = sauti_aac_twinvq_new(7, 1, 1024, 94);
    SautiAacTwinVq *stereo = sauti_aac_twinvq_new(4, 2, 1024, 160);
    CHECK(plain && stereo, "construct");
    CHECK(!sauti_aac_twinvq_add_layer(plain, 40), "layer before ER mode");
    sauti_aac_twinvq_set_er(stereo);
    CHECK(!sauti_aac_twinvq_add_layer(stereo, 40), "stereo enhancement layer");
    sauti_aac_twinvq_set_er(plain);
    CHECK(!sauti_aac_twinvq_add_layer(plain, 4), "layer shorter than the side information");
    CHECK(!sauti_aac_twinvq_add_layer(NULL, 40) && !sauti_aac_twinvq_decode_layers(plain, NULL, 1, NULL, &why), "missing arguments");
    CHECK(sauti_aac_twinvq_layer_bytes_classes(NULL, 10) == 0, "missing base");
    { const uint8_t longw = 0x00, shortw = 0x80;
      CHECK(sauti_aac_twinvq_layer_bytes_classes(&longw, 10) == (72u + 80u) / 8u, "long layer size");
      CHECK(sauti_aac_twinvq_layer_bytes_classes(&shortw, 10) == (61u + 80u) / 8u, "short layer size"); }
    {
        size_t na; const uint8_t *au[8]; size_t len[8];
        uint8_t *aus = slurp("tests/data/twinvq/twinvq_m22k.aus", &na);
        CHECK(aus && split(aus, na, au, len, 8) >= 3u, "m22k");
        if (aus) {
            size_t prefix, shape, env, gain, lsp;
            uint8_t *rew = (uint8_t *)calloc(1, len[0]);
            SautiAacTwinVq *a, *b; float pcm[1024], pcm2[1024];
            const Fixture fx = {"m22k", 7, 1, 1024};
            CHECK(groups_of(&fx, au[0], len[0], &prefix, &shape, &env, &gain, &lsp) && rewrite(au[0], len[0], prefix, shape, env, gain, lsp, rew), "rewrite 0");
            a = sauti_aac_twinvq_new(7, 1, 1024, len[0]);
            sauti_aac_twinvq_set_er(a);
            CHECK(sauti_aac_twinvq_decode(a, rew, len[0], pcm, &why), "warm");
            b = sauti_aac_twinvq_dup(a);
            CHECK(b && !sauti_aac_twinvq_decode(a, rew, 3u, pcm2, &why), "short unit refused");
            CHECK(groups_of(&fx, au[1], len[1], &prefix, &shape, &env, &gain, &lsp) && rewrite(au[1], len[1], prefix, shape, env, gain, lsp, rew), "rewrite 1");
            CHECK(sauti_aac_twinvq_decode(a, rew, len[1], pcm, &why) && sauti_aac_twinvq_decode(b, rew, len[1], pcm2, &why), "continue");
            CHECK(memcmp(pcm, pcm2, sizeof pcm) == 0, "refused unit changed the state");
            sauti_aac_twinvq_free(a); sauti_aac_twinvq_free(b); free(rew);
        }
        free(aus);
    }
    {
        int accepted = 0;
        for (size_t n = 16; n <= 400; n++) if (sauti_aac_twinvq_add_layer(plain, n)) { accepted = (int)n; break; }
        CHECK(accepted, "a mono enhancement layer is announced");
        if (accepted) {
            size_t na; const uint8_t *au[4]; size_t len[4];
            uint8_t *aus = slurp("tests/data/twinvq/twinvq_m22k.aus", &na);
            uint8_t *bad = (uint8_t *)calloc((size_t)accepted, 1u);
            if (aus && bad && split(aus, na, au, len, 4) >= 2u) {
                size_t prefix, shape, env, gain, lsp;
                uint8_t *rew = (uint8_t *)calloc(1, len[0]);
                SautiAacTwinVq *a, *b; float pcm[1024], pcm2[1024];
                const Fixture fx = {"m22k", 7, 1, 1024};
                SautiAacTwinVqUnit u[2];
                CHECK(groups_of(&fx, au[0], len[0], &prefix, &shape, &env, &gain, &lsp) && rewrite(au[0], len[0], prefix, shape, env, gain, lsp, rew), "layer warm rewrite");
                a = sauti_aac_twinvq_new(7, 1, 1024, len[0]);
                sauti_aac_twinvq_set_er(a);
                CHECK(sauti_aac_twinvq_add_layer(a, (size_t)accepted), "layer on a fresh decoder");
                CHECK(sauti_aac_twinvq_decode(a, rew, len[0], pcm, &why), "base before a bad layer");
                b = sauti_aac_twinvq_dup(a);
                u[0] = (SautiAacTwinVqUnit){rew, len[0], NULL, 0};
                u[1] = (SautiAacTwinVqUnit){bad, 3u, NULL, 0};
                CHECK(!sauti_aac_twinvq_decode_layers(a, u, 2u, pcm2, &why), "short enhancement layer refused");
                CHECK(groups_of(&fx, au[1], len[1], &prefix, &shape, &env, &gain, &lsp) && rewrite(au[1], len[1], prefix, shape, env, gain, lsp, rew), "layer continue rewrite");
                CHECK(sauti_aac_twinvq_decode(a, rew, len[1], pcm, &why) && sauti_aac_twinvq_decode(b, rew, len[1], pcm2, &why), "continue after a refused layer");
                CHECK(memcmp(pcm, pcm2, sizeof pcm) == 0, "refused layer changed the base state");
                u[0] = (SautiAacTwinVqUnit){rew, len[1], NULL, 0};
                u[1] = (SautiAacTwinVqUnit){bad, (size_t)accepted, NULL, 0};
                if (sauti_aac_twinvq_decode_layers(a, u, 2u, pcm2, &why)) {
                    for (unsigned i = 0; i < 1024u; i++) CHECK(isfinite(pcm2[i]), "layer pcm");
                }
                sauti_aac_twinvq_free(a); sauti_aac_twinvq_free(b); free(rew);
            } else CHECK(0, "layer fixture");
            free(aus); free(bad);
        }
        printf("ER TwinVQ enhancement layer announced at %d bytes; an empty layer does not change the base\n", accepted);
    }
    sauti_aac_twinvq_free(plain); sauti_aac_twinvq_free(stereo);
    printf("ER TwinVQ refusals: short units, stereo layers and class sizes\n");
}

static unsigned fixture_rate(unsigned index) {
    static const unsigned rates[13] = {96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    return index < 13u ? rates[index] : 0u;
}
static void bits_put(uint8_t *p, size_t *at, unsigned n, unsigned v) {
    for (unsigned i = n; i > 0u; i--) {
        if ((v >> (i - 1u)) & 1u) p[*at / 8u] |= (uint8_t)(0x80u >> (*at % 8u));
        (*at)++;
    }
}
static size_t asc21(uint8_t *p, size_t cap, unsigned rate_index, unsigned rate, unsigned channels, unsigned frame960, unsigned depends, unsigned extension, unsigned ep) {
    size_t at = 0;
    if (cap < 8u) return 0;
    memset(p, 0, cap);
    bits_put(p, &at, 5, 21);
    if (rate) { bits_put(p, &at, 4, 15); bits_put(p, &at, 24, rate); }
    else bits_put(p, &at, 4, rate_index);
    bits_put(p, &at, 4, channels);
    bits_put(p, &at, 1, frame960);
    bits_put(p, &at, 1, depends);
    if (depends) bits_put(p, &at, 14, 0);
    bits_put(p, &at, 1, extension);
    if (extension) bits_put(p, &at, 1, 0);
    bits_put(p, &at, 2, ep);
    return (at + 7u) / 8u;
}

typedef struct { uint8_t *b; size_t n, cap; } Wr;
static int wr_need(Wr *w, size_t add) {
    if (w->n + add <= w->cap) return 1;
    size_t c = w->cap ? w->cap : 4096u;
    while (c < w->n + add) c *= 2u;
    uint8_t *p = (uint8_t *)realloc(w->b, c);
    if (!p) return 0;
    w->b = p; w->cap = c; return 1;
}
static int wr8(Wr *w, unsigned v) { if (!wr_need(w, 1)) return 0; w->b[w->n++] = (uint8_t)v; return 1; }
static int wr16(Wr *w, unsigned v) { return wr8(w, v >> 8) && wr8(w, v); }
static int wr32(Wr *w, uint32_t v) { return wr16(w, v >> 16) && wr16(w, v & 0xffffu); }
static int wrraw(Wr *w, const void *p, size_t n) { if (!wr_need(w, n)) return 0; memcpy(w->b + w->n, p, n); w->n += n; return 1; }
static size_t wr_open(Wr *w, const char *type) { size_t at = w->n; if (!wr32(w, 0) || !wrraw(w, type, 4)) return (size_t)-1; return at; }
static void wr_close(Wr *w, size_t at) {
    uint32_t sz = (uint32_t)(w->n - at);
    w->b[at] = (uint8_t)(sz >> 24); w->b[at + 1] = (uint8_t)(sz >> 16); w->b[at + 2] = (uint8_t)(sz >> 8); w->b[at + 3] = (uint8_t)sz;
}
static uint8_t *build_mp4(const Fixture *fx, const uint8_t *const *au, const size_t *len, size_t nau, unsigned ep, size_t *out_n) {
    Wr w = {0}; uint8_t asc[8]; size_t asc_len, stco_at = 0, payload = 0;
    const unsigned rate = fixture_rate(fx->rate_index);
    asc_len = asc21(asc, sizeof asc, fx->rate_index, 0, fx->channels, fx->block == 960u, 0, 0, ep);
    if (ep > 1u || asc_len != 3u || !rate || !nau) return NULL;
    size_t ft = wr_open(&w, "ftyp"); if (ft == (size_t)-1 || !wrraw(&w, "M4A ", 4) || !wr32(&w, 0) || !wrraw(&w, "M4A mp42isom", 12)) goto bad; wr_close(&w, ft);
    size_t moov = wr_open(&w, "moov"); if (moov == (size_t)-1) goto bad;
    { size_t mv = wr_open(&w, "mvhd"); if (mv == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 1000) || !wr32(&w, 1000) || !wr32(&w, 0x10000) || !wr16(&w, 0x100)) goto bad;
      for (int i = 0; i < 10; i++) { if (!wr32(&w, 0)) goto bad; } if (!wr32(&w, 0) || !wr32(&w, 2)) goto bad; wr_close(&w, mv); }
    size_t trak = wr_open(&w, "trak"); if (trak == (size_t)-1) goto bad;
    size_t mdia = wr_open(&w, "mdia"); if (mdia == (size_t)-1) goto bad;
    { size_t md = wr_open(&w, "mdhd"); if (md == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, rate) || !wr32(&w, (uint32_t)(nau * fx->block)) || !wr32(&w, 0)) goto bad; wr_close(&w, md); }
    { size_t h = wr_open(&w, "hdlr"); if (h == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 0) || !wrraw(&w, "soun", 4)) goto bad; for (int i = 0; i < 13; i++) { if (!wr8(&w, 0)) goto bad; } wr_close(&w, h); }
    size_t minf = wr_open(&w, "minf"); if (minf == (size_t)-1) goto bad;
    size_t stbl = wr_open(&w, "stbl"); if (stbl == (size_t)-1) goto bad;
    { size_t sd = wr_open(&w, "stsd"); if (sd == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 1)) goto bad;
      size_t en = wr_open(&w, "mp4a"); if (en == (size_t)-1) goto bad;
      for (int i = 0; i < 6; i++) { if (!wr8(&w, 0)) goto bad; }
      if (!wr16(&w, 1) || !wr16(&w, 0) || !wr16(&w, 0) || !wr32(&w, 0) || !wr16(&w, fx->channels) || !wr16(&w, 16) || !wr16(&w, 0) || !wr16(&w, 0) || !wr32(&w, rate > 65535u ? 0u : rate << 16)) goto bad;
      size_t es = wr_open(&w, "esds"); if (es == (size_t)-1 || !wr32(&w, 0)) goto bad;
      if (!wr8(&w, 0x03) || !wr8(&w, (unsigned)(23u + asc_len)) || !wr16(&w, 0) || !wr8(&w, 0)) goto bad;
      if (!wr8(&w, 0x04) || !wr8(&w, (unsigned)(15u + asc_len)) || !wr8(&w, 0x40) || !wr8(&w, 0x15) || !wr8(&w, 0) || !wr16(&w, 0) || !wr32(&w, 0) || !wr32(&w, 0)) goto bad;
      if (!wr8(&w, 0x05) || !wr8(&w, (unsigned)asc_len) || !wrraw(&w, asc, asc_len) || !wr8(&w, 0x06) || !wr8(&w, 1) || !wr8(&w, 2)) goto bad;
      wr_close(&w, es); wr_close(&w, en); wr_close(&w, sd); }
    { size_t sz = wr_open(&w, "stsz"); if (sz == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, (uint32_t)nau)) goto bad;
      for (size_t i = 0; i < nau; i++) { if (!wr32(&w, (uint32_t)len[i])) goto bad; } wr_close(&w, sz); }
    { size_t sc = wr_open(&w, "stsc"); if (sc == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 1) || !wr32(&w, 1) || !wr32(&w, (uint32_t)nau) || !wr32(&w, 1)) goto bad; wr_close(&w, sc); }
    { size_t co = wr_open(&w, "stco"); if (co == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 1)) goto bad; stco_at = w.n; if (!wr32(&w, 0)) goto bad; wr_close(&w, co); }
    wr_close(&w, stbl); wr_close(&w, minf); wr_close(&w, mdia); wr_close(&w, trak); wr_close(&w, moov);
    { size_t md = wr_open(&w, "mdat"); if (md == (size_t)-1) goto bad; payload = w.n;
      for (size_t i = 0; i < nau; i++) { if (!wrraw(&w, au[i], len[i])) goto bad; } wr_close(&w, md); }
    if (stco_at + 4u > w.n) goto bad;
    w.b[stco_at] = (uint8_t)(payload >> 24); w.b[stco_at + 1] = (uint8_t)(payload >> 16); w.b[stco_at + 2] = (uint8_t)(payload >> 8); w.b[stco_at + 3] = (uint8_t)payload;
    *out_n = w.n; return w.b;
bad:
    free(w.b); return NULL;
}
static int wr_tkhd(Wr *w, uint32_t id) {
    size_t t = wr_open(w, "tkhd");
    if (t == (size_t)-1 || !wr32(w, 3) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, id) || !wr32(w, 0) || !wr32(w, 0)) return 0;
    if (!wr32(w, 0) || !wr32(w, 0) || !wr16(w, 0) || !wr16(w, 0) || !wr16(w, 0x100) || !wr16(w, 0)) return 0;
    if (!wr32(w, 0x00010000) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, 0x00010000) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, 0x40000000)) return 0;
    if (!wr32(w, 0) || !wr32(w, 0)) return 0;
    wr_close(w, t);
    return 1;
}
static int wr_dpnd(Wr *w, uint32_t id) {
    size_t t = wr_open(w, "tref"), d;
    if (t == (size_t)-1) return 0;
    d = wr_open(w, "dpnd");
    if (d == (size_t)-1 || !wr32(w, id)) return 0;
    wr_close(w, d); wr_close(w, t);
    return 1;
}
static int wr_aac_trak(Wr *w, uint32_t id, uint32_t depends_on, const Fixture *fx, const uint8_t *asc, size_t asc_len, const size_t *sizes, size_t nau, size_t *stco_at) {
    const unsigned rate = fixture_rate(fx->rate_index);
    size_t trak = wr_open(w, "trak"), mdia, minf, stbl;
    if (trak == (size_t)-1 || !wr_tkhd(w, id)) return 0;
    if (depends_on && !wr_dpnd(w, depends_on)) return 0;
    mdia = wr_open(w, "mdia");
    if (mdia == (size_t)-1) return 0;
    { size_t md = wr_open(w, "mdhd");
      const uint32_t dur = sizes ? (uint32_t)(nau * fx->block) : 0u;
      if (md == (size_t)-1 || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, rate) || !wr32(w, dur) || !wr32(w, 0)) return 0;
      wr_close(w, md); }
    { size_t h = wr_open(w, "hdlr");
      if (h == (size_t)-1 || !wr32(w, 0) || !wr32(w, 0) || !wrraw(w, "soun", 4)) return 0;
      for (int i = 0; i < 13; i++) { if (!wr8(w, 0)) return 0; }
      wr_close(w, h); }
    minf = wr_open(w, "minf");
    if (minf == (size_t)-1) return 0;
    stbl = wr_open(w, "stbl");
    if (stbl == (size_t)-1) return 0;
    { size_t sd = wr_open(w, "stsd");
      if (sd == (size_t)-1 || !wr32(w, 0) || !wr32(w, 1)) return 0;
      size_t en = wr_open(w, "mp4a");
      if (en == (size_t)-1) return 0;
      for (int i = 0; i < 6; i++) { if (!wr8(w, 0)) return 0; }
      if (!wr16(w, 1) || !wr16(w, 0) || !wr16(w, 0) || !wr32(w, 0) || !wr16(w, fx->channels) || !wr16(w, 16) || !wr16(w, 0) || !wr16(w, 0) || !wr32(w, rate > 65535u ? 0u : rate << 16)) return 0;
      size_t es = wr_open(w, "esds");
      if (es == (size_t)-1 || !wr32(w, 0)) return 0;
      if (!wr8(w, 0x03) || !wr8(w, (unsigned)(23u + asc_len)) || !wr16(w, 0) || !wr8(w, 0)) return 0;
      if (!wr8(w, 0x04) || !wr8(w, (unsigned)(15u + asc_len)) || !wr8(w, 0x40) || !wr8(w, 0x15) || !wr8(w, 0) || !wr16(w, 0) || !wr32(w, 0) || !wr32(w, 0)) return 0;
      if (!wr8(w, 0x05) || !wr8(w, (unsigned)asc_len) || !wrraw(w, asc, asc_len) || !wr8(w, 0x06) || !wr8(w, 1) || !wr8(w, 2)) return 0;
      wr_close(w, es); wr_close(w, en); wr_close(w, sd); }
    { size_t sz = wr_open(w, "stsz");
      if (sz == (size_t)-1 || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, sizes ? (uint32_t)nau : 0u)) return 0;
      if (sizes) { for (size_t i = 0; i < nau; i++) { if (!wr32(w, (uint32_t)sizes[i])) return 0; } }
      wr_close(w, sz); }
    { size_t sc = wr_open(w, "stsc");
      if (sizes) { if (sc == (size_t)-1 || !wr32(w, 0) || !wr32(w, 1) || !wr32(w, 1) || !wr32(w, (uint32_t)nau) || !wr32(w, 1)) return 0; }
      else if (sc == (size_t)-1 || !wr32(w, 0) || !wr32(w, 0)) return 0;
      wr_close(w, sc); }
    { size_t co = wr_open(w, "stco");
      if (sizes) {
          if (co == (size_t)-1 || !wr32(w, 0) || !wr32(w, 1) || !stco_at) return 0;
          *stco_at = w->n;
          if (!wr32(w, 0)) return 0;
      } else if (co == (size_t)-1 || !wr32(w, 0) || !wr32(w, 0)) return 0;
      wr_close(w, co); }
    wr_close(w, stbl); wr_close(w, minf); wr_close(w, mdia); wr_close(w, trak);
    return 1;
}
/* dep 1: shape track depends on track 1. 0: neither. 2: both depend on track 1. 99: shape depends on track 99. short_shape drops the last shape sample. */
static uint8_t *build_mp4_ep1(const Fixture *fx, const uint8_t *const *c0, const size_t *n0, const uint8_t *const *c1, const size_t *n1, size_t nau, unsigned dep, int short_shape, size_t *out_n) {
    Wr w = {0}; uint8_t asc[8]; size_t asc_len, stco0 = 0, stco1 = 0, payload0, payload1;
    const unsigned rate = fixture_rate(fx->rate_index);
    const size_t shape_n = short_shape ? nau - 1u : nau;
    const uint32_t base_dep = dep == 2u ? 1u : 0u;
    const uint32_t shape_dep = (dep == 1u || dep == 2u) ? 1u : (dep == 99u ? 99u : 0u);
    asc_len = asc21(asc, sizeof asc, fx->rate_index, 0, fx->channels, fx->block == 960u, 0, 0, 1);
    if (asc_len != 3u || !rate || !nau || (short_shape && nau < 2u)) return NULL;
    { size_t ft = wr_open(&w, "ftyp"); if (ft == (size_t)-1 || !wrraw(&w, "M4A ", 4) || !wr32(&w, 0) || !wrraw(&w, "M4A mp42isom", 12)) goto bad; wr_close(&w, ft); }
    { size_t moov = wr_open(&w, "moov"); if (moov == (size_t)-1) goto bad;
      { size_t mv = wr_open(&w, "mvhd"); if (mv == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 1000) || !wr32(&w, 1000) || !wr32(&w, 0x10000) || !wr16(&w, 0x100)) goto bad;
        for (int i = 0; i < 10; i++) { if (!wr32(&w, 0)) goto bad; } if (!wr32(&w, 0) || !wr32(&w, 3)) goto bad; wr_close(&w, mv); }
      if (!wr_aac_trak(&w, 1, base_dep, fx, asc, asc_len, n0, nau, &stco0)) goto bad;
      if (!wr_aac_trak(&w, 2, shape_dep, fx, asc, asc_len, n1, shape_n, &stco1)) goto bad;
      wr_close(&w, moov); }
    { size_t md = wr_open(&w, "mdat"); if (md == (size_t)-1) goto bad; payload0 = w.n;
      for (size_t i = 0; i < nau; i++) { if (!wrraw(&w, c0[i], n0[i])) goto bad; }
      payload1 = w.n;
      for (size_t i = 0; i < shape_n; i++) { if (!wrraw(&w, c1[i], n1[i])) goto bad; }
      wr_close(&w, md); }
    if (stco0 + 4u > w.n || stco1 + 4u > w.n) goto bad;
    w.b[stco0] = (uint8_t)(payload0 >> 24); w.b[stco0 + 1] = (uint8_t)(payload0 >> 16); w.b[stco0 + 2] = (uint8_t)(payload0 >> 8); w.b[stco0 + 3] = (uint8_t)payload0;
    w.b[stco1] = (uint8_t)(payload1 >> 24); w.b[stco1 + 1] = (uint8_t)(payload1 >> 16); w.b[stco1 + 2] = (uint8_t)(payload1 >> 8); w.b[stco1 + 3] = (uint8_t)payload1;
    *out_n = w.n; return w.b;
bad:
    free(w.b); return NULL;
}
/* One moof carries both classes, or only class 0 when with_shape is 0. data_offset is from the first byte of moof. */
static int wr_traf(Wr *w, uint32_t track, uint32_t data_off, const size_t *sz, size_t from, size_t to) {
    size_t traf = wr_open(w, "traf"), tf, tr;
    if (traf == (size_t)-1) return 0;
    tf = wr_open(w, "tfhd");
    if (tf == (size_t)-1 || !wr32(w, 0) || !wr32(w, track)) return 0;
    wr_close(w, tf);
    tr = wr_open(w, "trun");
    if (tr == (size_t)-1 || !wr32(w, 0x201u) || !wr32(w, (uint32_t)(to - from)) || !wr32(w, data_off)) return 0;
    for (size_t i = from; i < to; i++) { if (!wr32(w, (uint32_t)sz[i])) return 0; }
    wr_close(w, tr);
    wr_close(w, traf);
    return 1;
}
static int wr_fragment(Wr *w, uint32_t seq, const uint8_t *const *c0, const size_t *n0, const uint8_t *const *c1, const size_t *n1, size_t from, size_t to, int with_shape, int shape_first, int split_mdat) {
    const size_t nA = to - from, nB = with_shape ? nA : 0u;
    size_t sumA = 0, sumB = 0, moof_at, moof_size;
    for (size_t i = from; i < to; i++) { sumA += n0[i]; if (with_shape) sumB += n1[i]; }
    shape_first = shape_first && with_shape;
    const size_t gap = split_mdat && with_shape ? 20u : 0u; /* free(12) + second mdat header(8) */
    moof_size = 68u + nA * 4u + (nB ? 44u + nB * 4u : 0u);
    moof_at = wr_open(w, "moof");
    if (moof_at == (size_t)-1) return 0;
    { size_t mf = wr_open(w, "mfhd");
      if (mf == (size_t)-1 || !wr32(w, 0) || !wr32(w, seq)) return 0;
      wr_close(w, mf); }
    if (!wr_traf(w, 1u, (uint32_t)(moof_size + 8u + (shape_first ? sumB + gap : 0)), n0, from, to)) return 0;
    if (nB && !wr_traf(w, 2u, (uint32_t)(moof_size + 8u + (shape_first ? 0 : sumA + gap)), n1, from, to)) return 0;
    wr_close(w, moof_at);
    if (w->n < moof_at || w->n - moof_at != moof_size) return 0;
    { size_t md = wr_open(w, "mdat");
      if (md == (size_t)-1) return 0;
      for (size_t i = from; i < to; i++) {
          if (!wrraw(w, shape_first ? c1[i] : c0[i], shape_first ? n1[i] : n0[i])) return 0;
      }
      if (gap) {
          wr_close(w, md);
          size_t fr = wr_open(w, "free");
          if (fr == (size_t)-1 || !wr32(w, 0x12345678u)) return 0;
          wr_close(w, fr);
          md = wr_open(w, "mdat");
          if (md == (size_t)-1) return 0;
      }
      if (nB) { for (size_t i = from; i < to; i++) {
          if (!wrraw(w, shape_first ? c0[i] : c1[i], shape_first ? n0[i] : n1[i])) return 0;
      } }
      wr_close(w, md); }
    return 1;
}
/* Several AUs per moof, one run per class/AU. Track order stays 0/1;
 * data offsets independently describe physical class order. */
static int wr_interleaved_fragment(Wr *w,uint32_t seq,const uint8_t *const *c0,const size_t *n0,const uint8_t *const *c1,const size_t *n1,size_t from,size_t to,int alternate){
    const size_t count=to-from, moof_size=72u+48u*count;
    size_t moof=wr_open(w,"moof");
    if(moof==(size_t)-1)return 0;
    {size_t mf=wr_open(w,"mfhd");if(mf==(size_t)-1||!wr32(w,0)||!wr32(w,seq))return 0;wr_close(w,mf);}
    for(unsigned cls=0;cls<2;cls++){
        size_t traf=wr_open(w,"traf"),tf=wr_open(w,"tfhd");
        if(traf==(size_t)-1||tf==(size_t)-1||!wr32(w,0x020000u)||!wr32(w,cls+1u))return 0;
        wr_close(w,tf);size_t off=moof_size+8u;
        for(size_t i=from;i<to;i++){
            unsigned first=alternate?(unsigned)(i&1u):0u;
            size_t tr=wr_open(w,"trun"),skip=cls==first?0u:(first?n1[i]:n0[i]);
            if(tr==(size_t)-1||!wr32(w,0x201u)||!wr32(w,1)||!wr32(w,(uint32_t)(off+skip))||!wr32(w,(uint32_t)(cls?n1[i]:n0[i])))return 0;
            wr_close(w,tr);off+=n0[i]+n1[i];
        }
        wr_close(w,traf);
    }
    wr_close(w,moof);
    if(w->n-moof!=moof_size)return 0;
    size_t md=wr_open(w,"mdat");if(md==(size_t)-1)return 0;
    for(size_t i=from;i<to;i++){
        if(alternate&&(i&1u)){if(!wrraw(w,c1[i],n1[i])||!wrraw(w,c0[i],n0[i]))return 0;}
        else if(!wrraw(w,c0[i],n0[i])||!wrraw(w,c1[i],n1[i]))return 0;
    }
    wr_close(w,md);return 1;
}
static int wr_trex(Wr *w, uint32_t id) {
    size_t t = wr_open(w, "trex");
    if (t == (size_t)-1 || !wr32(w, 0) || !wr32(w, id) || !wr32(w, 1) || !wr32(w, 0) || !wr32(w, 0) || !wr32(w, 0)) return 0;
    wr_close(w, t);
    return 1;
}
/* omit_shape drops class 1 from the last fragment, so the two counts no longer match.
 * one_each: 0 grouped base-first; -1 grouped shape-first; positive modes
 * put one AU per moof: 1 base-first, 2 shape-first, 3 alternating; 4/5 split mdat, base/shape first. Modes 6/7: multiple AUs and truns per moof,
 * all base-first in one moof / alternating in groups of five. */
static uint8_t *build_mp4_ep1_frag(const Fixture *fx, const uint8_t *const *c0, const size_t *n0, const uint8_t *const *c1, const size_t *n1, size_t nau, int omit_shape, int one_each, size_t *out_n) {
    Wr w = {0}; uint8_t asc[8]; size_t asc_len, from;
    const unsigned rate = fixture_rate(fx->rate_index);
    uint32_t seq = 1;
    asc_len = asc21(asc, sizeof asc, fx->rate_index, 0, fx->channels, fx->block == 960u, 0, 0, 1);
    if (asc_len != 3u || !rate || !nau) return NULL;
    { size_t ft = wr_open(&w, "ftyp"); if (ft == (size_t)-1 || !wrraw(&w, "M4A ", 4) || !wr32(&w, 0) || !wrraw(&w, "M4A mp42isom", 12)) goto bad; wr_close(&w, ft); }
    { size_t moov = wr_open(&w, "moov"); if (moov == (size_t)-1) goto bad;
      { size_t mv = wr_open(&w, "mvhd"); if (mv == (size_t)-1 || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 0) || !wr32(&w, 1000) || !wr32(&w, 1000) || !wr32(&w, 0x10000) || !wr16(&w, 0x100)) goto bad;
        for (int i = 0; i < 10; i++) { if (!wr32(&w, 0)) goto bad; } if (!wr32(&w, 0) || !wr32(&w, 3)) goto bad; wr_close(&w, mv); }
      { size_t mx = wr_open(&w, "mvex"); if (mx == (size_t)-1 || !wr_trex(&w, 1) || !wr_trex(&w, 2)) goto bad; wr_close(&w, mx); }
      if (!wr_aac_trak(&w, 1, 0, fx, asc, asc_len, NULL, 0, NULL)) goto bad;
      if (!wr_aac_trak(&w, 2, 1, fx, asc, asc_len, NULL, 0, NULL)) goto bad;
      wr_close(&w, moov); }
    if (one_each >= 6) {
        size_t batch=one_each==6?nau:5u;
        for(from=0;from<nau;){
            size_t to=nau-from>batch?from+batch:nau;
            if(!wr_interleaved_fragment(&w,seq++,c0,n0,c1,n1,from,to,one_each==7))goto bad;
            from=to;
        }
    } else if (one_each > 0) {
        for (from = 0; from < nau; from++) {
            int with_shape = !(omit_shape && from + 1u == nau);
            if (!wr_fragment(&w, seq++, c0, n0, c1, n1, from, from + 1u, with_shape, one_each==2 || one_each==5 || (one_each==3 && (from&1u)), one_each>=4)) goto bad;
        }
    } else {
        size_t mid = nau > 1u ? nau / 2u : nau;
        for (from = 0; from < nau; ) {
            size_t to = from == 0u ? mid : nau;
            int with_shape = !(omit_shape && to == nau);
            if (!wr_fragment(&w, seq++, c0, n0, c1, n1, from, to, with_shape, one_each < 0, 0)) goto bad;
            from = to;
        }
    }
    *out_n = w.n; return w.b;
bad:
    free(w.b); return NULL;
}
static size_t build_loas(uint8_t *out, size_t cap, const Fixture *fx, const uint8_t *const *au, const size_t *len, size_t nau, unsigned ep) {
    size_t bit = 24;
    if (!nau || nau > 64u) return 0;
    memset(out, 0, cap);
    #define LOAS_PUT(n, v) do { if (bit + (n) > cap * 8u) return 0; bits_put(out, &bit, (n), (v)); } while (0)
    LOAS_PUT(1, 0); LOAS_PUT(1, 0); LOAS_PUT(1, 1); LOAS_PUT(6, (unsigned)nau - 1u); LOAS_PUT(4, 0); LOAS_PUT(3, 0);
    LOAS_PUT(5, 21); LOAS_PUT(4, fx->rate_index); LOAS_PUT(4, fx->channels); LOAS_PUT(1, fx->block == 960u); LOAS_PUT(1, 0); LOAS_PUT(1, 0); LOAS_PUT(2, ep);
    LOAS_PUT(3, 0); LOAS_PUT(8, 255); LOAS_PUT(1, 0); LOAS_PUT(1, 0);
    for (size_t k = 0; k < nau; k++) {
        size_t n = len[k];
        if (!n || n > 8184u) return 0;
        while (n >= 255u) { LOAS_PUT(8, 255); n -= 255u; }
        LOAS_PUT(8, (unsigned)n);
        for (size_t i = 0; i < len[k]; i++) LOAS_PUT(8, au[k][i]);
    }
    #undef LOAS_PUT
    const size_t bytes = (bit + 7u) / 8u, payload = bytes - 3u;
    if (!payload || payload > 8191u) return 0;
    out[0] = 0x56; out[1] = (uint8_t)(0xe0u | (payload >> 8)); out[2] = (uint8_t)payload;
    return bytes;
}
static uint32_t psi_crc(const uint8_t *p, size_t n) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < n; i++) { crc ^= (uint32_t)p[i] << 24; for (unsigned b = 0; b < 8u; b++) crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0u); }
    return crc;
}
static int ts_packet(uint8_t *dst, size_t *at, size_t cap, unsigned pid, unsigned start, unsigned cc, const uint8_t *p, size_t n) {
    if (n > 184u || *at + 188u > cap) return 0;
    uint8_t *q = dst + *at; memset(q, 0xff, 188u);
    q[0] = 0x47; q[1] = (uint8_t)((start ? 0x40u : 0u) | (pid >> 8)); q[2] = (uint8_t)pid;
    q[3] = (uint8_t)((n == 184u ? 0x10u : 0x30u) | (cc & 15u));
    if (n < 184u) { q[4] = (uint8_t)(183u - n); if (n < 183u) q[5] = 0; }
    memcpy(q + 188u - n, p, n); *at += 188u; return 1;
}
static uint8_t *build_ts(const uint8_t *es, size_t bytes, size_t *out_n) {
    static const uint8_t pat[] = {0, 0xb0, 13, 0, 1, 0xc1, 0, 0, 0, 1, 0xe1, 0};
    static const uint8_t pmt[] = {2, 0xb0, 18, 0, 1, 0xc1, 0, 0, 0xe1, 1, 0xf0, 0, 0x11, 0xe1, 1, 0xf0, 0};
    size_t cap = bytes * 4u + 188u * 8u, at = 0; unsigned cc = 0;
    uint8_t *ts = (uint8_t *)malloc(cap); uint8_t sec[184];
    if (!ts) return NULL;
    #define PSI(pid, section, n) do { if ((n) + 5u > sizeof sec) { free(ts); return NULL; } sec[0] = 0; memcpy(sec + 1, (section), (n)); { uint32_t crc = psi_crc((section), (n)); for (unsigned i = 0; i < 4u; i++) sec[(n) + 1u + i] = (uint8_t)(crc >> (24u - 8u * i)); } if (!ts_packet(ts, &at, cap, (pid), 1u, 0u, sec, (n) + 5u)) { free(ts); return NULL; } } while (0)
    PSI(0, pat, sizeof pat); PSI(0x100, pmt, sizeof pmt);
    #undef PSI
    for (size_t pos = 0; pos < bytes; ) {
        uint8_t pes[409]; size_t n = bytes - pos; if (n > 400u) n = 400u;
        memset(pes, 0, 9u); pes[2] = 1; pes[3] = 0xc0; pes[4] = (uint8_t)((n + 3u) >> 8); pes[5] = (uint8_t)(n + 3u); pes[6] = 0x80; memcpy(pes + 9, es + pos, n);
        for (size_t k = 0; k < n + 9u; ) {
            size_t take = n + 9u - k; if (take > 184u) take = 184u;
            if (!ts_packet(ts, &at, cap, 0x101, k == 0, cc++, pes + k, take)) { free(ts); return NULL; }
            k += take;
        }
        pos += n;
    }
    while (at < 5u * 188u) { uint8_t stuffing[184]; memset(stuffing, 0xff, sizeof stuffing); if (!ts_packet(ts, &at, cap, 0x1fff, 0, 0, stuffing, sizeof stuffing)) { free(ts); return NULL; } }
    *out_n = at; return ts;
}
/* Matroska and FLV carry the same raw access unit as MP4. A_AAC and FLV
 * SoundFormat 10 are compatibility routes, the same ones AOT 7 already uses. */
static int wr_id(Wr *w, uint32_t id) {
    unsigned n = id > 0xffffffu ? 4u : id > 0xffffu ? 3u : id > 0xffu ? 2u : 1u;
    for (unsigned i = n; i > 0u; i--) { if (!wr8(w, id >> (8u * (i - 1u)))) return 0; }
    return 1;
}
static size_t ebml_open(Wr *w, uint32_t id) {
    size_t at;
    if (!wr_id(w, id)) return (size_t)-1;
    at = w->n;
    if (!wr32(w, 1u << 28)) return (size_t)-1;
    return at;
}
static void ebml_close(Wr *w, size_t at) {
    uint32_t enc = (1u << 28) | (uint32_t)(w->n - (at + 4u));
    w->b[at] = (uint8_t)(enc >> 24); w->b[at + 1] = (uint8_t)(enc >> 16); w->b[at + 2] = (uint8_t)(enc >> 8); w->b[at + 3] = (uint8_t)enc;
}
static int ebml_uint(Wr *w, uint32_t id, unsigned v) { return v < 256u && wr_id(w, id) && wr8(w, 0x81) && wr8(w, v); }
static int ebml_bytes(Wr *w, uint32_t id, const void *p, size_t n) { return n < 127u && wr_id(w, id) && wr8(w, 0x80u | (unsigned)n) && wrraw(w, p, n); }
static int ebml_f64(Wr *w, uint32_t id, double x) {
    uint64_t u;
    memcpy(&u, &x, 8);
    if (!wr_id(w, id) || !wr8(w, 0x88)) return 0;
    for (unsigned i = 8; i > 0u; i--) { if (!wr8(w, (unsigned)(u >> (8u * (i - 1u))))) return 0; }
    return 1;
}
static int wr_simple(Wr *w, const uint8_t *au, size_t n, int empty_lace) {
    size_t at = ebml_open(w, 0xA3u);
    if (at == (size_t)-1 || !wr8(w, 0x81) || !wr16(w, 0)) return 0;
    if (empty_lace) {
        if (n >= 255u || !wr8(w, 0x82) || !wr8(w, 1) || !wr8(w, (unsigned)n) || !wrraw(w, au, n)) return 0;
    } else if (!wr8(w, 0x80) || !wrraw(w, au, n)) return 0;
    ebml_close(w, at);
    return 1;
}
static uint8_t *build_mkv(const Fixture *fx, const uint8_t *asc, size_t asc_len, const uint8_t *const *au, const size_t *len, size_t nau, const char *codec, int empty_lace, size_t *out_n) {
    Wr w = {0};
    const unsigned rate = fixture_rate(fx->rate_index);
    size_t ebml, segment, tracks, entry, audio, cluster;
    if (!codec) codec = "A_AAC";
    if (!rate || !asc || !asc_len || asc_len >= 127u || !nau || strlen(codec) >= 127u) return NULL;
    ebml = ebml_open(&w, 0x1A45DFA3u);
    if (ebml == (size_t)-1) goto bad;
    if (!ebml_uint(&w, 0x4286u, 1) || !ebml_uint(&w, 0x42F7u, 1) || !ebml_uint(&w, 0x42F2u, 4) || !ebml_uint(&w, 0x42F3u, 8)) goto bad;
    if (!ebml_bytes(&w, 0x4282u, "matroska", 8) || !ebml_uint(&w, 0x4287u, 4) || !ebml_uint(&w, 0x4285u, 2)) goto bad;
    ebml_close(&w, ebml);
    segment = ebml_open(&w, 0x18538067u);
    if (segment == (size_t)-1) goto bad;
    tracks = ebml_open(&w, 0x1654AE6Bu);
    if (tracks == (size_t)-1) goto bad;
    entry = ebml_open(&w, 0xAEu);
    if (entry == (size_t)-1) goto bad;
    if (!ebml_uint(&w, 0xD7u, 1) || !ebml_uint(&w, 0x83u, 2) || !ebml_bytes(&w, 0x86u, codec, strlen(codec)) || !ebml_bytes(&w, 0x63A2u, asc, asc_len)) goto bad;
    audio = ebml_open(&w, 0xE1u);
    if (audio == (size_t)-1 || !ebml_f64(&w, 0xB5u, (double)rate) || !ebml_uint(&w, 0x9Fu, fx->channels)) goto bad;
    ebml_close(&w, audio); ebml_close(&w, entry); ebml_close(&w, tracks);
    cluster = ebml_open(&w, 0x1F43B675u);
    if (cluster == (size_t)-1) goto bad;
    if (empty_lace) { if (!wr_simple(&w, au[0], len[0], 1)) goto bad; }
    else { for (size_t i = 0; i < nau; i++) { if (!wr_simple(&w, au[i], len[i], 0)) goto bad; } }
    ebml_close(&w, cluster); ebml_close(&w, segment);
    *out_n = w.n; return w.b;
bad:
    free(w.b); return NULL;
}
static int flv_audio(Wr *w, uint32_t stamp, unsigned packet, const uint8_t *extra, size_t n) {
    const size_t size = 2u + n;
    if (size > 0xffffffu) return 0;
    if (!wr8(w, 8) || !wr8(w, (unsigned)(size >> 16)) || !wr8(w, (unsigned)(size >> 8)) || !wr8(w, (unsigned)size)) return 0;
    if (!wr8(w, (stamp >> 16) & 255u) || !wr8(w, (stamp >> 8) & 255u) || !wr8(w, stamp & 255u) || !wr8(w, (stamp >> 24) & 255u)) return 0;
    if (!wr8(w, 0) || !wr8(w, 0) || !wr8(w, 0) || !wr8(w, 0xaf) || !wr8(w, packet) || !wrraw(w, extra, n)) return 0;
    return wr32(w, (uint32_t)(11u + size));
}
static uint8_t *build_flv(const Fixture *fx, const uint8_t *asc, size_t asc_len, const uint8_t *const *au, const size_t *len, size_t nau, size_t *out_n) {
    Wr w = {0};
    const unsigned rate = fixture_rate(fx->rate_index);
    if (!rate || !asc || !asc_len || !nau || !wrraw(&w, "FLV", 3) || !wr8(&w, 1) || !wr8(&w, 4) || !wr32(&w, 9) || !wr32(&w, 0)) goto bad;
    if (!flv_audio(&w, 0, 0, asc, asc_len)) goto bad;
    for (size_t i = 0; i < nau; i++) {
        const uint32_t stamp = (uint32_t)((uint64_t)i * fx->block * 1000u / rate);
        if (!flv_audio(&w, stamp, 1, au[i], len[i])) goto bad;
    }
    *out_n = w.n; return w.b;
bad:
    free(w.b); return NULL;
}
static int play_all(const char *what, const Fixture *fx, const uint8_t *file, size_t nfile, const int16_t *gold, size_t nau, const char *codec) {
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info;
    maktabasauti_result_t r; const size_t per = (size_t)fx->block * fx->channels; float pcm[2048];
    memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION; p.codec = codec;
    if (maktabasauti_io_from_memory(file, nfile, NULL, &p.io) != MAKTABASAUTI_OK) { CHECK(0, "%s %s: io", fx->name, what); return 0; }
    r = maktabasauti_decoder_open(&p, &d);
    CHECK(r == MAKTABASAUTI_OK && d, "%s %s: open %d", fx->name, what, (int)r);
    if (!d) return 0;
    memset(&info, 0, sizeof info); info.struct_size = sizeof info;
    CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.channels == fx->channels && info.sample_rate == fixture_rate(fx->rate_index) && !strcmp(info.codec_profile, "ER TwinVQ") && !strcmp(info.container_name, what) && info.total_frames == nau * fx->block, "%s %s: info %u ch %u Hz %s/%s frames %llu", fx->name, what, (unsigned)info.channels, (unsigned)info.sample_rate, info.codec_profile, info.container_name, (unsigned long long)info.total_frames);
    for (size_t k = 0; k < nau; k++) {
        size_t got = 0;
        r = maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got);
        if (r != MAKTABASAUTI_OK || got != fx->block) { CHECK(0, "%s %s: read %zu (%d, %zu)", fx->name, what, k, (int)r, got); break; }
        CHECK(worst_step(pcm, gold + k * per, per) <= 0.502, "%s %s: PCM %zu differs by %.4f", fx->name, what, k, worst_step(pcm, gold + k * per, per));
    }
    { size_t got = 0; CHECK(maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_EOF && !got, "%s %s: EOF", fx->name, what); }
    if (nau > 6u) {
        uint64_t actual = 0, target = 5u * fx->block + 17u; size_t got = 0;
        CHECK(maktabasauti_decoder_seek(d, target, 0, &actual) == MAKTABASAUTI_OK && actual == target, "%s %s: seek", fx->name, what);
        r = maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got);
        CHECK(r == MAKTABASAUTI_OK && got == fx->block && worst_step(pcm, gold + (size_t)target * fx->channels, per) <= 0.502, "%s %s: seek PCM", fx->name, what);
    }
    maktabasauti_decoder_close(d);
    return 1;
}
static void refuse_open(const char *what, const Fixture *fx, uint8_t *file, size_t nfile) {
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL; int opened;
    memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION;
    opened = file && nfile && maktabasauti_io_from_memory(file, nfile, NULL, &p.io) == MAKTABASAUTI_OK;
    CHECK(opened && maktabasauti_decoder_open(&p, &d) != MAKTABASAUTI_OK && !d, "%s: %s", fx->name, what);
    if (d) maktabasauti_decoder_close(d); else if (opened && p.io.close) p.io.close(p.io.user);
    free(file);
}
/* Non-seekable input. cap limits each read so a frame resumes across class 0 and class 1. */
typedef struct { const uint8_t *p; size_t n, pos; unsigned cap; int closed, armed, calls; } LiveIo;
static int64_t MAKTABASAUTI_CALL live_read(void *user, void *dst, size_t bytes) {
    LiveIo *s = (LiveIo *)user;
    size_t left = s->pos < s->n ? s->n - s->pos : 0;
    if (s->armed && ++s->calls % 7u == 0u) return MAKTABASAUTI_E_WOULD_BLOCK;
    if (bytes > left) bytes = left;
    if (s->cap && bytes > s->cap) bytes = s->cap;
    if (!bytes) return 0;
    memcpy(dst, s->p + s->pos, bytes);
    s->pos += bytes;
    return (int64_t)bytes;
}
static void MAKTABASAUTI_CALL live_close(void *user) { ((LiveIo *)user)->closed++; }
static void live_bind(maktabasauti_open_params_t *p, LiveIo *io) {
    memset(p, 0, sizeof *p);
    p->struct_size = sizeof *p;
    p->abi_version = MAKTABASAUTI_ABI_VERSION;
    p->io.struct_size = sizeof p->io;
    p->io.user = io;
    p->io.read = live_read;
    p->io.close = live_close;
}
static int play_live_chunked(const Fixture *fx, const uint8_t *file, size_t nfile, const int16_t *gold, size_t nau, unsigned cap) {
    LiveIo io = { file, nfile, 0, cap, 0, 0, 0 };
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info;
    maktabasauti_result_t r; const size_t per = (size_t)fx->block * fx->channels; float pcm[2048];
    live_bind(&p, &io);
    r = maktabasauti_decoder_open(&p, &d);
    CHECK(r == MAKTABASAUTI_OK && d, "%s live mp4: open %d", fx->name, (int)r);
    if (!d) { if (!io.closed && p.io.close) p.io.close(p.io.user); return 0; }
    memset(&info, 0, sizeof info); info.struct_size = sizeof info;
    CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.channels == fx->channels && info.sample_rate == fixture_rate(fx->rate_index) && !strcmp(info.codec_profile, "ER TwinVQ") && !strcmp(info.container_name, "mp4") && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH && !(info.flags & MAKTABASAUTI_STREAM_SEEKABLE), "%s live mp4: info %u ch %u Hz %s frames %llu flags %u", fx->name, (unsigned)info.channels, (unsigned)info.sample_rate, info.codec_profile, (unsigned long long)info.total_frames, (unsigned)info.flags);
    { uint64_t actual = 0; CHECK(maktabasauti_decoder_seek(d, 0, 0, &actual) == MAKTABASAUTI_E_NOT_SEEKABLE, "%s live mp4: seek", fx->name); }
    io.armed = 1;
    for (size_t k = 0; k < nau; k++) {
        size_t got = 0; unsigned tries = 0;
        do { r = maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got); } while (r == MAKTABASAUTI_E_WOULD_BLOCK && ++tries < 100000u);
        if (r != MAKTABASAUTI_OK || got != fx->block) { CHECK(0, "%s live mp4: read %zu (%d, %zu)", fx->name, k, (int)r, got); break; }
        CHECK(worst_step(pcm, gold + k * per, per) <= 0.502, "%s live mp4: PCM %zu differs by %.4f", fx->name, k, worst_step(pcm, gold + k * per, per));
    }
    { size_t got = 0; unsigned tries = 0; do { r = maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got); } while (r == MAKTABASAUTI_E_WOULD_BLOCK && ++tries < 100000u); CHECK(r == MAKTABASAUTI_EOF && !got, "%s live mp4: EOF", fx->name); }
    maktabasauti_decoder_close(d);
    return 1;
}
static int play_live(const Fixture *fx, const uint8_t *file, size_t nfile, const int16_t *gold, size_t nau) {
    return play_live_chunked(fx, file, nfile, gold, nau, 7u);
}
static void truncated_live(const Fixture *fx, const uint8_t *file, size_t nfile, const int16_t *gold, size_t nau) {
    LiveIo io = {file, nfile, 0, 1u, 0, 0, 0};
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL;
    live_bind(&p, &io);
    maktabasauti_result_t r = maktabasauti_decoder_open(&p, &d);
    CHECK(r == MAKTABASAUTI_OK && d, "%s truncated reverse live: open %d", fx->name, (int)r);
    if (!d) { if (!io.closed) p.io.close(p.io.user); return; }
    io.armed = 1; size_t total = 0; float pcm[2048];
    for (size_t k = 0; k <= nau; k++) {
        size_t got = 0; unsigned tries = 0;
        do { r = maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got); }
        while (r == MAKTABASAUTI_E_WOULD_BLOCK && ++tries < 100000u);
        if (got) {
            CHECK(got <= fx->block && total+got <= nau*fx->block, "%s truncated reverse live: count", fx->name);
            if (total+got <= nau*fx->block)
                CHECK(worst_step(pcm, gold+total*fx->channels, got*fx->channels) <= 0.502, "%s truncated reverse live: PCM prefix", fx->name);
            total += got;
        }
        if (r != MAKTABASAUTI_OK) break;
        if (!got) { CHECK(0, "%s truncated reverse live: no progress", fx->name); break; }
    }
    CHECK(r == MAKTABASAUTI_E_TRUNCATED && total < nau*fx->block, "%s truncated reverse live: status %d frames %zu", fx->name, (int)r, total);
    maktabasauti_decoder_close(d);
    CHECK(io.closed == 1, "%s truncated reverse live: close", fx->name);
}
/* Keep all payload bytes intact: only the last AU's box metadata is invalid.
 * Thus accepting it would produce valid PCM and is not caught by codec syntax. */
static void malformed_mdat_live(const Fixture *fx, const uint8_t *file, size_t nfile, const int16_t *gold, size_t nau) {
    LiveIo io = {file, nfile, 0, 1u, 0, 0, 0};
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL;
    live_bind(&p, &io);
    maktabasauti_result_t r = maktabasauti_decoder_open(&p, &d);
    CHECK(r == MAKTABASAUTI_OK && d, "%s malformed mdat: open %d", fx->name, (int)r);
    if (!d) { if (!io.closed) p.io.close(p.io.user); return; }
    io.armed = 1; size_t total = 0; float pcm[2048];
    for (size_t k = 0; k <= nau; k++) {
        size_t got = 0; unsigned tries = 0;
        do { r = maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got); }
        while (r == MAKTABASAUTI_E_WOULD_BLOCK && ++tries < 100000u);
        CHECK(got <= fx->block && total+got <= nau*fx->block, "%s malformed mdat: count", fx->name);
        if (got && got <= fx->block && total+got <= nau*fx->block)
            CHECK(worst_step(pcm, gold+total*fx->channels, got*fx->channels) <= 0.502, "%s malformed mdat: PCM prefix", fx->name);
        total += got;
        if (r != MAKTABASAUTI_OK) break;
        if (!got) { CHECK(0, "%s malformed mdat: no progress", fx->name); break; }
    }
    CHECK(r == MAKTABASAUTI_E_CORRUPT_DATA && total == (nau-1u)*fx->block,
          "%s malformed mdat: status %d frames %zu", fx->name, (int)r, total);
    { size_t got = 99; CHECK(maktabasauti_decoder_read(d, pcm, fx->block, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_E_CORRUPT_DATA && !got, "%s malformed mdat: sticky error", fx->name); }
    maktabasauti_decoder_close(d);
    CHECK(io.closed == 1, "%s malformed mdat: close", fx->name);
}
static void refuse_live(const char *what, const Fixture *fx, uint8_t *file, size_t nfile) {
    LiveIo io = { file, nfile, 0, 0, 0, 0, 0 };
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL;
    live_bind(&p, &io);
    CHECK(file && nfile && maktabasauti_decoder_open(&p, &d) != MAKTABASAUTI_OK && !d, "%s: %s", fx->name, what);
    if (d) maktabasauti_decoder_close(d); else if (!io.closed && p.io.close) p.io.close(p.io.user);
    free(file);
}
static uint32_t test_be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void test_put32(uint8_t *p,uint32_t n){p[0]=(uint8_t)(n>>24);p[1]=(uint8_t)(n>>16);p[2]=(uint8_t)(n>>8);p[3]=(uint8_t)n;}
static void *index_alloc(void *user,size_t n){(void)user;return malloc(n);}
static void index_free(void *user,void *p){(void)user;free(p);}
static void fragment_atomicity(const uint8_t *file,size_t nfile,size_t nau){
    size_t pos=0,moov=0,nmoov=0,moof=0,nmoof=0;
    while(nfile-pos>=8u){
        size_t size=test_be32(file+pos);
        if(size<8u||size>nfile-pos)break;
        if(!memcmp(file+pos+4,"moov",4)){moov=pos+8u;nmoov=size-8u;}
        if(!memcmp(file+pos+4,"moof",4)){moof=pos;nmoof=size-8u;break;}
        pos+=size;
    }
    CHECK(moov&&moof&&nmoof==64u+48u*nau,"multiple-run test layout");
    if(!moov||!moof||nmoof!=64u+48u*nau)return;
    SautiAacMp4Alloc a={NULL,index_alloc,index_free};SautiAacMp4Info info;
    SautiAacMp4Index *shape=NULL,*base=sauti_aac_mp4_tvq_ep1_new(&a,file+moov,nmoov,&info,&shape);
    uint8_t *bad=(uint8_t *)malloc(nmoof+1u);
    CHECK(base&&shape&&bad,"fragment atomicity setup");
    if(base&&shape&&bad)for(unsigned cls=0;cls<2;cls++){
        SautiAacMp4Index *idx=cls?shape:base;
        CHECK(sauti_aac_mp4_index_add_moof(idx,moof,file+moof+8u,nmoof),"seed multiple runs class %u",cls);
        uint64_t saved_off=0;uint32_t saved_size=0;
        CHECK(sauti_aac_mp4_index_count(idx)==nau&&sauti_aac_mp4_index_get(idx,nau-1u,&saved_off,&saved_size),"seed index class %u",cls);
        const size_t last=40u+cls*(24u+24u*nau)+24u*(nau-1u);
        for(unsigned mutation=0;mutation<9;mutation++){
            size_t length=nmoof;memcpy(bad,file+moof+8u,nmoof);
            switch(mutation){
            case 0:test_put32(bad+last+12u,2);break; /* missing size of second sample */
            case 1:test_put32(bad+last+8u,0x205);break; /* absent first-sample flags */
            case 2:test_put32(bad+last+8u,0x211);break; /* reserved flag */
            case 3:test_put32(bad+last+8u,0x02000201);break; /* unsupported version */
            case 4:test_put32(bad+last+20u,0);break;
            case 5:test_put32(bad+last+16u,0x80000000u);break; /* negative underflow */
            case 6:bad[length++]=0;break; /* incomplete top-level child */
            case 7:length--;break;
            default:test_put32(bad+24u+cls*(24u+24u*nau)+8u,0x020010u);break; /* absent tfhd size */
            }
            CHECK(!sauti_aac_mp4_index_add_moof(idx,moof,bad,length),"reject class %u mutation %u",cls,mutation);
            uint64_t off=0;uint32_t size=0;
            CHECK(sauti_aac_mp4_index_count(idx)==nau&&sauti_aac_mp4_index_get(idx,nau-1u,&off,&size)&&off==saved_off&&size==saved_size,
                  "atomic index class %u mutation %u",cls,mutation);
        }
        CHECK(sauti_aac_mp4_index_add_moof(idx,moof,file+moof+8u,nmoof)&&sauti_aac_mp4_index_count(idx)==2u*nau,"retry valid class %u",cls);
    }
    free(bad);sauti_aac_mp4_index_free(base);sauti_aac_mp4_index_free(shape);
}
static void test_public(void) {
    uint8_t asc[8]; SautiAacMp4Info info;
    size_t n = asc21(asc, sizeof asc, 7, 0, 1, 0, 0, 0, 0);
    memset(&info, 0, sizeof info);
    CHECK(n == 3u && sauti_aac_asc_info(asc, n, &info) && info.aot == 21u && info.rate_index == 7u && info.sample_rate == 22050u && info.channel_config == 1u && !info.frame480, "indexed ASC");
    n = asc21(asc, sizeof asc, 0, 22050u, 1, 0, 0, 0, 0);
    CHECK(sauti_aac_asc_info(asc, n, &info) && info.aot == 21u && info.sample_rate == 22050u && info.rate_index == 7u, "explicit rate ASC");
    n = asc21(asc, sizeof asc, 1, 0, 1, 1, 0, 0, 0);
    CHECK(sauti_aac_asc_info(asc, n, &info) && info.frame480 && info.sample_rate == 88200u, "960-line ASC");
    CHECK(!sauti_aac_asc_info(asc, asc21(asc, sizeof asc, 7, 0, 1, 0, 0, 0, 1), &info), "epConfig 1 ASC");
    CHECK(!sauti_aac_asc_info(asc, asc21(asc, sizeof asc, 7, 0, 1, 0, 0, 1, 0), &info), "extension ASC");
    CHECK(!sauti_aac_asc_info(asc, asc21(asc, sizeof asc, 7, 0, 1, 0, 1, 0, 0), &info), "core coder ASC");
    CHECK(!sauti_aac_asc_info(asc, asc21(asc, sizeof asc, 7, 0, 3, 0, 0, 0, 0), &info), "three-channel ASC");
    for (size_t f = 0; f < sizeof fixtures / sizeof fixtures[0]; f++) {
        char path[256]; size_t na, ng, nau, sum = 0; const uint8_t *src[64]; size_t slen[64];
        const Fixture *x = &fixtures[f];
        snprintf(path, sizeof path, "tests/data/twinvq/twinvq_%s.aus", x->name);
        uint8_t *aus = slurp(path, &na);
        snprintf(path, sizeof path, "tests/data/twinvq/twinvq_%s.s16", x->name);
        int16_t *gold = (int16_t *)slurp(path, &ng);
        nau = aus ? split(aus, na, src, slen, 64) : 0;
        for (size_t k = 0; k < nau; k++) sum += slen[k];
        uint8_t *blob = sum ? (uint8_t *)calloc(1, sum) : NULL;
        const uint8_t *au[64]; size_t len[64]; size_t off = 0;
        if (!aus || !gold || !blob || nau * (size_t)x->block * x->channels * 2u != ng) { CHECK(0, "%s: public fixtures", x->name); free(aus); free(gold); free(blob); continue; }
        for (size_t k = 0; k < nau; k++) {
            size_t prefix, shape, env, gain, lsp;
            CHECK(groups_of(x, src[k], slen[k], &prefix, &shape, &env, &gain, &lsp) && rewrite(src[k], slen[k], prefix, shape, env, gain, lsp, blob + off), "%s: public rewrite %zu", x->name, k);
            au[k] = blob + off; len[k] = slen[k]; off += slen[k];
        }
        { uint8_t elem[8192], out[8192]; uint16_t lens[4]; unsigned count = 0; SautiAacLatmState st;
          size_t bytes = build_loas(elem, sizeof elem, x, au, len, 1u, 0u);
          sauti_aac_latm_state_init(&st);
          CHECK(bytes && sauti_aac_latm_convert_element(&st, elem + 3, bytes - 3u, out, sizeof out, lens, 4u, &count) == 1 && count == 1u && out[6] == 0x64u && ((out[3] >> 4) & 1u) == (x->block == 960u), "%s: internal ER header", x->name);
          bytes = build_loas(elem, sizeof elem, x, au, len, 1u, 1u);
          sauti_aac_latm_state_init(&st); count = 0;
          CHECK(bytes && sauti_aac_latm_convert_element(&st, elem + 3, bytes - 3u, out, sizeof out, lens, 4u, &count) != 1 && !count, "%s: epConfig 1 LATM", x->name);
          { uint8_t *adts = NULL; size_t adts_n = 0; SautiAacLatmInfo li; bytes = build_loas(elem, sizeof elem, x, au, len, 1u, 0u);
            CHECK(bytes && !sauti_aac_latm_to_adts(elem, bytes, &adts, &adts_n, &li) && !adts, "%s: ER TwinVQ is not ADTS", x->name); free(adts); } }
        { size_t nfile = 0; uint8_t *file = build_mp4(x, au, len, nau, 0u, &nfile);
          if (!file) CHECK(0, "%s: mp4 writer", x->name); else { play_all("mp4", x, file, nfile, gold, nau, NULL); free(file); } }
        { uint8_t *file = (uint8_t *)malloc(nau * 256u + 64u); size_t nfile = file ? build_loas(file, nau * 256u + 64u, x, au, len, nau, 0u) : 0;
          if (!nfile) CHECK(0, "%s: loas writer", x->name); else play_all("loas", x, file, nfile, gold, nau, "aac-loas"); free(file); }
        { uint8_t *es = (uint8_t *)malloc(nau * 256u + 64u); size_t nes = es ? build_loas(es, nau * 256u + 64u, x, au, len, nau, 0u) : 0; size_t nts = 0;
          uint8_t *ts = nes ? build_ts(es, nes, &nts) : NULL;
          if (!ts) CHECK(0, "%s: ts writer", x->name); else { play_all("mpegts", x, ts, nts, gold, nau, NULL); free(ts); } free(es); }
        { uint8_t cfg[8]; size_t cfg_n = asc21(cfg, sizeof cfg, x->rate_index, 0, x->channels, x->block == 960u, 0, 0, 0); size_t nfile = 0;
          uint8_t *file = cfg_n ? build_mkv(x, cfg, cfg_n, au, len, nau, NULL, 0, &nfile) : NULL;
          if (!file) CHECK(0, "%s: mkv writer", x->name); else { play_all("matroska", x, file, nfile, gold, nau, NULL); free(file); }
          nfile = 0; file = cfg_n ? build_flv(x, cfg, cfg_n, au, len, nau, &nfile) : NULL;
          if (!file) CHECK(0, "%s: flv writer", x->name); else { play_all("flv", x, file, nfile, gold, nau, NULL); free(file); }
          if (f == 0u) {
            maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL;
            nfile = 0; file = cfg_n ? build_mkv(x, cfg, cfg_n, au, len, nau, "A_AAC/MPEG4/LC", 0, &nfile) : NULL;
            memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION;
            CHECK(file && maktabasauti_io_from_memory(file, nfile, NULL, &p.io) == MAKTABASAUTI_OK && maktabasauti_decoder_open(&p, &d) != MAKTABASAUTI_OK && !d, "%s: legacy Matroska CodecID", x->name);
            if (d) maktabasauti_decoder_close(d); else if (p.io.close) p.io.close(p.io.user); free(file);
            nfile = 0; file = cfg_n ? build_mkv(x, cfg, cfg_n, au, len, 1u, NULL, 1, &nfile) : NULL; d = NULL;
            memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION;
            CHECK(file && maktabasauti_io_from_memory(file, nfile, NULL, &p.io) == MAKTABASAUTI_OK && maktabasauti_decoder_open(&p, &d) != MAKTABASAUTI_OK && !d, "%s: empty Matroska lace", x->name);
            if (d) maktabasauti_decoder_close(d); else if (p.io.close) p.io.close(p.io.user); free(file);
            cfg_n = asc21(cfg, sizeof cfg, x->rate_index, 0, x->channels, x->block == 960u, 0, 0, 1); nfile = 0; d = NULL;
            file = cfg_n ? build_flv(x, cfg, cfg_n, au, len, nau, &nfile) : NULL;
            memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION;
            CHECK(file && maktabasauti_io_from_memory(file, nfile, NULL, &p.io) == MAKTABASAUTI_OK && maktabasauti_decoder_open(&p, &d) != MAKTABASAUTI_OK && !d, "%s: FLV epConfig 1", x->name);
            if (d) maktabasauti_decoder_close(d); else if (p.io.close) p.io.close(p.io.user); free(file);
            nfile = 0; d = NULL; file = cfg_n ? build_mkv(x, cfg, cfg_n, au, len, nau, NULL, 0, &nfile) : NULL;
            memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION;
            CHECK(file && maktabasauti_io_from_memory(file, nfile, NULL, &p.io) == MAKTABASAUTI_OK && maktabasauti_decoder_open(&p, &d) != MAKTABASAUTI_OK && !d, "%s: Matroska epConfig 1", x->name);
            if (d) maktabasauti_decoder_close(d); else if (p.io.close) p.io.close(p.io.user); free(file);
          }
        }
        {
            uint8_t *store = (uint8_t *)calloc(1, sum + nau * 2u + 8u);
            const uint8_t *c0[64], *c1[64];
            size_t n0[64], n1[64], at = 0, room = sum + nau * 2u + 8u;
            int ok = store != NULL;
            for (size_t k = 0; ok && k < nau; k++) {
                size_t prefix, shape, env, gain, lsp, shape_at, a, b;
                if (!groups_of(x, au[k], len[k], &prefix, &shape, &env, &gain, &lsp)) { ok = 0; break; }
                shape_at = prefix + gain + lsp + env;
                a = (shape_at + 7u) / 8u; b = (shape + 7u) / 8u;
                if (!a || !b || at + a + b > room) { ok = 0; break; }
                put_class(store + at, a, au[k], 0, shape_at);
                c0[k] = store + at; n0[k] = a; at += a;
                put_class(store + at, b, au[k], shape_at, shape);
                c1[k] = store + at; n1[k] = b; at += b;
            }
            CHECK(ok, "%s: epConfig 1 class split", x->name);
            if (ok) {
                size_t nfile = 0;
                uint8_t *file = build_mp4_ep1(x, c0, n0, c1, n1, nau, 1u, 0, &nfile);
                if (!file) CHECK(0, "%s: epConfig 1 mp4", x->name);
                else { play_all("mp4", x, file, nfile, gold, nau, NULL); free(file); }
                nfile = 0; file = build_mp4_ep1_frag(x, c0, n0, c1, n1, nau, 0, 0, &nfile);
                if (!file) CHECK(0, "%s: epConfig 1 fragmented mp4", x->name);
                else { play_all("mp4", x, file, nfile, gold, nau, NULL); free(file); }
                nfile = 0; file = build_mp4_ep1_frag(x, c0, n0, c1, n1, nau, 0, 1, &nfile);
                if (!file) CHECK(0, "%s: live epConfig 1 mp4", x->name);
                else { play_live(x, file, nfile, gold, nau); free(file); }
                for (int physical_order = 2; physical_order <= 7; physical_order++) {
                    nfile = 0; file = build_mp4_ep1_frag(x, c0, n0, c1, n1, nau, 0, physical_order, &nfile);
                    if (!file) CHECK(0, "%s: reversed live epConfig 1 mp4", x->name);
                    else {
                        play_live_chunked(x, file, nfile, gold, nau, physical_order==2 ? 1u : 7u);
                        if (f==0 && physical_order==6) fragment_atomicity(file,nfile,nau);
                        if (f==0 && physical_order==2) {
                            truncated_live(x, file, nfile-1u, gold, nau);
                            truncated_live(x, file, nfile-n0[nau-1u]-1u, gold, nau);
                        }
                        if (f==0 && (physical_order==4 || physical_order==5)) {
                            /* Last AU: first mdat, free(12), second mdat. */
                            const size_t last0 = physical_order==5 ? n1[nau-1u] : n0[nau-1u];
                            const size_t last1 = physical_order==5 ? n0[nau-1u] : n1[nau-1u];
                            const size_t second = nfile-last1-8u, first = second-12u-last0-8u;
                            for (unsigned part=0; part<2; part++) {
                                size_t box = part ? second : first;
                                uint8_t saved[8]; memcpy(saved, file+box, 8);
                                memcpy(file+box+4u, "free", 4);
                                malformed_mdat_live(x, file, nfile, gold, nau);
                                memcpy(file+box, saved, 8);
                                size_t small = (part ? last1 : last0)+7u;
                                file[box]=(uint8_t)(small>>24); file[box+1u]=(uint8_t)(small>>16);
                                file[box+2u]=(uint8_t)(small>>8); file[box+3u]=(uint8_t)small;
                                malformed_mdat_live(x, file, nfile, gold, nau);
                                memcpy(file+box, saved, 8);
                            }
                        }
                        free(file);
                    }
                }
                if (f == 0u) {
                    nfile = 0; file = build_mp4(x, au, len, nau, 1u, &nfile);
                    refuse_open("single-track epConfig 1", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1(x, c0, n0, c1, n1, nau, 0u, 0, &nfile);
                    refuse_open("epConfig 1 without dependency", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1(x, c0, n0, c1, n1, nau, 99u, 0, &nfile);
                    refuse_open("epConfig 1 dependency to an unknown track", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1(x, c0, n0, c1, n1, nau, 2u, 0, &nfile);
                    refuse_open("epConfig 1 with both tracks dependent", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1(x, c0, n0, c1, n1, nau, 1u, 1, &nfile);
                    refuse_open("epConfig 1 sample-count mismatch", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1_frag(x, c0, n0, c1, n1, nau, 1, 0, &nfile);
                    refuse_open("epConfig 1 fragmented sample-count mismatch", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1(x, c0, n0, c1, n1, nau, 1u, 0, &nfile);
                    refuse_live("live epConfig 1 grouped samples", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1_frag(x, c0, n0, c1, n1, nau, 0, 0, &nfile);
                    refuse_live("live epConfig 1 multi-sample fragment", x, file, nfile);
                    nfile = 0; file = build_mp4_ep1_frag(x, c0, n0, c1, n1, nau, 0, -1, &nfile);
                    refuse_live("live epConfig 1 reversed grouped fragment", x, file, nfile);
                }
            }
            free(store);
        }
        free(blob); free(aus); free(gold);
    }
    puts("ER TwinVQ public epConfig 0: MP4, LOAS, MPEG-TS, Matroska and FLV");
    puts("ER TwinVQ public epConfig 1: seekable two-track MP4, including fragments");
}

int main(void) {
    test_reorder();
    test_refusals();
    test_public();
    if (g_failures) { printf("%d failure(s)\n", g_failures); return 1; }
    puts("PASS er twinvq");
    return 0;
}
