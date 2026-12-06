/* TwinVQ (MPEG-4 Audio object type 7, base layer): sauti_aac_twinvq and its use through the engine (MP4).  The fixtures in tests/data/twinvq/ are our own data: access units written by
 * tools/twinvq_gen.c (random but plausible values of every field of the syntax: window sequences, long term prediction of long and short windows, TNS, band limiting, pitch, stereo masks;
 * seeds in the table below) and the PCM that the ISO/IEC 14496-5 reference decoder produces from them, rounded to 16 bit; the decoder must agree to half a step (the rounding of the golden data).  The same agreement (0.002 step,
 * 135 - 140 dB) holds for the seven conformance streams ac08 .. ac20 of ISO/IEC 14496-26 (not in the repository; see docs/AAC_COMPLETENESS_PLAN.md).  Besides the fixtures: copies of the
 * decoder state, atomic refusal of damaged units, parameter checks and a sweep of random units (ASan / UBSan). */
#include "sauti_aac_twinvq.h"
#include "sauti_aac_latm.h"
#include "maktabasauti/maktabasauti.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;
#define CHECK(c, ...) do { if (!(c)) { g_failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct { const char *name; unsigned rate_index, channels, block; } Fixture;
/* name: tools/twinvq_gen SEED RATE_INDEX CHANNELS BLOCK AU_BYTES FRAMES: m22k 1 7 1 1024 94 20, m12k 3 9 1 1024 85 20, s44k 5 4 2 1024 160 16, m88k_960 4 1 1 960 21 20, m8k_960 9 11 1 960 60 20, s24k 10 6 2 1024 90 16, m8k 11 11 1 1024 74 24 (8 kHz at the width where the pitch branches of 3 and 4 differ) */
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
/* the access units of an .aus file: 4-byte big-endian length + bytes */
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

static void test_fixtures(void) {
    for (size_t f = 0; f < sizeof fixtures / sizeof fixtures[0]; f++) {
        char path[256]; size_t na, ng, k, nau; const uint8_t *au[64]; size_t len[64];
        snprintf(path, sizeof path, "tests/data/twinvq/twinvq_%s.aus", fixtures[f].name);
        uint8_t *aus = slurp(path, &na);
        snprintf(path, sizeof path, "tests/data/twinvq/twinvq_%s.s16", fixtures[f].name);
        int16_t *gold = (int16_t *)slurp(path, &ng);
        if (!aus || !gold) { CHECK(0, "%s: fixtures missing (run from the repository root)", fixtures[f].name); free(aus); free(gold); continue; }
        nau = split(aus, na, au, len, 64);
        const Fixture *x = &fixtures[f];
        const size_t per = (size_t)x->block * x->channels;
        CHECK(nau * per * 2u == ng, "%s: %zu units, %zu golden bytes", x->name, nau, ng);
        SautiAacTwinVq *t = sauti_aac_twinvq_new(x->rate_index, x->channels, x->block, len[0]);
        float *pcm = (float *)malloc(per * sizeof(float));
        double worst = 0;
        CHECK(t != NULL, "%s: new", x->name);
        for (k = 0; t && k < nau; k++) {
            SautiAacReason why;
            if (!sauti_aac_twinvq_decode(t, au[k], len[k], pcm, &why)) { CHECK(0, "%s: unit %zu refused", x->name, k); break; }
            const double w = worst_step(pcm, gold + k * per, per);
            if (w > worst) worst = w;
            CHECK(w <= 0.502, "%s: unit %zu differs from the reference decoder by %.3f steps", x->name, k, w);
        }
        printf("TwinVQ %-9s %zu units, %u ch, %u lines: worst difference to the reference decoder %.4f of a 16-bit step\n", x->name, nau, x->channels, x->block, worst);
        /* a copy of the state in the middle continues like the original */
        if (t && nau > 6u) {
            SautiAacTwinVq *a = sauti_aac_twinvq_new(x->rate_index, x->channels, x->block, len[0]), *b;
            float *p2 = (float *)malloc(per * sizeof(float));
            SautiAacReason why;
            for (k = 0; k < 5u; k++) (void)sauti_aac_twinvq_decode(a, au[k], len[k], pcm, &why);
            b = sauti_aac_twinvq_dup(a);
            CHECK(b != NULL, "dup");
            for (k = 5; b && k < nau; k++) {
                CHECK(sauti_aac_twinvq_decode(a, au[k], len[k], pcm, &why) && sauti_aac_twinvq_decode(b, au[k], len[k], p2, &why), "%s: continued decode", x->name);
                CHECK(memcmp(pcm, p2, per * sizeof(float)) == 0, "%s: copy differs at unit %zu", x->name, k);
            }
            /* a damaged unit is refused and changes nothing */
            if (b) {
                SautiAacTwinVq *c = sauti_aac_twinvq_dup(a);
                CHECK(!sauti_aac_twinvq_decode(c, au[0], 3u, p2, &why), "%s: a 3-byte unit must be refused", x->name);
                sauti_aac_twinvq_free(c);
            }
            sauti_aac_twinvq_free(a); sauti_aac_twinvq_free(b); free(p2);
        }
        sauti_aac_twinvq_free(t); free(pcm); free(aus); free(gold);
    }
}

/* atomic refusal: a unit that cannot be decoded leaves the state as it was */
static void test_atomic(void) {
    size_t na, ng; const uint8_t *au[64]; size_t len[64];
    uint8_t *aus = slurp("tests/data/twinvq/twinvq_s44k.aus", &na);
    int16_t *gold = (int16_t *)slurp("tests/data/twinvq/twinvq_s44k.s16", &ng);
    if (!aus || !gold) { CHECK(0, "fixtures missing"); free(aus); free(gold); return; }
    const size_t nau = split(aus, na, au, len, 64), per = 2048u;
    SautiAacTwinVq *t = sauti_aac_twinvq_new(4, 2, 1024, len[0]), *clone;
    float pcm[2048], pcm2[2048];
    SautiAacReason why;
    unsigned refused = 0;
    for (size_t k = 0; t && k < nau; k++) {
        clone = sauti_aac_twinvq_dup(t);
        /* units too short for their side information are refused; a refusal must not touch the state (any longer unit is a valid frame of another size: the fields have fixed widths) */
        static const size_t tiny[] = { 1u, 5u, 12u, 30u };
        for (size_t i = 0; i < sizeof tiny / sizeof tiny[0]; i++)
            if (!sauti_aac_twinvq_decode(t, au[k], tiny[i], pcm2, &why)) refused++;
            else { sauti_aac_twinvq_free(t); t = sauti_aac_twinvq_dup(clone); }          /* decoded as a frame of its own: go back to the copy */
        CHECK(sauti_aac_twinvq_decode(t, au[k], len[k], pcm, &why), "unit %zu", k);
        CHECK(sauti_aac_twinvq_decode(clone, au[k], len[k], pcm2, &why) && memcmp(pcm, pcm2, per * sizeof(float)) == 0, "unit %zu: the state changed by a refused unit", k);
        CHECK(worst_step(pcm, gold + k * per, per) <= 0.502, "unit %zu after refused units", k);
        sauti_aac_twinvq_free(clone);
    }
    CHECK(refused > 0, "no unit was refused");
    sauti_aac_twinvq_free(t); free(aus); free(gold);
    /* parameters */
    CHECK(sauti_aac_twinvq_new(13, 1, 1024, 100) == NULL, "rate index 13");
    CHECK(sauti_aac_twinvq_new(7, 0, 1024, 100) == NULL, "0 channels");
    CHECK(sauti_aac_twinvq_new(7, 3, 1024, 100) == NULL, "3 channels");
    CHECK(sauti_aac_twinvq_new(7, 1, 512, 100) == NULL, "512 lines");
    CHECK(sauti_aac_twinvq_new(7, 1, 1024, 2) == NULL, "2-byte unit");
}

/* random units of every size: no crash, no overflow (ASan / UBSan), the state stays usable */
static void test_random(void) {
    static const unsigned cfg[][3] = { { 7, 1, 1024 }, { 3, 2, 1024 }, { 1, 1, 960 }, { 11, 2, 960 }, { 9, 1, 1024 } };
    srand(7);
    for (size_t c = 0; c < sizeof cfg / sizeof cfg[0]; c++) {
        unsigned ok = 0, refused = 0;
        SautiAacTwinVq *t = sauti_aac_twinvq_new(cfg[c][0], cfg[c][1], cfg[c][2], 60);
        float *pcm = (float *)malloc(sizeof(float) * 2048u);
        for (unsigned i = 0; t && i < 3000u; i++) {
            uint8_t au[400]; const unsigned l = 2u + (unsigned)rand() % 398u; SautiAacReason why;
            for (unsigned j = 0; j < l; j++) au[j] = (uint8_t)(rand() >> 5);
            if (sauti_aac_twinvq_decode(t, au, l, pcm, &why)) ok++; else refused++;
        }
        CHECK(t != NULL && ok + refused == 3000u, "config %zu", c);
        printf("TwinVQ random units, config %zu: %u decoded, %u refused\n", c, ok, refused);
        sauti_aac_twinvq_free(t); free(pcm);
    }
}

/* Fail the selected allocation and track ownership, including duplicates. */
typedef struct {
    size_t calls,fail_at,live;
    void *blocks[1024];
} TvqAlloc;
static void *MAKTABASAUTI_CALL tvq_test_alloc(void *user,size_t size){
    TvqAlloc *a=(TvqAlloc *)user;
    a->calls++;
    CHECK(size>0,"zero allocation");
    if(a->fail_at==a->calls)return NULL;
    if(a->live>=sizeof a->blocks/sizeof a->blocks[0]){
        CHECK(0,"allocation tracker full");return NULL;
    }
    void *p=malloc(size);
    if(p)a->blocks[a->live++]=p;
    return p;
}
static void MAKTABASAUTI_CALL tvq_test_free(void *user,void *ptr){
    TvqAlloc *a=(TvqAlloc *)user;
    if(!ptr){CHECK(0,"allocator received free(NULL)");return;}
    size_t i=0;
    while(i<a->live&&a->blocks[i]!=ptr)i++;
    if(i==a->live){CHECK(0,"pointer not owned by allocator");return;}
    a->blocks[i]=a->blocks[--a->live];
    free(ptr);
}
static void test_allocator(void){
    for(size_t f=0;f<sizeof fixtures/sizeof fixtures[0];f++){
        char path[256];size_t na=0;
        const uint8_t *au[64];size_t len[64];
        const Fixture *cfg=&fixtures[f];
        snprintf(path,sizeof path,"tests/data/twinvq/twinvq_%s.aus",cfg->name);
        uint8_t *aus=slurp(path,&na);
        if(!aus){CHECK(0,"%s: allocator fixture missing",cfg->name);continue;}
        size_t nau=split(aus,na,au,len,64);
        if(nau<2u){CHECK(0,"%s: allocator fixture too short",cfg->name);free(aus);continue;}
        TvqAlloc a={0};
        maktabasauti_allocator_t allocator={sizeof allocator,&a,tvq_test_alloc,NULL,tvq_test_free};
        const size_t per=(size_t)cfg->block*cfg->channels;
        float pcm[2048],expected[2048],sentinel[2048];
        double spec[2][1024];
        SautiAacReason why;
        /* Both constructor allocation sites must unwind without leaks. */
        for(size_t fail=1;fail<=2;fail++){
            a.fail_at=a.calls+fail;
            SautiAacTwinVq *bad=sauti_aac_twinvq_new_with_allocator(cfg->rate_index,cfg->channels,cfg->block,len[0],&allocator,&why);
            CHECK(!bad&&why==SAUTI_AAC_REASON_NO_MEMORY,"%s: constructor accepted or misclassified allocation failure %zu",cfg->name,fail);
            sauti_aac_twinvq_free(bad);
            CHECK(a.live==0,"%s: constructor leaked",cfg->name);
        }
        a.fail_at=0;
        maktabasauti_allocator_t invalid=allocator;invalid.free=NULL;
        size_t calls=a.calls;
        SautiAacTwinVq *bad=sauti_aac_twinvq_new_with_allocator(cfg->rate_index,cfg->channels,cfg->block,len[0],&invalid,&why);
        CHECK(!bad&&a.calls==calls,"%s: invalid allocator accepted",cfg->name);
        sauti_aac_twinvq_free(bad);
        invalid=allocator;invalid.struct_size=(uint32_t)offsetof(maktabasauti_allocator_t,free);
        bad=sauti_aac_twinvq_new_with_allocator(cfg->rate_index,cfg->channels,cfg->block,len[0],&invalid,&why);
        CHECK(!bad&&a.calls==calls,"%s: truncated allocator accepted",cfg->name);
        sauti_aac_twinvq_free(bad);
        SautiAacTwinVq *t=sauti_aac_twinvq_new_with_allocator(cfg->rate_index,cfg->channels,cfg->block,len[0],&allocator,&why);
        SautiAacTwinVq *ref=sauti_aac_twinvq_new(cfg->rate_index,cfg->channels,cfg->block,len[0]);
        CHECK(t&&ref&&a.live==2,"%s: custom constructor",cfg->name);
        if(t&&ref){
            calls=a.calls;
            CHECK(sauti_aac_twinvq_decode(t,au[0],len[0],pcm,&why),"%s: warm-up custom",cfg->name);
            CHECK(a.calls==calls+1&&a.live==2,"%s: warm-up allocation count",cfg->name);
            CHECK(sauti_aac_twinvq_decode(ref,au[0],len[0],expected,&why),"%s: warm-up default",cfg->name);
            CHECK(!memcmp(pcm,expected,per*sizeof(float)),"%s: warm-up PCM differs",cfg->name);
            unsigned ws=0,shape=0,ws2=0,shape2=0;
            for(unsigned ch=0;ch<cfg->channels;ch++)
                memcpy(spec[ch],sauti_aac_twinvq_last_spectrum(t,ch,&ws,&shape),cfg->block*sizeof(double));
            for(size_t fail=1;fail<=2;fail++){
                a.fail_at=a.calls+fail;
                SautiAacTwinVq *dup=sauti_aac_twinvq_dup(t);
                CHECK(!dup,"%s: duplicate accepted allocation failure %zu",cfg->name,fail);
                sauti_aac_twinvq_free(dup);
                CHECK(a.live==2,"%s: duplicate failure leaked",cfg->name);
            }
            a.fail_at=0;calls=a.calls;
            SautiAacTwinVq *dup=sauti_aac_twinvq_dup(t);
            CHECK(dup&&a.live==4&&a.calls==calls+2,"%s: custom duplicate",cfg->name);
            for(size_t k=1;k<nau;k++){
                for(size_t i=0;i<per;i++)sentinel[i]=pcm[i]=123.25f;
                a.fail_at=a.calls+1;calls=a.calls;
                CHECK(!sauti_aac_twinvq_decode(t,au[k],len[k],pcm,&why)&&why==SAUTI_AAC_REASON_NO_MEMORY,"%s: OOM frame %zu decoded or misclassified",cfg->name,k);
                CHECK(a.calls==calls+1&&a.live==(dup?4u:2u),"%s: frame failure allocation accounting",cfg->name);
                CHECK(!memcmp(pcm,sentinel,per*sizeof(float)),"%s: OOM changed PCM",cfg->name);
                for(unsigned ch=0;ch<cfg->channels;ch++){
                    const double *sp=sauti_aac_twinvq_last_spectrum(t,ch,&ws2,&shape2);
                    CHECK(ws==ws2&&shape==shape2&&!memcmp(sp,spec[ch],cfg->block*sizeof(double)),"%s: OOM changed spectrum",cfg->name);
                }
                a.fail_at=0;calls=a.calls;
                CHECK(sauti_aac_twinvq_decode(t,au[k],len[k],pcm,&why),"%s: retry %zu",cfg->name,k);
                CHECK(a.calls==calls+1&&a.live==(dup?4u:2u),"%s: frame must use exactly one allocation",cfg->name);
                CHECK(sauti_aac_twinvq_decode(ref,au[k],len[k],expected,&why),"%s: default frame %zu",cfg->name,k);
                CHECK(!memcmp(pcm,expected,per*sizeof(float)),"%s: OOM retry PCM differs",cfg->name);
                if(dup){
                    CHECK(sauti_aac_twinvq_decode(dup,au[k],len[k],expected,&why),"%s: duplicate frame %zu",cfg->name,k);
                    CHECK(!memcmp(pcm,expected,per*sizeof(float)),"%s: duplicate PCM differs",cfg->name);
                }
                for(unsigned ch=0;ch<cfg->channels;ch++)
                    memcpy(spec[ch],sauti_aac_twinvq_last_spectrum(t,ch,&ws,&shape),cfg->block*sizeof(double));
            }
            sauti_aac_twinvq_free(dup);
        }
        sauti_aac_twinvq_free(t);sauti_aac_twinvq_free(ref);
        CHECK(a.live==0,"%s: allocator leaked %zu blocks",cfg->name,a.live);
        free(aus);
    }
    puts("TwinVQ allocator: constructor/duplicate OOM, frame OOM/retry, PCM, spectrum and allocation ownership");
}

/* through the engine: an MP4 with the AudioSpecificConfig of object type 7 */
static void test_engine(void) {
    maktabasauti_open_params_t p; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; size_t ng;
    int16_t *gold = (int16_t *)slurp("tests/data/twinvq/twinvq_m22k.s16", &ng);
    size_t nfile; uint8_t *file = slurp("tests/data/twinvq/twinvq_m22k.mp4", &nfile);
    float *pcm = (float *)malloc(20u * 1024u * sizeof(float)); size_t got = 0, total = 0; maktabasauti_result_t r;
    if (!gold || !file || !pcm) { CHECK(0, "mp4 fixture missing"); free(gold); free(file); free(pcm); return; }
    TvqAlloc a={0};
    maktabasauti_allocator_t allocator={sizeof allocator,&a,tvq_test_alloc,NULL,tvq_test_free};
    memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION;
    p.allocator=&allocator;
    CHECK(maktabasauti_io_from_memory(file, nfile, NULL, &p.io) == MAKTABASAUTI_OK, "io");
    r = maktabasauti_decoder_open(&p, &d);
    CHECK(r == MAKTABASAUTI_OK, "open %d", (int)r);
    if (d) {
        info.struct_size = sizeof info; (void)maktabasauti_decoder_get_info(d, &info);
        CHECK(info.channels == 1u && info.sample_rate == 22050u && !strcmp(info.codec_profile, "TwinVQ"), "info: %u ch %u Hz %s", (unsigned)info.channels, (unsigned)info.sample_rate, info.codec_profile);
        /* A fresh decoder already holds its first access unit. Deny the next
         * allocation, then reset after the public sticky error. */
        for (size_t i = 0; i < 1024u; i++) pcm[i] = 123.25f;
        a.fail_at = a.calls + 1u;
        r = maktabasauti_decoder_read(d, pcm, 1024, MAKTABASAUTI_FORMAT_F32, &got);
        CHECK(r == MAKTABASAUTI_E_NO_MEMORY && got == 0, "engine frame OOM: %d, %zu samples", (int)r, got);
        for (size_t i = 0; i < 1024u; i++) CHECK(pcm[i] == 123.25f, "engine frame OOM changed PCM");
        a.fail_at = 0;
        CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_OK, "engine reset after OOM");
        for (;;) {
            if (total > 20u * 1024u) { CHECK(0, "engine output overflow"); break; }
            float extra[1024];
            r = maktabasauti_decoder_read(d, total == 20u * 1024u ? extra : pcm + total, 1024, MAKTABASAUTI_FORMAT_F32, &got);
            total += got;
            if (r != MAKTABASAUTI_OK) { CHECK(r == MAKTABASAUTI_EOF, "read %d", (int)r); break; }
        }
        CHECK(total == 20u * 1024u, "%zu frames", total);
        if (total == 20u * 1024u) CHECK(worst_step(pcm, gold, total) <= 0.502, "engine PCM differs from the reference decoder by %.3f steps", worst_step(pcm, gold, total));
        { uint64_t actual = 0; float buf[1024];
          CHECK(maktabasauti_decoder_seek(d, 7u * 1024u + 100u, 0u, &actual) == MAKTABASAUTI_OK && actual == 7u * 1024u + 100u, "seek");
          CHECK(maktabasauti_decoder_read(d, buf, 1024, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 1024u, "read after seek");
          if (got == 1024u) CHECK(worst_step(buf, gold + 7u * 1024u + 100u, 1024u) <= 0.502, "PCM after seek differs (LTP and overlap history rebuilt from the start)"); }
        maktabasauti_decoder_close(d);
    }
    CHECK(a.calls>0&&a.live==0,"public engine allocator: %zu calls, %zu live blocks",a.calls,a.live);
    free(gold); free(file); free(pcm);
}

/* Independent, MSB-first LOAS writer. The AU bytes are the original
 * TwinVQ fixture bytes, not generated by the LATM parser under test. */
typedef struct { uint8_t bytes[8194]; size_t bits; int bad; } TvqLoas;
static void tvq_put(TvqLoas *w,unsigned n,unsigned value){
    if(n>32u||w->bits+n>sizeof(w->bytes)*8u){w->bad=1;return;}
    for(unsigned i=n;i>0;i--,w->bits++)
        if((value>>(i-1u))&1u)w->bytes[w->bits/8u]|=(uint8_t)(0x80u>>(w->bits%8u));
}
static size_t tvq_loas_element(TvqLoas *w,const Fixture *cfg,const uint8_t **au,
    const size_t *len,unsigned group,unsigned version,unsigned type,unsigned same,unsigned explicit_rate,unsigned other){
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    if(!group||group>64u||cfg->rate_index>12u)return 0;
    memset(w,0,sizeof *w);w->bits=24u;
    tvq_put(w,1,same);
    if(!same){
        tvq_put(w,1,version);
        if(version){tvq_put(w,1,0);tvq_put(w,2,0);tvq_put(w,8,255);}
        tvq_put(w,1,1);tvq_put(w,6,group-1u);tvq_put(w,4,0);tvq_put(w,3,0);
        if(version){tvq_put(w,2,0);tvq_put(w,8,(explicit_rate?40u:16u)+3u);}
        tvq_put(w,5,7);tvq_put(w,4,explicit_rate?15u:cfg->rate_index);
        if(explicit_rate)tvq_put(w,24,rates[cfg->rate_index]);
        tvq_put(w,4,cfg->channels);tvq_put(w,1,cfg->block==960u);tvq_put(w,1,0);tvq_put(w,1,0);
        if(version)tvq_put(w,3,0);
        tvq_put(w,3,type);
        if(type==0u)tvq_put(w,8,255);
        else if(type==1u&&len[0]>=20u&&len[0]<=531u)tvq_put(w,9,(unsigned)len[0]-20u);
        else return 0;
        tvq_put(w,1,other);
        if(other){tvq_put(w,version?2u:1u,0);tvq_put(w,8,5);}
        tvq_put(w,1,0); /* no StreamMuxConfig CRC */
    }
    for(unsigned k=0;k<group;k++){
        if(!len[k]||len[k]>8184u||(type==1u&&len[k]!=len[0]))return 0;
        if(type==0u){
            size_t n=len[k];
            while(n>=255u){tvq_put(w,8,255);n-=255u;}
            tvq_put(w,8,(unsigned)n);
        }
        for(size_t i=0;i<len[k];i++)tvq_put(w,8,au[k][i]);
    }
    if(other)tvq_put(w,5,21);
    const size_t bytes=(w->bits+7u)/8u,n=bytes-3u;
    if(w->bad||!n||n>8191u)return 0;
    w->bytes[0]=0x56;w->bytes[1]=(uint8_t)(0xe0u|(n>>8));w->bytes[2]=(uint8_t)n;
    return bytes;
}
/* Transport-only vectors: no claim that these arbitrary payloads are audio. */
static void test_loas_boundaries(void){
    uint8_t raw[531],out[8191u+7u*64u];uint16_t lens[64];const uint8_t *au[64];size_t len[64];
    unsigned count=0,cases=0;
    for(size_t i=0;i<sizeof raw;i++)raw[i]=(uint8_t)(i*37u+11u);
    for(unsigned i=0;i<64u;i++){au[i]=raw;len[i]=255u;}
    for(unsigned index=0;index<13u;index++)for(unsigned ch=1;ch<=2u;ch++)
    for(unsigned small=0;small<2u;small++)for(unsigned version=0;version<2u;version++)
    for(unsigned type=0;type<2u;type++)for(unsigned explicit_rate=0;explicit_rate<2u;explicit_rate++){
        Fixture cfg={"transport",index,ch,small?960u:1024u};
        TvqLoas w;SautiAacLatmState st;sauti_aac_latm_state_init(&st);
        size_t bytes=tvq_loas_element(&w,&cfg,au,len,1u,version,type,0u,explicit_rate,0u);
        CHECK(bytes>3u,"LATM matrix writer");
        if(bytes<=3u)continue;
        int rc=sauti_aac_latm_convert_element(&st,w.bytes+3u,bytes-3u,out,sizeof out,lens,64u,&count);
        CHECK(rc==1&&count==1u&&lens[0]==262u&&out[6]==0x5c&&
            ((out[2]>>2)&15u)==index&&(((out[2]&1u)<<2)|(out[3]>>6))==ch&&
            ((out[3]>>4)&1u)==small&&!memcmp(out+7u,raw,255u),"LATM matrix %u",cases);
        cases++;
    }
    const Fixture cfg={"transport",7u,1u,1024u};
    for(unsigned type=0;type<2u;type++){
        static const size_t lengths[]={20u,254u,255u,256u,510u,511u,531u};
        for(size_t i=0;i<sizeof lengths/sizeof lengths[0];i++){
            len[0]=lengths[i];TvqLoas w;SautiAacLatmState st;sauti_aac_latm_state_init(&st);
            size_t bytes=tvq_loas_element(&w,&cfg,au,len,1u,0u,type,0u,0u,0u);
            if(bytes<=3u){CHECK(0,"LATM length writer");continue;}
            CHECK(sauti_aac_latm_convert_element(&st,w.bytes+3u,bytes-3u,out,sizeof out,lens,64u,&count)==1&&
                count==1u&&lens[0]==7u+len[0]&&!memcmp(out+7u,raw,len[0]),"LATM length %zu type %u",len[0],type);
            cases++;
        }
        for(unsigned i=0;i<64u;i++)len[i]=20u;
        TvqLoas w;SautiAacLatmState st,before;sauti_aac_latm_state_init(&st);before=st;
        size_t bytes=tvq_loas_element(&w,&cfg,au,len,64u,1u,type,0u,1u,1u);
        if(bytes<=3u){CHECK(0,"LATM 64 subframes writer");continue;}
        CHECK(sauti_aac_latm_convert_element(&st,w.bytes+3u,bytes-3u,out,sizeof out,lens,63u,&count)!=1&&
            !count&&!memcmp(&st,&before,sizeof st),"LATM 64 subframes capacity/state");
        int rc=sauti_aac_latm_convert_element(&st,w.bytes+3u,bytes-3u,out,sizeof out,lens,64u,&count);
        CHECK(rc==1&&count==64u,"LATM 64 subframes");
        if(rc==1&&count==64u)for(unsigned i=0;i<count;i++)
            CHECK(lens[i]==27u&&!memcmp(out+27u*i+7u,raw,20u),"LATM 64 subframes payload");
        cases++;
    }
    /* Reject unsupported AOT, reserved rates, PCE, core dependency,
     * extensionFlag, multi-program/layer and reserved frameLengthType. */
    len[0]=20u;
    TvqLoas w;size_t bytes=tvq_loas_element(&w,&cfg,au,len,1u,0u,0u,0u,0u,0u);
    if(bytes<=3u){CHECK(0,"LATM negative writer");return;}
    static const unsigned bad[][3]={{40u,5u,21u},{45u,4u,13u},{49u,4u,0u},{54u,1u,1u},{55u,1u,1u},
                                    {33u,4u,1u},{37u,3u,1u},{56u,3u,2u}};
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++){
        TvqLoas broken=w;
        for(unsigned j=0;j<bad[i][1];j++){
            size_t bit=bad[i][0]+j;uint8_t mask=(uint8_t)(0x80u>>(bit%8u));
            broken.bytes[bit/8u]=(uint8_t)((broken.bytes[bit/8u]&~mask)|
                (((bad[i][2]>>(bad[i][1]-1u-j))&1u)?mask:0u));
        }
        SautiAacLatmState st,before;sauti_aac_latm_state_init(&st);before=st;
        CHECK(sauti_aac_latm_convert_element(&st,broken.bytes+3u,bytes-3u,out,sizeof out,lens,64u,&count)!=1&&
            !count&&!memcmp(&st,&before,sizeof st),"LATM unsupported config %zu",i);
    }
    printf("TwinVQ LATM transport-only: %u valid vectors, 8 unsupported configs\n",cases);
}

/* Independent TS mux: PAT/PMT with MPEG CRC32, PES with exact packet
 * lengths, adaptation-field stuffing, 188/192/204-byte transport packets. */
typedef struct { uint8_t *p; size_t len,cap; unsigned packet; } TvqTs;
static uint32_t tvq_psi_crc(const uint8_t *p,size_t n){
    uint32_t crc=0xffffffffu;
    for(size_t i=0;i<n;i++){
        crc^=(uint32_t)p[i]<<24;
        for(unsigned b=0;b<8u;b++)crc=(crc<<1)^((crc&0x80000000u)?0x04c11db7u:0u);
    }
    return crc;
}
static int tvq_ts_packet(TvqTs *t,unsigned pid,unsigned start,unsigned cc,const uint8_t *p,size_t n){
    if(n>184u||t->len>t->cap||t->packet>t->cap-t->len)return 0;
    uint8_t *base=t->p+t->len,*q=base+(t->packet==192u?4u:0u);
    memset(base,0xff,t->packet);
    if(t->packet==192u)memset(base,0,4u);
    q[0]=0x47;q[1]=(uint8_t)((start?0x40u:0u)|(pid>>8));q[2]=(uint8_t)pid;
    q[3]=(uint8_t)((n==184u?0x10u:0x30u)|(cc&15u));
    if(n<184u){q[4]=(uint8_t)(183u-n);if(n<183u)q[5]=0;}
    memcpy(q+188u-n,p,n);t->len+=t->packet;return 1;
}
static int tvq_ts_psi(TvqTs *t,unsigned pid,const uint8_t *section,size_t n){
    uint8_t p[184];if(n+5u>sizeof p)return 0;
    p[0]=0;memcpy(p+1u,section,n);uint32_t crc=tvq_psi_crc(section,n);
    for(unsigned i=0;i<4u;i++)p[n+1u+i]=(uint8_t)(crc>>(24u-8u*i));
    return tvq_ts_packet(t,pid,1u,0u,p,n+5u);
}
static size_t tvq_mux_ts(uint8_t *out,size_t cap,unsigned packet,const uint8_t *es,size_t bytes){
    static const uint8_t pat[]={0,0xb0,13,0,1,0xc1,0,0,0,1,0xe1,0};
    static const uint8_t pmt[]={2,0xb0,18,0,1,0xc1,0,0,0xe1,1,0xf0,0,0x11,0xe1,1,0xf0,0};
    TvqTs t={out,0,cap,packet};unsigned cc=0;
    if(!tvq_ts_psi(&t,0,pat,sizeof pat)||!tvq_ts_psi(&t,0x100,pmt,sizeof pmt))return 0;
    for(size_t at=0;at<bytes;){
        uint8_t pes[409];size_t n=bytes-at;if(n>400u)n=400u;
        memset(pes,0,9u);pes[2]=1;pes[3]=0xc0;pes[4]=(uint8_t)((n+3u)>>8);pes[5]=(uint8_t)(n+3u);pes[6]=0x80;
        memcpy(pes+9u,es+at,n);
        for(size_t k=0;k<n+9u;){
            size_t take=n+9u-k;if(take>184u)take=184u;
            if(!tvq_ts_packet(&t,0x101,k==0,cc++,pes+k,take))return 0;
            k+=take;
        }
        at+=n;
    }
    /* Ensure the transport probe can inspect at least five packets. */
    while(t.len<5u*packet){
        uint8_t stuffing[184];memset(stuffing,0xff,sizeof stuffing);
        if(!tvq_ts_packet(&t,0x1fff,0,0,stuffing,sizeof stuffing))return 0;
    }
    return t.len;
}
static unsigned test_ts_stream(const Fixture *cfg,const uint8_t *es,size_t bytes,const int16_t *gold,size_t nau){
    unsigned passed=0;
    const size_t cap=bytes*4u+204u*8u,per=(size_t)cfg->block*cfg->channels;
    uint8_t *ts=(uint8_t *)malloc(cap);
    if(!ts){CHECK(0,"TS buffer");return 0;}
    static const unsigned packets[]={188u,192u,204u};
    for(size_t i=0;i<sizeof packets/sizeof packets[0];i++){
        const size_t n=tvq_mux_ts(ts,cap,packets[i],es,bytes);
        if(!n){CHECK(0,"TS mux");continue;}
        maktabasauti_open_params_t p; maktabasauti_decoder_t *d=NULL;
        memset(&p,0,sizeof p);p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;p.name_hint="twinvq.ts";
        if(maktabasauti_io_from_memory(ts,n,NULL,&p.io)!=MAKTABASAUTI_OK){CHECK(0,"TS IO");continue;}
        maktabasauti_result_t r=maktabasauti_decoder_open(&p,&d);
        CHECK(r==MAKTABASAUTI_OK&&d,"%s: TS %u open %d",cfg->name,packets[i],(int)r);
        if(!d){if(p.io.close)p.io.close(p.io.user);continue;}
        maktabasauti_stream_info_t info;memset(&info,0,sizeof info);info.struct_size=sizeof info;
        CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&
            info.channels==cfg->channels&&!strcmp(info.codec_profile,"TwinVQ")&&!strcmp(info.container_name,"mpegts")&&
            info.total_frames==nau*cfg->block,"%s: TS metadata",cfg->name);
        float pcm[2048];size_t got=0;
        for(size_t k=0;k<nau;k++){
            r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
            if(r!=MAKTABASAUTI_OK||got!=cfg->block){CHECK(0,"%s: TS read %zu (%d, %zu)",cfg->name,k,(int)r,got);break;}
            CHECK(worst_step(pcm,gold+k*per,per)<=0.502,"%s: TS PCM %zu",cfg->name,k);
        }
        CHECK(maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_EOF&&!got,"%s: TS EOF",cfg->name);
        uint64_t actual=0,target=5u*cfg->block+17u;
        CHECK(maktabasauti_decoder_seek(d,target,0,&actual)==MAKTABASAUTI_OK&&actual==target,"%s: TS seek",cfg->name);
        r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
        CHECK(r==MAKTABASAUTI_OK&&got==cfg->block&&worst_step(pcm,gold+target*cfg->channels,per)<=0.502,"%s: TS seek PCM",cfg->name);
        CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK,"%s: TS reset",cfg->name);
        r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
        CHECK(r==MAKTABASAUTI_OK&&got==cfg->block&&worst_step(pcm,gold,per)<=0.502,"%s: TS reset PCM",cfg->name);
        maktabasauti_decoder_close(d);passed++;
    }
    free(ts);return passed;
}

/* Non-seekable input. Opening can read a probe prefix; arm temporary
 * starvation only afterwards, and use a longer stream to exercise it. */
typedef struct { const uint8_t *p;size_t len,pos,chunk,calls,blocked,closed;int armed; } TvqLive;
static int64_t MAKTABASAUTI_CALL tvq_live_read(void *user,void *dst,size_t bytes){
    TvqLive *s=(TvqLive *)user;
    if(s->armed&&++s->calls%7u==0u){s->blocked++;return MAKTABASAUTI_E_WOULD_BLOCK;}
    if(bytes>s->len-s->pos)bytes=s->len-s->pos;
    if(bytes>s->chunk)bytes=s->chunk;
    memcpy(dst,s->p+s->pos,bytes);s->pos+=bytes;return (int64_t)bytes;
}
static void MAKTABASAUTI_CALL tvq_live_close(void *user){((TvqLive *)user)->closed++;}
static maktabasauti_result_t tvq_live_open(TvqLive *s,TvqAlloc *a,maktabasauti_decoder_t **d){
    maktabasauti_open_params_t p;memset(&p,0,sizeof p);p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.codec="aac-loas";p.name_hint="twinvq.loas";
    p.io.struct_size=sizeof p.io;p.io.user=s;p.io.read=tvq_live_read;p.io.close=tvq_live_close;
    maktabasauti_allocator_t allocator={sizeof allocator,a,tvq_test_alloc,NULL,tvq_test_free};
    p.allocator=&allocator;
    return maktabasauti_decoder_open(&p,d);
}
static unsigned test_live_stream(const Fixture *cfg,const uint8_t *file,size_t size,const int16_t *gold,size_t nau){
    TvqLive s={file,size,0,5u,0,0,0,0};TvqAlloc a={0};maktabasauti_decoder_t *d=NULL;
    maktabasauti_result_t r=tvq_live_open(&s,&a,&d);
    CHECK(r==MAKTABASAUTI_OK&&d,"%s: live LOAS open %d",cfg->name,(int)r);
    if(!d){CHECK(!a.live&&!s.closed,"failed live open ownership");return 0;}
    s.armed=1;
    maktabasauti_stream_info_t info;memset(&info,0,sizeof info);info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&
          info.channels==cfg->channels&&!strcmp(info.codec_profile,"TwinVQ")&&
          info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH&&!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE),"%s: live info",cfg->name);
    uint64_t actual=0;
    CHECK(maktabasauti_decoder_seek(d,0,0,&actual)==MAKTABASAUTI_E_NOT_SEEKABLE,"%s: live seek",cfg->name);
    CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_E_NOT_SEEKABLE,"%s: live reset",cfg->name);
    const size_t frames=nau*cfg->block,initial=a.live;
    size_t done=0,attempts=0;
    float pcm[514];
    while(done<frames&&attempts++<frames*2u+1024u){
        size_t got=0,want=frames-done;if(want>257u)want=257u;
        r=maktabasauti_decoder_read(d,pcm,want,MAKTABASAUTI_FORMAT_F32,&got);
        if((r!=MAKTABASAUTI_OK&&r!=MAKTABASAUTI_E_WOULD_BLOCK)||got>want||(!got&&r==MAKTABASAUTI_OK)){
            CHECK(0,"%s: live read %d %zu",cfg->name,(int)r,got);break;
        }
        CHECK(worst_step(pcm,gold+done*cfg->channels,got*cfg->channels)<=0.502,"%s: live PCM",cfg->name);
        done+=got;CHECK(a.live==initial,"%s: live allocation growth",cfg->name);
    }
    CHECK(done==frames,"%s: live length",cfg->name);
    size_t got=0;unsigned retry=0;
    do{r=maktabasauti_decoder_read(d,pcm,1u,MAKTABASAUTI_FORMAT_F32,&got);}while(r==MAKTABASAUTI_E_WOULD_BLOCK&&++retry<1024u);
    CHECK(r==MAKTABASAUTI_EOF&&!got,"%s: live EOF",cfg->name);
    maktabasauti_decoder_close(d);CHECK(!a.live&&s.closed==1u,"%s: live ownership",cfg->name);
    return 1;
}
static void test_live_long(const Fixture *cfg,const uint8_t *file,size_t size,const uint8_t **au,const size_t *len,size_t nau){
    /* 32 KiB is beyond the library's 16 KiB probe. Each repeated
     * cycle starts with the same StreamMuxConfig, not a decoder reset. */
    const size_t repeats=32768u/size+2u,total_units=repeats*nau;
    const size_t per=(size_t)cfg->block*cfg->channels;
    uint8_t *stream=(uint8_t *)malloc(size*repeats);
    SautiAacTwinVq *ref=sauti_aac_twinvq_new(cfg->rate_index,cfg->channels,cfg->block,len[0]);
    if(!stream||!ref){CHECK(0,"long live setup");free(stream);sauti_aac_twinvq_free(ref);return;}
    for(size_t i=0;i<repeats;i++)memcpy(stream+i*size,file,size);
    TvqLive s={stream,size*repeats,0,5u,0,0,0,0};TvqAlloc a={0};maktabasauti_decoder_t *d=NULL;
    maktabasauti_result_t r=tvq_live_open(&s,&a,&d);
    CHECK(r==MAKTABASAUTI_OK&&d,"long live open %d",(int)r);
    if(d){
        CHECK(s.pos<s.len,"long live must not buffer entire source at open");s.armed=1;
        const size_t initial=a.live;float expected[2048],pcm[2048];size_t completed=0,attempts=0;SautiAacReason why;
        for(size_t k=0;k<total_units;k++){
            if(!sauti_aac_twinvq_decode(ref,au[k%nau],len[k%nau],expected,&why)){CHECK(0,"long reference AU %zu",k);break;}
            size_t done=0;
            while(done<cfg->block&&attempts++<total_units*2048u){
                size_t got=0;
                r=maktabasauti_decoder_read(d,pcm,cfg->block-done,MAKTABASAUTI_FORMAT_F32,&got);
                if((r!=MAKTABASAUTI_OK&&r!=MAKTABASAUTI_E_WOULD_BLOCK)||got>cfg->block-done||(!got&&r==MAKTABASAUTI_OK)){
                    CHECK(0,"long live read %d %zu",(int)r,got);break;
                }
                CHECK(!memcmp(pcm,expected+done*cfg->channels,got*cfg->channels*sizeof(float)),"long live PCM %zu",k);
                done+=got;CHECK(a.live==initial,"long live allocation growth");
            }
            if(done!=cfg->block)break;
            completed++;
        }
        CHECK(completed==total_units&&s.blocked>0,"long live %zu/%zu AUs, %zu blocks",completed,total_units,s.blocked);
        size_t got=0;unsigned retry=0;
        do{r=maktabasauti_decoder_read(d,pcm,1u,MAKTABASAUTI_FORMAT_F32,&got);}while(r==MAKTABASAUTI_E_WOULD_BLOCK&&++retry<1024u);
        CHECK(r==MAKTABASAUTI_EOF&&!got,"long live EOF");
        printf("TwinVQ long live: %zu AUs, %zu WOULD_BLOCK, %zu bytes, constant live allocation count\n",completed,s.blocked,s.len);
        maktabasauti_decoder_close(d);CHECK(!a.live&&s.closed==1u,"long live ownership");
    }else CHECK(!a.live&&!s.closed,"failed long live ownership");
    (void)per;free(stream);sauti_aac_twinvq_free(ref);
}

/* A valid first element followed by a broken one must not become a
 * clean, shorter stream. Check both the seekable scan path and live read.
 * TS indexes the elementary stream during open and must refuse it there. */
static unsigned test_transport_damage(const Fixture *cfg,const uint8_t *file,size_t size,
    const int16_t *gold,const uint8_t **au,const size_t *len,unsigned group,unsigned version,unsigned type,
    unsigned explicit_rate,unsigned other){
    if(size<3u){CHECK(0,"damage source");return 0;}
    const size_t prefix=3u+(((size_t)file[1]&31u)<<8)+file[2];
    if(prefix>size){CHECK(0,"damage prefix");return 0;}
    static const uint8_t tails[][4]={{0x56,0,0,0},{0x56,0xe0,0,0},
        {0x56,0xe0,2,0x80},{0x56,0xe0,0,0},{0x00,0xe0,1,0x80},{0x56,0xe0,1,0x80}};
    static const size_t lengths[]={1u,2u,4u,3u,4u,4u};
    static const maktabasauti_result_t errors[]={MAKTABASAUTI_E_TRUNCATED,MAKTABASAUTI_E_TRUNCATED,
        MAKTABASAUTI_E_TRUNCATED,MAKTABASAUTI_E_CORRUPT_DATA,MAKTABASAUTI_E_CORRUPT_DATA,
        MAKTABASAUTI_E_CORRUPT_DATA,MAKTABASAUTI_E_UNSUPPORTED_FEATURE};
    Fixture changed=*cfg;changed.rate_index=(cfg->rate_index+1u)%13u;
    TvqLoas w;size_t changed_bytes=tvq_loas_element(&w,&changed,au,len,group,version,type,0u,explicit_rate,other);
    if(!changed_bytes){CHECK(0,"damage changed config writer");return 0;}
    uint8_t *bad=(uint8_t *)malloc(prefix+changed_bytes+4u);
    size_t ts_cap=(prefix+changed_bytes+4u)*4u+204u*8u;
    uint8_t *ts=(uint8_t *)malloc(ts_cap);
    if(!bad||!ts){CHECK(0,"damage buffers");free(bad);free(ts);return 0;}
    memcpy(bad,file,prefix);
    unsigned cases=0;
    const size_t per=(size_t)cfg->block*cfg->channels;
    for(unsigned k=0;k<7u;k++){
        size_t tail=k<6u?lengths[k]:changed_bytes,n=prefix+tail;
        memcpy(bad+prefix,k<6u?tails[k]:w.bytes,tail);
        for(unsigned live=0;live<2u;live++){
            TvqLive s={bad,n,0,5u,0,0,0,0};TvqAlloc a={0};
            maktabasauti_decoder_t *d=NULL;maktabasauti_result_t r;
            if(live)r=tvq_live_open(&s,&a,&d);
            else{
                maktabasauti_open_params_t p;memset(&p,0,sizeof p);p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
                p.codec="aac-loas";
                if(maktabasauti_io_from_memory(bad,n,NULL,&p.io)!=MAKTABASAUTI_OK){CHECK(0,"damage IO");continue;}
                r=maktabasauti_decoder_open(&p,&d);
                if(!d&&p.io.close)p.io.close(p.io.user);
            }
            CHECK(r==MAKTABASAUTI_OK&&d,"%s: damaged LOAS open %u/%u (%d)",cfg->name,k,live,(int)r);
            if(!d)continue;
            maktabasauti_stream_info_t info;memset(&info,0,sizeof info);info.struct_size=sizeof info;
            CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH,
                  "%s: scan advertised clean truncated length",cfg->name);
            float pcm[2048];size_t got=0;
            for(unsigned pass=0;pass<(live?1u:2u);pass++){
                for(unsigned sf=0;sf<group;sf++){
                    r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
                    CHECK(r==MAKTABASAUTI_OK&&got==cfg->block&&worst_step(pcm,gold+sf*per,per)<=0.502,
                          "%s: damaged LOAS valid prefix",cfg->name);
                }
                for(unsigned retry=0;retry<2u;retry++){
                    got=99u;
                    r=maktabasauti_decoder_read(d,pcm,1u,MAKTABASAUTI_FORMAT_F32,&got);
                    CHECK(r==errors[k]&&!got,"%s: LOAS damage %u/%u returned %d expected %d, %zu samples",
                          cfg->name,k,live,(int)r,(int)errors[k],got);
                }
                if(!live&&pass==0u)CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK,"%s: reset after damaged LOAS",cfg->name);
            }
            maktabasauti_decoder_close(d);
            if(live)CHECK(!a.live&&s.closed==1u,"damaged live ownership");
            cases++;
        }
        size_t ts_bytes=tvq_mux_ts(ts,ts_cap,188u,bad,n);
        if(!ts_bytes){CHECK(0,"damaged TS mux");continue;}
        maktabasauti_open_params_t p;maktabasauti_decoder_t *d=NULL;
        memset(&p,0,sizeof p);p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;p.codec="aac-mp4";
        if(maktabasauti_io_from_memory(ts,ts_bytes,NULL,&p.io)!=MAKTABASAUTI_OK){CHECK(0,"damaged TS IO");continue;}
        maktabasauti_result_t r=maktabasauti_decoder_open(&p,&d);
        CHECK(r!=MAKTABASAUTI_OK&&!d,"%s: TS damage %u accepted",cfg->name,k);
        if(d)maktabasauti_decoder_close(d);else if(p.io.close)p.io.close(p.io.user);
        cases++;
    }
    free(bad);free(ts);return cases;
}

static void test_loas(void){
    unsigned streams=0,elements=0,ts_streams=0,live_streams=0,damage_cases=0;
    for(size_t f=0;f<sizeof fixtures/sizeof fixtures[0];f++){
        char path[256];size_t na=0,ng=0;
        const Fixture *cfg=&fixtures[f];
        const uint8_t *au[64];size_t len[64];
        snprintf(path,sizeof path,"tests/data/twinvq/twinvq_%s.aus",cfg->name);
        uint8_t *aus=slurp(path,&na);
        snprintf(path,sizeof path,"tests/data/twinvq/twinvq_%s.s16",cfg->name);
        int16_t *gold=(int16_t *)slurp(path,&ng);
        const size_t per=(size_t)cfg->block*cfg->channels;
        const size_t nau=aus?split(aus,na,au,len,64):0u;
        uint8_t *file=(uint8_t *)malloc(nau*8194u+1u);
        if(!aus||!gold||!file||!nau||ng!=nau*per*sizeof(int16_t)){
            CHECK(0,"%s: LOAS fixture",cfg->name);free(aus);free(gold);free(file);continue;
        }
        for(unsigned version=0;version<2u;version++)for(unsigned type=0;type<2u;type++)
        for(unsigned group=1;group<=4u;group*=4u){
            if(nau%group){CHECK(0,"%s: LOAS fixture group",cfg->name);continue;}
            const unsigned explicit_rate=(version+type+(group==4u))%2u;
            const unsigned other=group==4u;
            size_t size=0;int valid=1;
            SautiAacLatmState st;sauti_aac_latm_state_init(&st);
            for(size_t k=0;k<nau;k+=group){
                TvqLoas w;uint8_t out[8191u+7u*64u];uint16_t lens[64];unsigned count=0;
                const unsigned same=(k/group)%3u!=0u;
                const size_t bytes=tvq_loas_element(&w,cfg,au+k,len+k,group,version,type,same,explicit_rate,other);
                if(!bytes){CHECK(0,"%s: LOAS element writer",cfg->name);valid=0;break;}
                if(k==0){
                    SautiAacLatmState bad,before;sauti_aac_latm_state_init(&bad);before=bad;
                    CHECK(sauti_aac_latm_convert_element(&bad,w.bytes+3u,bytes-4u,out,sizeof out,lens,64u,&count)!=1&&count==0u&&!memcmp(&bad,&before,sizeof bad),"%s: truncated first TwinVQ element changed state",cfg->name);
                    CHECK(sauti_aac_latm_convert_element(&bad,w.bytes+3u,bytes-3u,out,1u,lens,64u,&count)!=1&&count==0u&&!memcmp(&bad,&before,sizeof bad),"%s: short output changed state",cfg->name);
                    uint8_t *adts=NULL;size_t adts_len=0;SautiAacLatmInfo info;
                    CHECK(!sauti_aac_latm_to_adts(w.bytes,bytes,&adts,&adts_len,&info)&&!adts,"%s: TwinVQ must not become real ADTS",cfg->name);
                    free(adts);
                }
                const int rc=sauti_aac_latm_convert_element(&st,w.bytes+3u,bytes-3u,out,sizeof out,lens,64u,&count);
                if(rc!=1||count!=group){CHECK(0,"%s: LATM conversion %d / %u",cfg->name,rc,count);valid=0;break;}
                size_t at=0;
                for(unsigned sf=0;sf<count;sf++){
                    const size_t n=len[k+sf];
                    CHECK(lens[sf]==7u+n&&out[at]==0xff&&out[at+1u]==0xf3&&out[at+6u]==0x5c,
                          "%s: internal TwinVQ header",cfg->name);
                    CHECK(((out[at+2u]>>2)&15u)==cfg->rate_index&&
                          (((out[at+2u]&1u)<<2)|(out[at+3u]>>6))==cfg->channels&&
                          ((out[at+3u]>>4)&1u)==(cfg->block==960u),"%s: internal TwinVQ config",cfg->name);
                    CHECK(!memcmp(out+at+7u,au[k+sf],n),"%s: LATM AU differs",cfg->name);
                    at+=7u+n;
                }
                memcpy(file+size,w.bytes,bytes);size+=bytes;elements++;
            }
            if(!valid)continue;
            ts_streams+=test_ts_stream(cfg,file,size,gold,nau);
            live_streams+=test_live_stream(cfg,file,size,gold,nau);
            if((version==0u&&type==0u&&group==1u)||(version==1u&&type==1u&&group==4u))
                damage_cases+=test_transport_damage(cfg,file,size,gold,au,len,group,version,type,explicit_rate,other);
            if(f==0u&&version==0u&&type==0u&&group==1u)test_live_long(cfg,file,size,au,len,nau);
            maktabasauti_open_params_t p; maktabasauti_decoder_t *d=NULL;
            memset(&p,0,sizeof p);p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
            if(maktabasauti_io_from_memory(file,size,NULL,&p.io)!=MAKTABASAUTI_OK){CHECK(0,"LOAS memory IO");continue;}
            maktabasauti_result_t r=maktabasauti_decoder_open(&p,&d);
            CHECK(r==MAKTABASAUTI_OK&&d,"%s: LOAS open v%u t%u g%u: %d",cfg->name,version,type,group,(int)r);
            if(!d)continue;
            maktabasauti_stream_info_t info;memset(&info,0,sizeof info);info.struct_size=sizeof info;
            CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&
                info.channels==cfg->channels&&!strcmp(info.codec_profile,"TwinVQ")&&!strcmp(info.container_name,"loas")&&
                info.total_frames==nau*cfg->block,"%s: LOAS metadata",cfg->name);
            float pcm[2048];size_t got=0;
            for(size_t k=0;k<nau;k++){
                r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
                if(r!=MAKTABASAUTI_OK||got!=cfg->block){CHECK(0,"%s: LOAS read %zu (%d, %zu)",cfg->name,k,(int)r,got);break;}
                CHECK(worst_step(pcm,gold+k*per,per)<=0.502,"%s: LOAS PCM %zu",cfg->name,k);
            }
            CHECK(maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_EOF&&got==0,"%s: LOAS EOF",cfg->name);
            uint64_t actual=0,target=5u*cfg->block+17u;
            CHECK(maktabasauti_decoder_seek(d,target,0,&actual)==MAKTABASAUTI_OK&&actual==target,"%s: LOAS seek",cfg->name);
            r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
            CHECK(r==MAKTABASAUTI_OK&&got==cfg->block&&worst_step(pcm,gold+target*cfg->channels,per)<=0.502,"%s: LOAS seek PCM",cfg->name);
            CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK,"%s: LOAS reset",cfg->name);
            r=maktabasauti_decoder_read(d,pcm,cfg->block,MAKTABASAUTI_FORMAT_F32,&got);
            CHECK(r==MAKTABASAUTI_OK&&got==cfg->block&&worst_step(pcm,gold,per)<=0.502,"%s: LOAS reset PCM",cfg->name);
            maktabasauti_decoder_close(d);streams++;
        }
        free(aus);free(gold);free(file);
    }
    CHECK(damage_cases==294u,"transport damage expected 294 cases, got %u",damage_cases);
    printf("TwinVQ transport damage: %u cases (LOAS scan/live, sticky errors/reset, TS refusal)\n",damage_cases);
    CHECK(live_streams==56u,"live expected 56 streams, got %u",live_streams);
    printf("TwinVQ LOAS non-seekable: %u streams (short reads, PCM, EOF, ownership)\n",live_streams);
    CHECK(ts_streams==168u,"TS expected 168 streams, got %u",ts_streams);
    printf("TwinVQ MPEG-TS LATM: %u streams (188/192/204 bytes, PCM/seek/reset)\n",ts_streams);
    CHECK(streams==56u,"LOAS expected 56 streams, got %u",streams);
    printf("TwinVQ LOAS/LATM: %u streams, %u elements (v0/v1, types 0/1, 1/4 subframes, PCM/seek/reset)\n",streams,elements);
}

/* External fixture packer drives this mode without rerunning the whole
 * raw/LOAS suite for each file. Golden PCM is the existing ISO output. */
static int test_packed_file(int argc,char **argv){
    if(argc!=7){fprintf(stderr,"usage: %s --container FILE FIXTURE CONTAINER seek|live ok|strict|reject|reject-strict\n",argv[0]);return 2;}
    char *end=NULL;
    unsigned long index=strtoul(argv[3],&end,10);
    if(!end||*end||index>=sizeof fixtures/sizeof fixtures[0])return 2;
    const Fixture *cfg=&fixtures[index];
    const int live=!strcmp(argv[5],"live"),reject=!strncmp(argv[6],"reject",6),strict=strstr(argv[6],"strict")!=NULL;
    size_t size=0,ng=0;
    uint8_t *file=slurp(argv[2],&size);
    char path[256];snprintf(path,sizeof path,"tests/data/twinvq/twinvq_%s.s16",cfg->name);
    int16_t *gold=(int16_t *)slurp(path,&ng);
    if(!file||!gold||!size||!ng||ng%(cfg->channels*sizeof(int16_t))){free(file);free(gold);return 2;}
    TvqAlloc a={0};TvqLive s={file,size,0,5u,0,0,0,0};
    maktabasauti_allocator_t allocator={sizeof allocator,&a,tvq_test_alloc,NULL,tvq_test_free};
    maktabasauti_open_params_t p;memset(&p,0,sizeof p);p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.codec="aac-mp4";p.allocator=&allocator;p.flags=MAKTABASAUTI_OPEN_NO_GAPLESS;
    maktabasauti_option_t option={"aac.flv.timestamps","strict"};
    if(strict){p.options=&option;p.option_count=1;}
    if(live){p.io.struct_size=sizeof p.io;p.io.user=&s;p.io.read=tvq_live_read;p.io.close=tvq_live_close;}
    else if(maktabasauti_io_from_memory(file,size,NULL,&p.io)!=MAKTABASAUTI_OK){free(file);free(gold);return 2;}
    maktabasauti_decoder_t *d=NULL;
    maktabasauti_result_t r=maktabasauti_decoder_open(&p,&d);
    if(reject){
        CHECK(r!=MAKTABASAUTI_OK&&!d,"%s: malformed container accepted",argv[2]);
    }else{
        CHECK(r==MAKTABASAUTI_OK&&d,"%s: open %d",argv[2],(int)r);
        if(d){
            const size_t frames=ng/(cfg->channels*sizeof(int16_t));
            maktabasauti_stream_info_t info;memset(&info,0,sizeof info);info.struct_size=sizeof info;
            static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
            CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&
                info.channels==cfg->channels&&info.sample_rate==rates[cfg->rate_index]&&
                !strcmp(info.codec_profile,"TwinVQ")&&!strcmp(info.container_name,argv[4]),
                "%s: metadata: %u ch/%u Hz/%s/%s; expected %u ch/%u Hz/TwinVQ/%s",
                argv[2],(unsigned)info.channels,(unsigned)info.sample_rate,info.codec_profile,info.container_name,
                cfg->channels,rates[cfg->rate_index],argv[4]);
            if(live)CHECK(info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH&&!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE),"fMP4 live metadata");
            else CHECK(info.total_frames==frames&&(info.flags&MAKTABASAUTI_STREAM_SEEKABLE),"packed length/seekable");
            s.armed=live;
            float pcm[514];size_t done=0,tries=0,got=0;
            while(done<frames&&tries++<frames*2u+1024u){
                size_t want=frames-done;if(want>257u)want=257u;
                r=maktabasauti_decoder_read(d,pcm,want,MAKTABASAUTI_FORMAT_F32,&got);
                if((r!=MAKTABASAUTI_OK&&r!=MAKTABASAUTI_E_WOULD_BLOCK)||got>want||(!got&&r==MAKTABASAUTI_OK)){
                    CHECK(0,"%s: read %d %zu",argv[2],(int)r,got);break;
                }
                CHECK(worst_step(pcm,gold+done*cfg->channels,got*cfg->channels)<=0.502,"%s: PCM at %zu",argv[2],done);
                done+=got;
            }
            CHECK(done==frames,"%s: incomplete PCM",argv[2]);
            unsigned retry=0;
            do{r=maktabasauti_decoder_read(d,pcm,1u,MAKTABASAUTI_FORMAT_F32,&got);}while(r==MAKTABASAUTI_E_WOULD_BLOCK&&++retry<1024u);
            CHECK(r==MAKTABASAUTI_EOF&&!got,"%s: EOF",argv[2]);
            if(!live){
                const uint64_t targets[]={0u,cfg->block+13u,5u*cfg->block+17u,2u*cfg->block+1u,frames-257u};
                for(size_t i=0;i<sizeof targets/sizeof targets[0];i++){
                    uint64_t actual=UINT64_MAX;
                    CHECK(maktabasauti_decoder_seek(d,targets[i],0,&actual)==MAKTABASAUTI_OK&&actual==targets[i],"%s: seek",argv[2]);
                    r=maktabasauti_decoder_read(d,pcm,257u,MAKTABASAUTI_FORMAT_F32,&got);
                    CHECK(r==MAKTABASAUTI_OK&&got==257u&&worst_step(pcm,gold+targets[i]*cfg->channels,257u*cfg->channels)<=0.502,"%s: seek PCM",argv[2]);
                }
                CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK,"%s: reset",argv[2]);
                r=maktabasauti_decoder_read(d,pcm,257u,MAKTABASAUTI_FORMAT_F32,&got);
                CHECK(r==MAKTABASAUTI_OK&&got==257u&&worst_step(pcm,gold,257u*cfg->channels)<=0.502,"%s: reset PCM",argv[2]);
            }else{
                uint64_t actual=0;
                CHECK(maktabasauti_decoder_seek(d,0,0,&actual)==MAKTABASAUTI_E_NOT_SEEKABLE,"fMP4 live seek");
                CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_E_NOT_SEEKABLE,"fMP4 live reset");
            }
        }
    }
    if(d)maktabasauti_decoder_close(d);else if(!live&&p.io.close)p.io.close(p.io.user);
    CHECK(!a.live,"packed decoder leaked %zu allocations",a.live);
    if(live)CHECK(s.closed==(d?1u:0u),"live input ownership");
    free(file);free(gold);return g_failures?1:0;
}

int main(int argc,char **argv) {
    if(argc>1)return !strcmp(argv[1],"--container")?test_packed_file(argc,argv):2;
    test_fixtures();
    test_atomic();
    test_random();
    test_allocator();
    test_engine();
    test_loas_boundaries();
    test_loas();
    if (g_failures) { printf("%d failure(s)\n", g_failures); return 1; }
    puts("PASS TwinVQ: fixtures vs the reference decoder, copies, atomic refusal, random units, engine and seek");
    return 0;
}
