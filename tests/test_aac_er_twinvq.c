/* ER TwinVQ (AOT 21) base layer. The fixtures are the AOT 7 access units in tests/data/twinvq/.
 * Their fields after the common header are shape, Bark envelope, gain, LSP. AOT 21 sends gain, LSP,
 * envelope, then the shape vectors (ISO/IEC 14496-3, the order in the reference BitUnPack). This test
 * rewrites that order and checks the PCM against the same reference waveforms. Two classes (epConfig 1)
 * split the rewritten frame at the shape vectors, each padded to a byte. Enhancement-layer PCM is not
 * compared here: there is no scalable reference waveform in the repository. */
#include "sauti_aac_twinvq.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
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

int main(void) {
    test_reorder();
    test_refusals();
    if (g_failures) { printf("%d failure(s)\n", g_failures); return 1; }
    puts("PASS er twinvq");
    return 0;
}
