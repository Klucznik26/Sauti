/* Ogg Opus (RFC 6716 / 7845).  The references are the output of libopus (opusdec --float --rate 48000): tests/data/opus/<name>.f32 for <name>.opus; tools/opus_make_fixtures.sh
 * shows how the files were made.  The tolerance is a few float epsilons: the decoder uses its own float code, not libopus. */
#include "maktabasauti/maktabasauti_codec.h"
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sauti_opus_decoder.h"

extern const maktabasauti_codec_t maktabasauti_opus_desc;
extern const maktabasauti_codec_t maktabasauti_opus_webm_desc;

static int g_failures;
#define CHECK(cond) do { if (!(cond)) { g_failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)


typedef struct { const uint8_t *p; size_t n, pos; int seekable; long live; int bad; size_t chunk; int block_every, armed; unsigned calls; const char *opt; } Mem;
static void *H_alloc(void *user, size_t n) { Mem *m = user; void *p = malloc(n ? n : 1); if (p) m->live++; return p; }
static void H_free(void *user, void *p) { Mem *m = user; if (!p) { m->bad++; return; } free(p); m->live--; }
static void *H_realloc(void *user, void *p, size_t n) { (void)user; return realloc(p, n ? n : 1); }
static int64_t H_read(void *user, maktabasauti_reader_t *rd, void *buf, size_t n) {
    Mem *m = user; size_t k; (void)rd;
    if (m->armed && m->block_every && (++m->calls % (unsigned)m->block_every) == 0) return MAKTABASAUTI_E_WOULD_BLOCK;
    if (m->pos >= m->n) return 0;
    k = m->n - m->pos; if (k > n) k = n;
    if (m->chunk && k > m->chunk) k = m->chunk;
    memcpy(buf, m->p + m->pos, k); m->pos += k; return (int64_t)k;
}
static int64_t H_seek(void *user, maktabasauti_reader_t *rd, int64_t off, int whence) {
    Mem *m = user; (void)rd; (void)whence;
    if (!m->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (off < 0 || (size_t)off > m->n) return MAKTABASAUTI_E_OUT_OF_RANGE;
    m->pos = (size_t)off; return off;
}
static uint32_t H_flags(void *user, maktabasauti_reader_t *rd) {
    Mem *m = user; (void)rd;
    return m->seekable ? MAKTABASAUTI_INPUT_SEEKABLE : 0u;
}
static const char *H_option(void *user, const char *key) {
    Mem *m = user;
    if (!m->opt || !key) return NULL;
    if (strcmp(key, "opus.downmix") == 0) return m->opt;
    return NULL;
}
static void host_of(maktabasauti_host_t *h, Mem *m) {
    memset(h, 0, sizeof *h);
    h->struct_size = sizeof *h; h->user = m;
    h->alloc = H_alloc; h->realloc = H_realloc; h->free = H_free; h->read = H_read; h->seek = H_seek;
    h->option = H_option; h->input_flags = H_flags;
}

static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); long sz; uint8_t *b;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    sz = ftell(f); if (sz < 0) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    b = (uint8_t *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    fclose(f); *n = (size_t)sz; return b;
}

static maktabasauti_result_t do_open(Mem *mem, maktabasauti_host_t *h, const uint8_t *p, size_t n, void **st, maktabasauti_stream_info_t *info) {
    memset(mem, 0, sizeof *mem); mem->p = p; mem->n = n; mem->seekable = 1;
    host_of(h, mem);
    return maktabasauti_opus_desc.open(&maktabasauti_opus_desc, h, NULL, info, st);
}

static maktabasauti_result_t read_all(void *st, float *dst, size_t cap, size_t step, unsigned ch, size_t *got) {
    size_t n = 0;
    while (n < cap) {
        size_t k = 0, ask = cap - n;
        maktabasauti_result_t r;
        if (ask > step) ask = step;
        r = maktabasauti_opus_desc.read(st, dst + n * ch, ask, &k);
        n += k;
        if (r != MAKTABASAUTI_OK) { *got = n; return r; }
    }
    *got = n;
    return MAKTABASAUTI_OK;
}

static double max_diff(const float *a, const float *b, size_t n) {
    double m = 0; size_t i;
    for (i = 0; i < n; i++) { double d = fabs((double)a[i] - (double)b[i]); if (d > m) m = d; }
    return m;
}

float sauti_opus_ogg_gain_of_asm(int32_t q);

/* Header and R128 gains are signed Q7.8 values. Their sum spans twice
 * the header range; attenuation must stay positive even at -256 dB. */
static void check_gain_range(void) {
    int q;
    double worst = 0;
    for (q = -65536; q <= 65534; q++) {
        double want = pow(10.0, (double)q / 5120.0);
        float got = sauti_opus_ogg_gain_of_asm(q);
        double rel = fabs((double)got / want - 1.0);
        if (!isfinite(got) || got <= 0.f) { worst = INFINITY; break; }
        if (rel > worst) worst = rel;
    }
    printf("gain Q7.8 range: max relative error %.3g\n", worst);
    CHECK(worst <= 1e-7);
}

static uint32_t page_crc(const uint8_t *p, size_t n) {
    uint32_t crc = 0;
    size_t i;
    for (i = 0; i < n; i++) {
        int b;
        crc ^= (uint32_t)((i >= 22 && i < 26) ? 0 : p[i]) << 24;
        for (b = 0; b < 8; b++)
            crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0);
    }
    return crc;
}

/* Apply extreme OpusHead gains to existing material in both containers.
 * Check decode, seek and reset against the original PCM scaled in double. */
static void check_header_gain(void) {
    static const char *const paths[] = {
        "tests/data/opus/celt_mo_20.opus", "tests/data/opus/celt_mo_20.webm"
    };
    static const int gains[] = {-32768, -24576, -1536, 0, 32767};
    const maktabasauti_codec_t *codecs[] = {
        &maktabasauti_opus_desc, &maktabasauti_opus_webm_desc
    };
    size_t rn = 0;
    uint8_t *refb = load("tests/data/opus/celt_mo_20.f32", &rn);
    unsigned c, g;
    CHECK(refb && rn >= 960 * sizeof(float));
    if (!refb || rn < 960 * sizeof(float)) { free(refb); return; }
    for (c = 0; c < 2; c++) {
        size_t fn = 0, head;
        uint8_t *file = load(paths[c], &fn);
        CHECK(file);
        if (!file) continue;
        for (head = 0; head + 19 <= fn; head++)
            if (!memcmp(file + head, "OpusHead", 8)) break;
        CHECK(head + 19 <= fn);
        if (head + 19 > fn) { free(file); continue; }
        for (g = 0; g < sizeof gains / sizeof gains[0]; g++) {
            Mem mem = {0};
            maktabasauti_host_t h;
            maktabasauti_stream_info_t info;
            void *st = NULL;
            maktabasauti_result_t r;
            double gain = pow(10.0, (double)gains[g] / 5120.0);
            unsigned pass;
            file[head + 16] = (uint8_t)gains[g];
            file[head + 17] = (uint8_t)((uint16_t)gains[g] >> 8);
            if (c == 0) {
                size_t page_n = 27u + file[26], i;
                uint32_t crc;
                for (i = 0; i < file[26]; i++) page_n += file[27 + i];
                CHECK(page_n <= fn);
                if (page_n > fn) break;
                crc = page_crc(file, page_n);
                for (i = 0; i < 4; i++) file[22 + i] = (uint8_t)(crc >> (8 * i));
            }
            mem.p = file; mem.n = fn; mem.seekable = 1;
            host_of(&h, &mem);
            r = codecs[c]->open(codecs[c], &h, NULL, &info, &st);
            CHECK(r == MAKTABASAUTI_OK && st);
            if (r != MAKTABASAUTI_OK || !st) { CHECK(mem.live == 0); continue; }
            CHECK(info.channels == 1 && info.sample_rate == 48000);
            for (pass = 0; pass < 3; pass++) {
                float pcm[960];
                size_t got = 0, i;
                double diff = 0;
                if (pass == 1) {
                    uint64_t actual = UINT64_MAX;
                    CHECK(codecs[c]->seek(st, 0, 0, &actual) == MAKTABASAUTI_OK && actual == 0);
                }
                if (pass == 2) CHECK(codecs[c]->reset(st) == MAKTABASAUTI_OK);
                r = codecs[c]->read(st, pcm, 960, &got);
                CHECK(r == MAKTABASAUTI_OK && got == 960);
                for (i = 0; i < got; i++) {
                    double d = fabs((double)pcm[i] / gain - ((float *)refb)[i]);
                    if (!isfinite(pcm[i])) diff = INFINITY;
                    if (d > diff) diff = d;
                }
                CHECK(diff <= 2e-6);
            }
            codecs[c]->close(st);
            CHECK(mem.live == 0 && mem.bad == 0);
        }
        free(file);
    }
    free(refb);
    printf("Ogg/WebM header gain done\n");
}

/* Opening a live source that ends before its headers must release state
 * without writing an error message through the released pointer. */
static void check_live_header_eof(void) {
    static const char *const paths[] = {
        "tests/data/opus/celt_mo_20.opus", "tests/data/opus/celt_mo_20.webm"
    };
    const maktabasauti_codec_t *codecs[] = {
        &maktabasauti_opus_desc, &maktabasauti_opus_webm_desc
    };
    unsigned c;
    for (c = 0; c < 2; c++) {
        size_t fn = 0, n;
        uint8_t *file = load(paths[c], &fn);
        CHECK(file && fn > 64);
        if (!file || fn <= 64) { free(file); continue; }
        for (n = 0; n <= 64; n++) {
            Mem mem = {0};
            maktabasauti_host_t h;
            maktabasauti_stream_info_t info;
            void *st = NULL;
            maktabasauti_result_t r;
            mem.p = file; mem.n = n; mem.chunk = 7;
            host_of(&h, &mem);
            r = codecs[c]->open(codecs[c], &h, NULL, &info, &st);
            CHECK(r != MAKTABASAUTI_OK && st == NULL);
            if (st) codecs[c]->close(st);
            CHECK(mem.live == 0 && mem.bad == 0);
        }
        free(file);
    }
    printf("live header EOF done\n");
}

static const float k_dm[6][8][2] = {
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0,0},{0,0},{0,0},{0,0},{0,0}},
    {{1.f,0.f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0,0},{0,0},{0,0},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0,0},{0,0},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.5f,0.5f},{0,0},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0,0}},
    {{1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.7071067811865476f,0.f},{0.f,0.7071067811865476f},{0.5f,0.5f}}
};

static void fold_ref(const float *in, float *out, size_t frames, int ch, int family, const uint8_t *map) {
    size_t t;
    int c;
    if (ch <= 2) {
        memcpy(out, in, frames * (size_t)ch * sizeof(float));
        return;
    }
    if (family == 1 && ch >= 3 && ch <= 8) {
        const float (*cf)[2] = k_dm[ch - 3];
        for (t = 0; t < frames; t++) {
            float l = 0.f, r = 0.f;
            for (c = 0; c < ch; c++) {
                float x = in[t * (size_t)ch + (size_t)c];
                l += x * cf[c][0];
                r += x * cf[c][1];
            }
            out[t * 2] = l;
            out[t * 2 + 1] = r;
        }
        return;
    }
    {
        int nL = 0, nR = 0;
        float sL, sR;
        for (c = 0; c < ch; c++) {
            if (map && map[c] == 255) continue;
            if (c & 1) nR++; else nL++;
        }
        sL = nL ? 1.f / sqrtf((float)nL) : 0.f;
        sR = nR ? 1.f / sqrtf((float)nR) : 0.f;
        for (t = 0; t < frames; t++) {
            float l = 0.f, r = 0.f;
            for (c = 0; c < ch; c++) {
                float x;
                if (map && map[c] == 255) continue;
                x = in[t * (size_t)ch + (size_t)c];
                if (c & 1) r += x * sR; else l += x * sL;
            }
            out[t * 2] = l;
            out[t * 2 + 1] = r;
        }
    }
}

static void check_downmix(const char *name, int family, int native_ch, const uint8_t *map, double tol) {
    char path[256];
    uint8_t *file = NULL, *refb = NULL;
    size_t fn = 0, rn = 0, got = 0, ref_frames;
    float *pcm = NULL, *ref, *folded = NULL;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    uint64_t actual = 0;
    double d;
    snprintf(path, sizeof path, "tests/data/opus/%s.opus", name);
    file = load(path, &fn);
    snprintf(path, sizeof path, "tests/data/opus/%s.f32", name);
    refb = load(path, &rn);
    CHECK(file && refb);
    if (!file || !refb) { free(file); free(refb); return; }
    ref = (float *)refb;
    ref_frames = rn / (sizeof(float) * (size_t)native_ch);
    folded = (float *)malloc(ref_frames * 2u * sizeof(float));
    fold_ref(ref, folded, ref_frames, native_ch, family, map);
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 1; mem.opt = "stereo";
    host_of(&h, &mem);
    r = maktabasauti_opus_desc.open(&maktabasauti_opus_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(folded); free(file); free(refb); CHECK(mem.live == 0); return; }
    if (native_ch > 2) {
        CHECK(info.channels == 2);
        CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_STEREO);
    } else {
        CHECK(info.channels == (uint32_t)native_ch);
    }
    pcm = (float *)malloc((ref_frames + 8) * 2u * sizeof(float));
    r = read_all(st, pcm, ref_frames + 8, 777, info.channels, &got);
    CHECK(r == MAKTABASAUTI_EOF);
    CHECK(got == ref_frames);
    if (got == ref_frames) {
        d = max_diff(pcm, folded, got * info.channels);
        if (d > tol) printf("  %s downmix: max diff %.3g\n", name, d);
        CHECK(d <= tol);
    }
    if (native_ch > 2) {
        size_t want = ref_frames < 3000u ? ref_frames : 3000u, g = 0;
        r = maktabasauti_opus_desc.seek(st, 0, 0, &actual);
        CHECK(r == MAKTABASAUTI_OK && actual == 0);
        r = read_all(st, pcm, want, 700, 2, &g);
        CHECK(g == want);
        CHECK(max_diff(pcm, folded, g * 2) <= tol);
    }
    maktabasauti_opus_desc.close(st);
    CHECK(mem.live == 0 && mem.bad == 0);
    free(pcm); free(folded); free(file); free(refb);
}

static void check_file(const char *name, size_t step, double tol) {
    double TOL_FILE = tol;
    char path[256];
    uint8_t *file = NULL, *refb = NULL;
    size_t fn = 0, rn = 0, got = 0, ref_frames;
    float *pcm = NULL, *ref;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    unsigned ch;
    uint64_t actual = 0;
    double d;
    snprintf(path, sizeof path, "tests/data/opus/%s.opus", name);
    file = load(path, &fn);
    snprintf(path, sizeof path, "tests/data/opus/%s.f32", name);
    refb = load(path, &rn);
    if (!file || !refb) { printf("FAIL cannot load %s\n", name); g_failures++; free(file); free(refb); return; }
    ref = (float *)refb;
    r = do_open(&mem, &h, file, fn, &st, &info);
    CHECK(r == MAKTABASAUTI_OK);
    if (r != MAKTABASAUTI_OK) { printf("  %s: open %d\n", name, (int)r); free(file); free(refb); return; }
    ch = info.channels;
    ref_frames = rn / (sizeof(float) * ch);
    CHECK(info.sample_rate == 48000);
    CHECK(info.total_frames == ref_frames);
    if (ch == 1u) CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_MONO);
    else if (ch == 2u) CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_STEREO);
    else CHECK(info.channel_mask == 0u);
    pcm = (float *)malloc((ref_frames + 8) * ch * sizeof(float));
    r = read_all(st, pcm, ref_frames + 8, step, ch, &got);
    if (r != MAKTABASAUTI_EOF) printf("  %s: read ended with %d (got %zu of %zu)\n", name, (int)r, got, ref_frames);
    CHECK(r == MAKTABASAUTI_EOF);
    CHECK(got == ref_frames);
    if (got == ref_frames) {
        d = max_diff(pcm, ref, got * ch);
        if (d > TOL_FILE) printf("  %s: max diff %.3g\n", name, d);
        CHECK(d <= TOL_FILE);
    }
    /* seek to a few positions, read a block and compare with the reference */
    {
        static const unsigned pos_num[5] = {0, 1, 7, 13, 19};
        unsigned k;
        for (k = 0; k < 5; k++) {
            uint64_t at = ref_frames * pos_num[k] / 20u;
            size_t want = ref_frames - (size_t)at < 3000u ? ref_frames - (size_t)at : 3000u, g = 0;
            r = maktabasauti_opus_desc.seek(st, at, 0, &actual);
            CHECK(r == MAKTABASAUTI_OK && actual == at);
            r = read_all(st, pcm, want, 700, ch, &g);
            CHECK(g == want);
            d = max_diff(pcm, ref + (size_t)at * ch, g * ch);
            if (d > TOL_FILE) printf("  %s: seek %llu diff %.3g\n", name, (unsigned long long)at, d);
            CHECK(d <= TOL_FILE);
        }
        CHECK(maktabasauti_opus_desc.seek(st, ref_frames + 1, 0, &actual) == MAKTABASAUTI_E_OUT_OF_RANGE);
    }
    CHECK(maktabasauti_opus_desc.reset(st) == MAKTABASAUTI_OK);
    r = read_all(st, pcm, ref_frames, 4096, ch, &got);
    CHECK(got == ref_frames);
    CHECK(max_diff(pcm, ref, got * ch) <= TOL_FILE);
    maktabasauti_opus_desc.close(st);
    CHECK(mem.live == 0 && mem.bad == 0);
    free(pcm); free(file); free(refb);
}

static void check_damage(void) {
    size_t fn = 0, i;
    uint8_t *file = load("tests/data/opus/celt_st_20.opus", &fn), *copy;
    Mem mem; maktabasauti_host_t h; maktabasauti_stream_info_t info; void *st = NULL;
    float *pcm; size_t got;
    if (!file) { g_failures++; return; }
    copy = (uint8_t *)malloc(fn);
    pcm = (float *)malloc(200000 * 2 * sizeof(float));
    /* every truncation opens or fails cleanly; nothing leaks */
    for (i = 0; i < fn; i += 97) {
        maktabasauti_result_t r;
        memcpy(copy, file, fn);
        r = do_open(&mem, &h, copy, i, &st, &info);
        if (r == MAKTABASAUTI_OK) { read_all(st, pcm, 200000, 5000, info.channels, &got); maktabasauti_opus_desc.close(st); }
        CHECK(mem.live == 0);
    }
    /* flipped bytes: decoding never crashes (the CRC of the page catches most of them) */
    for (i = 0; i < fn; i += 31) {
        maktabasauti_result_t r;
        memcpy(copy, file, fn);
        copy[i] ^= 0x5a;
        r = do_open(&mem, &h, copy, fn, &st, &info);
        if (r == MAKTABASAUTI_OK) { read_all(st, pcm, 200000, 5000, info.channels, &got); maktabasauti_opus_desc.close(st); }
        CHECK(mem.live == 0);
    }
    free(pcm); free(copy); free(file);
}


/* RFC 6716 App B: the first N-1 streams of a multistream Ogg packet are self-delimited.  Duration
 * must come from that parse, because an undelimited parse of the concatenation treats leftover
 * streams as one huge frame and rejects last_size > 1275. */
static void check_ms_framing(void) {
    uint8_t buf[16];
    SautiOpusPacket a, b, p;
    uint8_t fat[1300];
    buf[0] = 0xF8; /* CELT FB 20 ms mono, code 0 */
    buf[1] = 3;
    buf[2] = 0; buf[3] = 0; buf[4] = 0;
    buf[5] = 0xF8;
    buf[6] = 1; buf[7] = 2; buf[8] = 3;
    CHECK(sauti_opus_packet_parse(buf, sizeof buf, 1, &a) == 1);
    CHECK(a.frames == 1 && a.frame_samples == 960 && a.consumed == 5);
    CHECK(sauti_opus_packet_parse(buf + a.consumed, sizeof buf - a.consumed, 0, &b) == 1);
    CHECK(b.frames == 1 && b.frame_samples == 960);
    CHECK(b.consumed == sizeof buf - a.consumed);
    memset(fat, 0, sizeof fat);
    fat[0] = 0xF8;
    fat[1] = 3;
    CHECK(sauti_opus_packet_parse(fat, sizeof fat, 1, &p) == 1);
    CHECK(p.frames * p.frame_samples == 960 && p.consumed == 5);
    CHECK(sauti_opus_packet_samples(fat, sizeof fat) == 0);
}

static maktabasauti_result_t read_all_block(void *st, float *dst, size_t cap, size_t step, unsigned ch, size_t *got) {
    size_t n = 0;
    unsigned spins = 0;
    while (n < cap) {
        size_t k = 0, ask = cap - n;
        maktabasauti_result_t r;
        if (ask > step) ask = step;
        r = maktabasauti_opus_desc.read(st, dst + n * ch, ask, &k);
        n += k;
        if (r == MAKTABASAUTI_E_WOULD_BLOCK) {
            if (++spins > 100000u) { *got = n; return MAKTABASAUTI_E_INTERNAL; }
            continue;
        }
        spins = 0;
        if (r != MAKTABASAUTI_OK) { *got = n; return r; }
    }
    *got = n;
    return MAKTABASAUTI_OK;
}

static void check_stream(const char *name, double tol) {
    char path[256], refp[256];
    uint8_t *file = NULL, *refb = NULL;
    size_t fn = 0, rn = 0, got = 0, ref_frames;
    float *pcm = NULL, *ref;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    unsigned ch;
    double d;
    snprintf(path, sizeof path, "tests/data/opus/%s.opus", name);
    snprintf(refp, sizeof refp, "tests/data/opus/%s.f32", name);
    file = load(path, &fn); refb = load(refp, &rn);
    CHECK(file && refb);
    if (!file || !refb) { free(file); free(refb); return; }
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 0; mem.chunk = 7;
    host_of(&h, &mem);
    r = maktabasauti_opus_desc.open(&maktabasauti_opus_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); free(refb); CHECK(mem.live == 0); return; }
    ch = info.channels;
    CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK((info.flags & MAKTABASAUTI_STREAM_SEEKABLE) == 0);
    CHECK(info.flags & MAKTABASAUTI_STREAM_LIVE);
    CHECK(maktabasauti_opus_desc.seek(st, 0, 0, NULL) == MAKTABASAUTI_E_NOT_SEEKABLE);
    CHECK(maktabasauti_opus_desc.reset(st) == MAKTABASAUTI_E_NOT_SEEKABLE);
    ref_frames = rn / (sizeof(float) * (size_t)ch);
    pcm = (float *)calloc(ref_frames * (size_t)ch + 8u, sizeof(float));
    CHECK(pcm);
    mem.armed = 1; mem.block_every = 5;
    r = read_all_block(st, pcm, ref_frames, 333, ch, &got);
    CHECK(r == MAKTABASAUTI_OK && got == ref_frames);
    ref = (float *)refb;
    d = max_diff(pcm, ref, got * (size_t)ch);
    if (d > tol) printf("  %s stream max diff %.3g\n", name, d);
    CHECK(d <= tol);
    r = maktabasauti_opus_desc.read(st, pcm, 1, &got);
    while (r == MAKTABASAUTI_E_WOULD_BLOCK) r = maktabasauti_opus_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0);
    maktabasauti_opus_desc.close(st);
    free(pcm); free(file); free(refb);
    CHECK(mem.live == 0 && mem.bad == 0);
    printf("%s stream done\n", name);
}

/* Live file/blob stay O(page): demuxed Ogg bytes and consumed payloads are dropped.
 * Consumed Pkt rows are compacted so the packet table stays O(page) too. */
#define O_FILEN_OFF 16
#define O_BLOBN_OFF 32
#define O_PKTN_OFF 56
static size_t ogg_field(const void *st, size_t off) {
    return *(const size_t *)((const unsigned char *)st + off);
}

static void check_live_trim(void) {
    uint8_t *file;
    size_t fn = 0, got = 0, max_file = 0, max_blob = 0, max_pkt = 0, total_seek = 0, k;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    float pcm[5760];
    unsigned ch, spins = 0;
    file = load("tests/data/opus/live_long.opus", &fn);
    CHECK(file && fn > 65536u);
    if (!file) return;
    r = do_open(&mem, &h, file, fn, &st, &info);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); CHECK(mem.live == 0); return; }
    total_seek = (size_t)info.total_frames;
    ch = info.channels;
    CHECK(ch == 1 && total_seek > 0);
    maktabasauti_opus_desc.close(st);
    CHECK(mem.live == 0 && mem.bad == 0);
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 0; mem.chunk = 11;
    host_of(&h, &mem);
    r = maktabasauti_opus_desc.open(&maktabasauti_opus_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); CHECK(mem.live == 0); return; }
    CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(info.flags & MAKTABASAUTI_STREAM_LIVE);
    for (;;) {
        size_t f, b;
        k = 0;
        r = maktabasauti_opus_desc.read(st, pcm, 960, &k);
        if (r == MAKTABASAUTI_E_WOULD_BLOCK) {
            if (++spins > 100000u) break;
            continue;
        }
        spins = 0;
        got += k;
        f = ogg_field(st, O_FILEN_OFF);
        b = ogg_field(st, O_BLOBN_OFF);
        k = ogg_field(st, O_PKTN_OFF);
        if (f > max_file) max_file = f;
        if (b > max_blob) max_blob = b;
        if (k > max_pkt) max_pkt = k;
        if (r != MAKTABASAUTI_OK) break;
    }
    CHECK(r == MAKTABASAUTI_EOF && got == total_seek);
    CHECK(max_file <= 65536u);
    CHECK(max_blob <= 65536u);
    CHECK(max_pkt <= 256u);
    printf("live_long trim file_n<=%zu blob_n<=%zu pkt_n<=%zu frames=%zu of %zu\n",
           max_file, max_blob, max_pkt, got, total_seek);
    maktabasauti_opus_desc.close(st);
    free(file);
    CHECK(mem.live == 0 && mem.bad == 0);
}

/* After the last frame of a link the next read returns 0 frames and FORMAT_CHANGED,
 * matching Vorbis chained Ogg.  Reset returns to the first link. */
static void check_chain(const char *path, const char *a_f32, const char *b_f32, double tola, double tolb, int same) {
    uint8_t *file, *ab, *bb;
    size_t fn = 0, an = 0, bn = 0, got = 0;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info, info2;
    maktabasauti_result_t r;
    float *pcm;
    unsigned ch;
    double d;
    file = load(path, &fn); ab = load(a_f32, &an); bb = load(b_f32, &bn);
    CHECK(file && ab && bb);
    if (!file || !ab || !bb) { free(file); free(ab); free(bb); return; }
    r = do_open(&mem, &h, file, fn, &st, &info);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); free(ab); free(bb); CHECK(mem.live == 0); return; }
    ch = info.channels;
    pcm = (float *)calloc((an > bn ? an : bn) / sizeof(float) + 8u, sizeof(float));
    CHECK(pcm);
    if (pcm && ch) {
        size_t af = an / (sizeof(float) * (size_t)ch);
        CHECK(info.total_frames == af);
        r = read_all(st, pcm, af, 100, ch, &got);
        CHECK(r == MAKTABASAUTI_OK && got == af);
        d = max_diff(pcm, (float *)ab, got * (size_t)ch);
        if (d > tola) printf("  %s chain-a max diff %.3g\n", path, d);
        CHECK(d <= tola);
        r = maktabasauti_opus_desc.read(st, pcm, 8, &got);
        CHECK(r == MAKTABASAUTI_E_FORMAT_CHANGED && got == 0);
        CHECK(maktabasauti_opus_desc.get_info(st, &info2) == MAKTABASAUTI_OK);
        printf("%s chain-b rate=%u ch=%u frames=%llu\n", path, info2.sample_rate, info2.channels,
               (unsigned long long)info2.total_frames);
        if (same) CHECK(info2.sample_rate == info.sample_rate && info2.channels == info.channels);
        else CHECK(info2.channels != info.channels);
        ch = info2.channels;
        if (ch) {
            size_t bf = bn / (sizeof(float) * (size_t)ch);
            CHECK(info2.total_frames == bf);
            r = read_all(st, pcm, bf, 64, ch, &got);
            CHECK(r == MAKTABASAUTI_OK && got == bf);
            d = max_diff(pcm, (float *)bb, got * (size_t)ch);
            if (d > tolb) printf("  %s chain-b max diff %.3g\n", path, d);
            CHECK(d <= tolb);
            r = maktabasauti_opus_desc.read(st, pcm, 1, &got);
            CHECK(r == MAKTABASAUTI_EOF && got == 0);
        }
        CHECK(maktabasauti_opus_desc.reset(st) == MAKTABASAUTI_OK);
        CHECK(maktabasauti_opus_desc.get_info(st, &info2) == MAKTABASAUTI_OK);
        CHECK(info2.channels == info.channels && info2.sample_rate == info.sample_rate);
        CHECK(info2.total_frames == info.total_frames);
    }
    maktabasauti_opus_desc.close(st);
    free(pcm); free(file); free(ab); free(bb);
    CHECK(mem.live == 0 && mem.bad == 0);
}

/* The decoder core on garbage: random packets (any TOC, any payload) and real packets with flipped bits, decoded in sequence by one decoder (so the state carries over), mono and
 * stereo output.  No crash, no sanitizer report, and the output stays finite. */
static uint32_t g_rng = 12345;
static uint32_t rnd(void) { g_rng = g_rng * 1664525u + 1013904223u; return g_rng >> 8; }

static void check_core_fuzz(void) {
    static float pcm[5760 * 2];
    uint8_t pkt[1500];
    unsigned ch, iter;
    for (ch = 1; ch <= 2; ch++) {
        SautiOpusDecoder *dec = sauti_opus_decoder_new(ch, NULL);
        CHECK(dec != NULL);
        if (!dec) return;
        for (iter = 0; iter < 6000; iter++) {
            SautiOpusPacket p;
            size_t len = 1 + rnd() % 400, i;
            int n;
            for (i = 0; i < len; i++) pkt[i] = (uint8_t)rnd();
            pkt[0] = (uint8_t)((rnd() % 3 == 0) ? (rnd() & 0xFF) : ((rnd() & 0xFC) | (rnd() % 2 ? 0 : 3 & (rnd()))));
            if (rnd() % 7 == 0) len = 1 + rnd() % 3;             /* DTX-like: 0, 1, 2 byte frames */
            if (!sauti_opus_packet_parse(pkt, len, 0, &p)) continue;
            n = sauti_opus_decoder_decode(dec, &p, pcm);
            if (n > 0) {
                size_t k;
                for (k = 0; k < (size_t)n * ch; k++) if (!(pcm[k] > -1e6f && pcm[k] < 1e6f)) { CHECK(0); break; }
            }
            if (rnd() % 50 == 0) sauti_opus_decoder_conceal(dec, 120 << (rnd() % 5), pcm);
            if (rnd() % 400 == 0) sauti_opus_decoder_reset(dec);
        }
        sauti_opus_decoder_free(dec);
    }
}

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* RFC 8251 official bitstreams (opus_demo dump). Compare float PCM to libopus when libopus.so.0 loads. */
static void check_rfc8251(void) {
    static const struct { const char *name; int packets; } vecs[] = {
        {"testvector01", 2147}, {"testvector02", 1185}, {"testvector03", 998},
        {"testvector04", 1265}, {"testvector05", 2037}, {"testvector06", 1876},
        {"testvector07", 4186}, {"testvector08", 1247}, {"testvector09", 1337},
        {"testvector10", 1912}, {"testvector11", 553}, {"testvector12", 1332}};
    typedef void *(*opus_new_fn)(int, int, int *);
    typedef int (*opus_dec_fn)(void *, const unsigned char *, int, float *, int, int);
    typedef void (*opus_free_fn)(void *);
    void *lib = dlopen("libopus.so.0", RTLD_NOW);
    opus_new_fn opus_new = NULL;
    opus_dec_fn opus_dec = NULL;
    opus_free_fn opus_free = NULL;
    size_t v;
    if (lib) {
        opus_new = (opus_new_fn)dlsym(lib, "opus_decoder_create");
        opus_dec = (opus_dec_fn)dlsym(lib, "opus_decode_float");
        opus_free = (opus_free_fn)dlsym(lib, "opus_decoder_destroy");
        if (!opus_new || !opus_dec || !opus_free) { dlclose(lib); lib = NULL; }
    }
    if (!lib) printf("rfc8251: libopus.so.0 absent, decode-only\n");
    for (v = 0; v < sizeof vecs / sizeof vecs[0]; v++) {
        char path[128];
        uint8_t *bit = NULL;
        size_t n = 0, off = 0;
        int pkts = 0, last_n = 960, err = 0;
        double maxd = 0;
        SautiOpusDecoder *sd;
        void *od = NULL;
        snprintf(path, sizeof path, "tests/data/opus/rfc8251/%s.bit", vecs[v].name);
        bit = load(path, &n);
        CHECK(bit && n > 8);
        if (!bit) continue;
        sd = sauti_opus_decoder_new(2, NULL);
        CHECK(sd);
        if (!sd) { free(bit); continue; }
        if (lib) {
            od = opus_new(48000, 2, &err);
            CHECK(od && err == 0);
        }
        while (off + 8 <= n) {
            int32_t len = (int32_t)be32(bit + off);
            int ns = 0, no = 0, i;
            float a[5760 * 2], b[5760 * 2];
            off += 8;
            if (len < 0 || off + (size_t)len > n) { CHECK(0); break; }
            if (len == 0) {
                ns = sauti_opus_decoder_conceal(sd, last_n, b);
                if (od) no = opus_dec(od, NULL, 0, a, 5760, 0);
            } else {
                SautiOpusPacket pk;
                CHECK(sauti_opus_packet_parse(bit + off, (size_t)len, 0, &pk));
                ns = sauti_opus_decoder_decode(sd, &pk, b);
                if (od) no = opus_dec(od, bit + off, len, a, 5760, 0);
                off += (size_t)len;
            }
            CHECK(ns > 0);
            if (ns > 0) {
                size_t k, nn = (size_t)ns * 2u;
                for (k = 0; k < nn; k++) if (!(b[k] > -1e6f && b[k] < 1e6f)) { CHECK(0); break; }
                last_n = ns;
            }
            if (od) {
                CHECK(no == ns);
                if (no > 0 && ns == no) {
                    double d = 0;
                    for (i = 0; i < ns * 2; i++) {
                        double x = fabs((double)a[i] - (double)b[i]);
                        if (x > d) d = x;
                    }
                    if (d > maxd) maxd = d;
                }
            }
            pkts++;
        }
        CHECK(pkts == vecs[v].packets);
        if (od) {
            CHECK(maxd <= 2e-6);
            opus_free(od);
        }
        printf("%s rfc8251 packets=%d maxdiff=%.3g\n", vecs[v].name, pkts, lib ? maxd : -1.0);
        sauti_opus_decoder_free(sd);
        free(bit);
    }
    if (lib) dlclose(lib);
}

static maktabasauti_result_t read_all_webm(void *st, float *dst, size_t cap, size_t step, unsigned ch, size_t *got) {
    size_t n = 0;
    while (n < cap) {
        size_t k = 0, ask = cap - n;
        maktabasauti_result_t r;
        if (ask > step) ask = step;
        r = maktabasauti_opus_webm_desc.read(st, dst + n * ch, ask, &k);
        n += k;
        if (r != MAKTABASAUTI_OK) { *got = n; return r; }
    }
    *got = n;
    return MAKTABASAUTI_OK;
}

static void check_webm(const char *name, double tol) {
    char path[256];
    uint8_t *file = NULL, *refb = NULL, *ogg = NULL;
    size_t fn = 0, rn = 0, on = 0, got = 0, ref_frames;
    float *pcm = NULL, *ref;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    unsigned ch;
    uint64_t actual = 0;
    double d;
    int32_t score;
    snprintf(path, sizeof path, "tests/data/opus/%s.webm", name);
    file = load(path, &fn);
    snprintf(path, sizeof path, "tests/data/opus/%s.f32", name);
    refb = load(path, &rn);
    snprintf(path, sizeof path, "tests/data/opus/%s.opus", name);
    ogg = load(path, &on);
    CHECK(file && refb);
    if (!file || !refb) { printf("FAIL cannot load webm %s\n", name); g_failures++; free(file); free(refb); free(ogg); return; }
    score = maktabasauti_opus_webm_desc.probe(&maktabasauti_opus_webm_desc, file, fn < 16384u ? fn : 16384u, NULL);
    CHECK(score >= 80);
    CHECK(maktabasauti_opus_desc.probe(&maktabasauti_opus_desc, file, fn < 16384u ? fn : 16384u, NULL) == 0);
    if (ogg) CHECK(maktabasauti_opus_webm_desc.probe(&maktabasauti_opus_webm_desc, ogg, on < 16384u ? on : 16384u, NULL) == 0);
    ref = (float *)refb;
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 1;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { printf("  %s webm: open %d\n", name, (int)r); free(file); free(refb); free(ogg); CHECK(mem.live == 0); return; }
    ch = info.channels;
    ref_frames = rn / (sizeof(float) * ch);
    CHECK(info.sample_rate == 48000);
    CHECK(info.total_frames == ref_frames);
    CHECK(strcmp(info.container_name, "webm") == 0);
    if (ch == 1u) CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_MONO);
    else if (ch == 2u) CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_STEREO);
    else CHECK(info.channel_mask == 0u);
    pcm = (float *)malloc((ref_frames + 8) * ch * sizeof(float));
    r = read_all_webm(st, pcm, ref_frames + 8, 777, ch, &got);
    if (r != MAKTABASAUTI_EOF) printf("  %s webm: read ended with %d (got %zu of %zu)\n", name, (int)r, got, ref_frames);
    CHECK(r == MAKTABASAUTI_EOF);
    CHECK(got == ref_frames);
    if (got == ref_frames) {
        d = max_diff(pcm, ref, got * ch);
        if (d > tol) printf("  %s webm: max diff %.3g\n", name, d);
        CHECK(d <= tol);
    }
    {
        static const unsigned pos_num[3] = {0, 7, 19};
        unsigned k;
        for (k = 0; k < 3; k++) {
            uint64_t at = ref_frames * pos_num[k] / 20u;
            size_t want = ref_frames - (size_t)at < 2000u ? ref_frames - (size_t)at : 2000u, g = 0;
            r = maktabasauti_opus_webm_desc.seek(st, at, 0, &actual);
            CHECK(r == MAKTABASAUTI_OK && actual == at);
            r = read_all_webm(st, pcm, want, 700, ch, &g);
            CHECK(g == want);
            d = max_diff(pcm, ref + (size_t)at * ch, g * ch);
            if (d > tol) printf("  %s webm: seek %llu diff %.3g\n", name, (unsigned long long)at, d);
            CHECK(d <= tol);
        }
        CHECK(maktabasauti_opus_webm_desc.seek(st, ref_frames + 1, 0, &actual) == MAKTABASAUTI_E_OUT_OF_RANGE);
    }
    CHECK(maktabasauti_opus_webm_desc.reset(st) == MAKTABASAUTI_OK);
    r = read_all_webm(st, pcm, ref_frames, 4096, ch, &got);
    CHECK(got == ref_frames);
    CHECK(max_diff(pcm, ref, got * ch) <= tol);
    maktabasauti_opus_webm_desc.close(st);
    CHECK(mem.live == 0 && mem.bad == 0);
    free(pcm); free(file); free(refb); free(ogg);
    printf("%s webm done\n", name);
}

static maktabasauti_result_t read_all_block_webm(void *st, float *dst, size_t cap, size_t step, unsigned ch, size_t *got) {
    size_t n = 0;
    unsigned spins = 0;
    while (n < cap) {
        size_t k = 0, ask = cap - n;
        maktabasauti_result_t r;
        if (ask > step) ask = step;
        r = maktabasauti_opus_webm_desc.read(st, dst + n * ch, ask, &k);
        n += k;
        if (r == MAKTABASAUTI_E_WOULD_BLOCK) {
            if (++spins > 100000u) { *got = n; return MAKTABASAUTI_E_INTERNAL; }
            continue;
        }
        spins = 0;
        if (r != MAKTABASAUTI_OK) { *got = n; return r; }
    }
    *got = n;
    return MAKTABASAUTI_OK;
}

static void check_webm_stream(const char *name, double tol) {
    char path[256], refp[256];
    uint8_t *file = NULL, *refb = NULL;
    size_t fn = 0, rn = 0, got = 0, ref_frames;
    float *pcm = NULL, *ref;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    unsigned ch;
    double d;
    snprintf(path, sizeof path, "tests/data/opus/%s.webm", name);
    snprintf(refp, sizeof refp, "tests/data/opus/%s.f32", name);
    file = load(path, &fn); refb = load(refp, &rn);
    CHECK(file && refb);
    if (!file || !refb) { free(file); free(refb); return; }
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 0; mem.chunk = 7;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); free(refb); CHECK(mem.live == 0); return; }
    ch = info.channels;
    CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK((info.flags & MAKTABASAUTI_STREAM_SEEKABLE) == 0);
    CHECK(info.flags & MAKTABASAUTI_STREAM_LIVE);
    CHECK(maktabasauti_opus_webm_desc.seek(st, 0, 0, NULL) == MAKTABASAUTI_E_NOT_SEEKABLE);
    CHECK(maktabasauti_opus_webm_desc.reset(st) == MAKTABASAUTI_E_NOT_SEEKABLE);
    ref_frames = rn / (sizeof(float) * (size_t)ch);
    pcm = (float *)calloc(ref_frames * (size_t)ch + 8u, sizeof(float));
    CHECK(pcm);
    mem.armed = 1; mem.block_every = 5;
    r = read_all_block_webm(st, pcm, ref_frames, 333, ch, &got);
    CHECK(r == MAKTABASAUTI_OK && got == ref_frames);
    ref = (float *)refb;
    d = max_diff(pcm, ref, got * (size_t)ch);
    if (d > tol) printf("  %s webm stream max diff %.3g\n", name, d);
    CHECK(d <= tol);
    r = maktabasauti_opus_webm_desc.read(st, pcm, 1, &got);
    while (r == MAKTABASAUTI_E_WOULD_BLOCK) r = maktabasauti_opus_webm_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0);
    maktabasauti_opus_webm_desc.close(st);
    free(pcm); free(file); free(refb);
    CHECK(mem.live == 0 && mem.bad == 0);
    printf("%s webm stream done\n", name);
}

#define W_FILEN_OFF 24
#define W_BLOBN_OFF 48
#define W_PKTN_OFF 72
static void check_webm_live_trim(void) {
    uint8_t *file;
    size_t fn = 0, got = 0, max_file = 0, max_blob = 0, max_pkt = 0, total_seek = 0, k;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    maktabasauti_result_t r;
    float pcm[5760];
    unsigned ch, spins = 0;
    file = load("tests/data/opus/live_long.webm", &fn);
    CHECK(file && fn > 65536u);
    if (!file) return;
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 1;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); CHECK(mem.live == 0); return; }
    total_seek = (size_t)info.total_frames;
    ch = info.channels;
    CHECK(ch == 1 && total_seek > 0);
    maktabasauti_opus_webm_desc.close(st);
    CHECK(mem.live == 0 && mem.bad == 0);
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 0; mem.chunk = 11;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); CHECK(mem.live == 0); return; }
    CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(info.flags & MAKTABASAUTI_STREAM_LIVE);
    for (;;) {
        size_t f, b;
        k = 0;
        r = maktabasauti_opus_webm_desc.read(st, pcm, 960, &k);
        if (r == MAKTABASAUTI_E_WOULD_BLOCK) {
            if (++spins > 100000u) break;
            continue;
        }
        spins = 0;
        got += k;
        f = ogg_field(st, W_FILEN_OFF);
        b = ogg_field(st, W_BLOBN_OFF);
        k = ogg_field(st, W_PKTN_OFF);
        if (f > max_file) max_file = f;
        if (b > max_blob) max_blob = b;
        if (k > max_pkt) max_pkt = k;
        if (r != MAKTABASAUTI_OK) break;
    }
    CHECK(r == MAKTABASAUTI_EOF && got == total_seek);
    CHECK(max_file <= 65536u);
    CHECK(max_blob <= 65536u);
    CHECK(max_pkt <= 256u);
    printf("live_long.webm trim file_n<=%zu blob_n<=%zu pkt_n<=%zu frames=%zu of %zu\n",
           max_file, max_blob, max_pkt, got, total_seek);
    maktabasauti_opus_webm_desc.close(st);
    free(file);
    CHECK(mem.live == 0 && mem.bad == 0);
}

/* Synthetic WebM with Xiph / EBML / fixed SimpleBlock lacing.  Packets come from
 * celt_mo_20.opus; PCM is the existing opusdec .f32 (preskip + DiscardPadding). */
enum { WL_NONE = 0, WL_XIPH = 1, WL_FIXED = 2, WL_EBML = 3 };
typedef struct { uint8_t *p; size_t n, cap; } WBuf;
typedef struct { uint8_t *p; size_t n; } WSlice;
static void wb_put(WBuf *b, const void *d, size_t n) {
    if (b->n + n > b->cap) {
        size_t nc = b->cap ? b->cap : 256u;
        uint8_t *g;
        while (nc < b->n + n) nc *= 2u;
        g = (uint8_t *)realloc(b->p, nc);
        if (!g) return;
        b->p = g; b->cap = nc;
    }
    if (d && n) memcpy(b->p + b->n, d, n);
    b->n += n;
}
static void wb_u8(WBuf *b, unsigned v) { uint8_t x = (uint8_t)v; wb_put(b, &x, 1); }
static void wb_id(WBuf *b, uint32_t id) {
    if (id > 0xffffffu) wb_u8(b, id >> 24);
    if (id > 0xffffu) wb_u8(b, id >> 16);
    if (id > 0xffu) wb_u8(b, id >> 8);
    wb_u8(b, id);
}
static void wb_sz(WBuf *b, uint64_t s) {
    int i;
    wb_u8(b, 0x01);
    for (i = 6; i >= 0; i--) wb_u8(b, (unsigned)(s >> (8 * i)));
}
static void wb_el(WBuf *b, uint32_t id, const void *d, size_t n) { wb_id(b, id); wb_sz(b, n); wb_put(b, d, n); }
static void wb_u(WBuf *b, uint32_t id, uint64_t v) {
    uint8_t t[8]; int i;
    for (i = 0; i < 8; i++) t[i] = (uint8_t)(v >> (56 - 8 * i));
    wb_el(b, id, t, 8);
}
static void wb_block(WBuf *out, const WSlice *pk, size_t n, int lace, int group, uint64_t discard_ns) {
    WBuf b = { 0 }; size_t i;
    wb_u8(&b, 0x81);
    wb_u8(&b, 0); wb_u8(&b, 0);
    if (n <= 1u || lace == WL_NONE) {
        wb_u8(&b, 0x80);
        if (n) wb_put(&b, pk[0].p, pk[0].n);
    } else {
        wb_u8(&b, 0x80u | (unsigned)(lace << 1));
        wb_u8(&b, (unsigned)n - 1u);
        if (lace == WL_XIPH) {
            for (i = 0; i + 1u < n; i++) {
                size_t s = pk[i].n;
                while (s >= 255u) { wb_u8(&b, 255); s -= 255u; }
                wb_u8(&b, (unsigned)s);
            }
        } else if (lace == WL_EBML) {
            int64_t prev = 0;
            for (i = 0; i + 1u < n; i++) {
                if (i == 0) {
                    wb_u8(&b, 0x40u | (unsigned)(pk[0].n >> 8));
                    wb_u8(&b, (unsigned)(pk[0].n & 0xffu));
                    prev = (int64_t)pk[0].n;
                } else {
                    const int64_t diff = (int64_t)pk[i].n - prev;
                    const unsigned v = (unsigned)(diff + 8191);
                    wb_u8(&b, 0x40u | (v >> 8));
                    wb_u8(&b, v & 0xffu);
                    prev = (int64_t)pk[i].n;
                }
            }
        }
        for (i = 0; i < n; i++) wb_put(&b, pk[i].p, pk[i].n);
    }
    if (group) {
        WBuf g = { 0 };
        wb_el(&g, 0xA1, b.p, b.n);
        if (discard_ns) wb_u(&g, 0x75A2, discard_ns);
        wb_el(out, 0xA0, g.p, g.n);
        free(g.p);
    } else wb_el(out, 0xA3, b.p, b.n);
    free(b.p);
}
static int ogg_pkts(const uint8_t *f, size_t fn, WSlice **out, size_t *no) {
    size_t i = 0, n = 0, cap = 0, cn = 0, cc = 0;
    uint8_t *cur = NULL;
    WSlice *pk = NULL;
    while (i + 27u <= fn) {
        unsigned segs, k, acc;
        size_t body;
        if (memcmp(f + i, "OggS", 4) != 0) { i++; continue; }
        segs = f[i + 26];
        if (i + 27u + segs > fn) break;
        body = i + 27u + segs; acc = 0;
        for (k = 0; k < segs; k++) {
            unsigned s = f[i + 27u + k];
            uint8_t *g;
            if (body + acc + s > fn) goto done;
            if (cn + s > cc) {
                size_t nc = cc ? cc * 2u : 256u;
                while (nc < cn + s) nc *= 2u;
                g = (uint8_t *)realloc(cur, nc);
                if (!g) goto done;
                cur = g; cc = nc;
            }
            memcpy(cur + cn, f + body + acc, s); cn += s; acc += s;
            if (s < 255u) {
                if (n == cap) {
                    WSlice *np;
                    cap = cap ? cap * 2u : 8u;
                    np = (WSlice *)realloc(pk, cap * sizeof *pk);
                    if (!np) goto done;
                    pk = np;
                }
                pk[n].p = (uint8_t *)malloc(cn ? cn : 1u);
                if (!pk[n].p) goto done;
                memcpy(pk[n].p, cur, cn); pk[n].n = cn; n++;
                cn = 0;
            }
        }
        i = body + acc;
    }
done:
    free(cur);
    *out = pk; *no = n;
    return n >= 3u;
}
enum { WX_OK = 0, WX_ENC = 1, WX_VORBIS = 2, WX_NOPRIV = 3 };
static uint8_t *build_laced_webm(const WSlice *head, const WSlice *au, size_t na, int lace, int extra, size_t *out_n) {
    WBuf f = { 0 }, seg = { 0 }, tr = { 0 }, te = { 0 }, cl = { 0 };
    uint32_t preskip;
    uint64_t delay, discard;
    size_t i;
    static const uint8_t ebml[] = { 0x42, 0x82, 0x84, 'w', 'e', 'b', 'm' };
    if (!head || head->n < 19u || !au || !na) return NULL;
    preskip = (uint32_t)head->p[10] | ((uint32_t)head->p[11] << 8);
    delay = (uint64_t)preskip * 1000000000ull / 48000ull;
    discard = 840ull * 1000000000ull / 48000ull;
    wb_el(&f, 0x1A45DFA3, ebml, sizeof ebml);
    wb_u(&te, 0xD7, 1); wb_u(&te, 0x83, 2);
    if (extra == WX_VORBIS) wb_el(&te, 0x86, "A_VORBIS", 8);
    else wb_el(&te, 0x86, "A_OPUS", 6);
    if (extra != WX_NOPRIV) wb_el(&te, 0x63A2, head->p, head->n);
    if (extra == WX_ENC) { static const uint8_t enc[1] = { 0 }; wb_el(&te, 0x6D80, enc, 1); }
    wb_u(&te, 0x56AA, delay);
    wb_el(&tr, 0xAE, te.p, te.n);
    wb_el(&seg, 0x1654AE6B, tr.p, tr.n);
    wb_u(&cl, 0xE7, 0);
    if (lace == WL_FIXED) {
        for (i = 0; i < na; ) {
            int last;
            if (i + 1u < na && au[i].n == au[i + 1u].n && au[i].n) {
                last = (i + 2u >= na);
                wb_block(&cl, au + i, 2, WL_FIXED, last, last ? discard : 0);
                i += 2u;
            } else {
                last = (i + 1u >= na);
                wb_block(&cl, au + i, 1, WL_NONE, last, last ? discard : 0);
                i++;
            }
        }
    } else {
        for (i = 0; i < na; ) {
            size_t take = (i + 3u <= na) ? 3u : 1u;
            int last = (i + take >= na);
            wb_block(&cl, au + i, take, take > 1u ? lace : WL_NONE, last, last ? discard : 0);
            i += take;
        }
    }
    wb_id(&seg, 0x1F43B675); wb_sz(&seg, cl.n); wb_put(&seg, cl.p, cl.n);
    wb_id(&f, 0x18538067); wb_sz(&f, seg.n); wb_put(&f, seg.p, seg.n);
    free(seg.p); free(tr.p); free(te.p); free(cl.p);
    *out_n = f.n;
    return f.p;
}
static void check_webm_lacing_one(const char *label, int lace, const WSlice *head, const WSlice *au, size_t na,
                                  const float *ref, size_t ref_frames, unsigned ch) {
    uint8_t *file; size_t fn = 0, got = 0;
    float *pcm; void *st = NULL;
    Mem mem; maktabasauti_host_t h; maktabasauti_stream_info_t info;
    maktabasauti_result_t r; double d;
    file = build_laced_webm(head, au, na, lace, WX_OK, &fn);
    CHECK(file && fn > 64u);
    if (!file) return;
    CHECK(maktabasauti_opus_webm_desc.probe(&maktabasauti_opus_webm_desc, file, fn > 4096u ? 4096u : fn, NULL) == 90);
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 1;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); CHECK(mem.live == 0); return; }
    CHECK(info.total_frames == ref_frames);
    pcm = (float *)malloc((ref_frames + 8u) * ch * sizeof(float));
    CHECK(pcm);
    r = read_all_webm(st, pcm, ref_frames + 8u, 777, ch, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == ref_frames);
    if (got == ref_frames) {
        d = max_diff(pcm, ref, got * ch);
        if (d > 2e-6) printf("  webm lace %s max diff %.3g\n", label, d);
        CHECK(d <= 2e-6);
    }
    maktabasauti_opus_webm_desc.close(st);
    free(pcm); free(file);
    CHECK(mem.live == 0 && mem.bad == 0);
    printf("webm lace %s done\n", label);
}
static void check_webm_lacing(void) {
    uint8_t *ogg = NULL, *refb = NULL;
    size_t on = 0, rn = 0, np = 0, i;
    WSlice *pk = NULL;
    float *ref;
    unsigned ch;
    ogg = load("tests/data/opus/celt_mo_20.opus", &on);
    refb = load("tests/data/opus/celt_mo_20.f32", &rn);
    CHECK(ogg && refb);
    if (!ogg || !refb) { free(ogg); free(refb); return; }
    CHECK(ogg_pkts(ogg, on, &pk, &np) && np >= 3u);
    if (!pk || np < 3u) { free(ogg); free(refb); return; }
    ch = pk[0].p[9];
    CHECK(ch == 1u && rn % (sizeof(float) * ch) == 0);
    ref = (float *)refb;
    check_webm_lacing_one("xiph", WL_XIPH, &pk[0], pk + 2, np - 2u, ref, rn / (sizeof(float) * ch), ch);
    check_webm_lacing_one("ebml", WL_EBML, &pk[0], pk + 2, np - 2u, ref, rn / (sizeof(float) * ch), ch);
    check_webm_lacing_one("fixed", WL_FIXED, &pk[0], pk + 2, np - 2u, ref, rn / (sizeof(float) * ch), ch);
    for (i = 0; i < np; i++) free(pk[i].p);
    free(pk); free(ogg); free(refb);
}

static void webm_must_fail(const uint8_t *file, size_t fn, maktabasauti_result_t want, int32_t probe_want) {
    Mem mem; maktabasauti_host_t h; maktabasauti_stream_info_t info; void *st = NULL;
    maktabasauti_result_t r;
    int32_t pr;
    CHECK(file && fn);
    if (!file) return;
    pr = maktabasauti_opus_webm_desc.probe(&maktabasauti_opus_webm_desc, file, fn > 4096u ? 4096u : fn, NULL);
    CHECK(pr == probe_want);
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 1;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == want && st == NULL);
    CHECK(mem.live == 0 && mem.bad == 0);
}

static void check_webm_reject(void) {
    uint8_t *ogg = NULL, *file;
    size_t on = 0, np = 0, fn = 0, i;
    WSlice *pk = NULL;
    ogg = load("tests/data/opus/celt_mo_20.opus", &on);
    CHECK(ogg && ogg_pkts(ogg, on, &pk, &np) && np >= 3u);
    if (!ogg || !pk || np < 3u) { free(ogg); return; }
    file = build_laced_webm(&pk[0], pk + 2, np - 2u, WL_NONE, WX_ENC, &fn);
    webm_must_fail(file, fn, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, 90);
    free(file);
    file = build_laced_webm(&pk[0], pk + 2, np - 2u, WL_NONE, WX_VORBIS, &fn);
    webm_must_fail(file, fn, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, 0);
    free(file);
    file = build_laced_webm(&pk[0], pk + 2, np - 2u, WL_NONE, WX_NOPRIV, &fn);
    webm_must_fail(file, fn, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, 90);
    free(file);
    file = build_laced_webm(&pk[0], pk + 2, np - 2u, WL_NONE, WX_OK, &fn);
    CHECK(file && fn > 128u);
    if (file) {
        size_t cut = 0, k;
        for (k = 0; k + 4u < fn; k++)
            if (file[k] == 0x1Fu && file[k + 1] == 0x43u && file[k + 2] == 0xB6u && file[k + 3] == 0x75u) {
                cut = k;
                break;
            }
        CHECK(cut > 64u);
        webm_must_fail(file, cut, MAKTABASAUTI_E_UNSUPPORTED_FORMAT, 90);
        webm_must_fail(file, 32u, MAKTABASAUTI_E_TRUNCATED, 0);
        free(file);
    }
    for (i = 0; i < np; i++) free(pk[i].p);
    free(pk); free(ogg);
    printf("webm reject done\n");
}

static void check_webm_tags(void) {
    uint8_t *file = NULL, *refb = NULL;
    size_t fn = 0, rn = 0, got = 0, needed = 0;
    float *pcm = NULL, *ref;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    char tag[64];
    maktabasauti_result_t r;
    unsigned ch;
    double d;
    file = load("tests/data/opus/celt_mo_20_tags.webm", &fn);
    refb = load("tests/data/opus/celt_mo_20.f32", &rn);
    CHECK(file && refb);
    if (!file || !refb) { free(file); free(refb); return; }
    CHECK(maktabasauti_opus_webm_desc.flags & MAKTABASAUTI_CODEC_FLAG_HAS_TAGS);
    memset(&mem, 0, sizeof mem);
    mem.p = file; mem.n = fn; mem.seekable = 1;
    host_of(&h, &mem);
    r = maktabasauti_opus_webm_desc.open(&maktabasauti_opus_webm_desc, &h, NULL, &info, &st);
    CHECK(r == MAKTABASAUTI_OK && st);
    if (r != MAKTABASAUTI_OK) { free(file); free(refb); CHECK(mem.live == 0); return; }
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "title", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
    CHECK(needed == 12 && strcmp(tag, "Sauti Title") == 0);
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "TITLE", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
    CHECK(strcmp(tag, "Sauti Title") == 0);
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "artist", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
    CHECK(strcmp(tag, "Klucznik") == 0);
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "ALBUM", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
    CHECK(strcmp(tag, "Opus Album") == 0);
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "comment", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
    CHECK(strcmp(tag, "Hello WebM") == 0);
    memcpy(tag, "XXXX", 4);
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "title", tag, 4, &needed) == MAKTABASAUTI_E_BUFFER_TOO_SMALL);
    CHECK(needed == 12 && tag[0] == 'X');
    CHECK(maktabasauti_opus_webm_desc.get_tag(st, "nosuch", tag, sizeof tag, &needed) == MAKTABASAUTI_E_UNSUPPORTED_FEATURE);
    ch = info.channels;
    pcm = (float *)malloc((rn / sizeof(float) + 8u) * sizeof(float));
    CHECK(pcm);
    r = read_all_webm(st, pcm, rn / (sizeof(float) * (size_t)ch) + 8u, 777, ch, &got);
    CHECK(r == MAKTABASAUTI_EOF);
    CHECK(got == rn / (sizeof(float) * (size_t)ch));
    ref = (float *)refb;
    d = max_diff(pcm, ref, got * (size_t)ch);
    if (d > 2e-6) printf("  celt_mo_20_tags pcm max diff %.3g\n", d);
    CHECK(d <= 2e-6);
    maktabasauti_opus_webm_desc.close(st);
    free(pcm); free(file); free(refb);
    CHECK(mem.live == 0 && mem.bad == 0);
    printf("celt_mo_20_tags webm tags done\n");
}

int main(void) {
    /* tolerance: a few float epsilons; the files with mode changes conceal the previous CELT frame for the cross fade, and that concealment filter amplifies rounding differences */
    static const struct { const char *name; double tol; } files[] = {
        {"celt_st_20", 2e-6}, {"celt_mo_20", 2e-6}, {"celt_st_10", 2e-6}, {"celt_st_5", 2e-6}, {"celt_mo_2_5", 2e-6}, {"celt_st_20_lowrate", 2e-6}, {"celt_st_20_wb", 2e-6}, {"celt_st_20_nb", 2e-6},
        {"silk_nb_mo_20", 1e-9}, {"silk_mb_st_20", 1e-9}, {"silk_wb_mo_60", 1e-9}, {"silk_wb_st_10", 1e-9}, {"hybrid_swb_mo_20", 2e-6}, {"hybrid_fb_st_10", 2e-6},
        {"torture_21", 1e-4}, {"torture_22", 1e-4}, {"torture_23", 1e-4}, {"torture_mono", 1e-4},
        {"surr_3", 2e-6}, {"surr_51", 2e-6}, {"surr_4", 2e-6}, {"surr_71", 2e-6},
        {"surr_255", 2e-6}, {"surr_3_sil", 2e-6},
        {"silk_hole", 1e-4}, {"silk_st_hole", 1e-4}, {"hybrid_st_hole", 1e-4}, {"hybrid_mo_hole", 1e-4},
        {"r128_track", 1e-5}, {"r128_album", 1e-5}, {"r128_both", 1e-5}, {"r128_combo", 1e-5},
        {"real_st", 2e-6}, {"real_speech", 2e-6}};
    size_t i;
    check_gain_range();
    check_header_gain();
    check_live_header_eof();
    check_ms_framing();
    check_stream("celt_mo_20", 2e-6);
    check_stream("silk_nb_mo_20", 1e-9);
    check_stream("surr_3", 2e-6);
    check_stream("silk_hole", 1e-4);
    check_live_trim();
    check_rfc8251();
    {
        static const struct { const char *name; double tol; } webm[] = {
            {"celt_st_20", 2e-6}, {"celt_mo_20", 2e-6},
            {"silk_nb_mo_20", 1e-9}, {"silk_mb_st_20", 1e-9},
            {"hybrid_fb_st_10", 2e-6}, {"real_st", 2e-6},
            {"surr_3", 2e-6}, {"surr_4", 2e-6}, {"surr_51", 2e-6}, {"surr_71", 2e-6},
            {"surr_255", 2e-6}, {"surr_3_sil", 2e-6},
        };
        unsigned k;
        for (k = 0; k < sizeof webm / sizeof webm[0]; k++)
            check_webm(webm[k].name, webm[k].tol);
        check_webm_stream("celt_mo_20", 2e-6);
        check_webm_stream("silk_nb_mo_20", 1e-9);
        check_webm_stream("surr_3", 2e-6);
        check_webm_live_trim();
        check_webm_lacing();
        check_webm_reject();
        check_webm_tags();
    }
    {
        static const uint8_t map255[3] = {0, 2, 1};
        check_downmix("surr_3", 1, 3, NULL, 2e-6);
        check_downmix("surr_4", 1, 4, NULL, 2e-6);
        check_downmix("surr_51", 1, 6, NULL, 2e-6);
        check_downmix("surr_71", 1, 8, NULL, 2e-6);
        check_downmix("surr_3_sil", 1, 3, NULL, 2e-6);
        check_downmix("surr_255", 255, 3, map255, 2e-6);
        check_downmix("celt_st_20", 0, 2, NULL, 2e-6);
        printf("downmix done\n");
    }
    check_chain("tests/data/opus/chain_same.opus", "tests/data/opus/celt_st_20.f32", "tests/data/opus/silk_mb_st_20.f32", 2e-6, 1e-9, 1);
    check_chain("tests/data/opus/chain_diff.opus", "tests/data/opus/celt_mo_20.f32", "tests/data/opus/celt_st_20.f32", 2e-6, 2e-6, 0);
    check_chain("tests/data/opus/chain_surr.opus", "tests/data/opus/surr_3.f32", "tests/data/opus/celt_st_20.f32", 2e-6, 2e-6, 0);
    for (i = 0; i < sizeof files / sizeof files[0]; i++) {
        check_file(files[i].name, 1000 + 777 * i, files[i].tol);
        printf("%s done\n", files[i].name);
    }
    check_damage();
    check_core_fuzz();
    {
        char tag[32];
        size_t needed = 0, fn = 0;
        uint8_t *file = load("tests/data/opus/r128_both.opus", &fn);
        void *st = NULL;
        Mem mem;
        maktabasauti_host_t h;
        maktabasauti_stream_info_t info;
        CHECK(file);
        if (file) {
            CHECK(do_open(&mem, &h, file, fn, &st, &info) == MAKTABASAUTI_OK);
            CHECK(maktabasauti_opus_desc.get_tag(st, "R128_TRACK_GAIN", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
            CHECK(needed == 6 && strcmp(tag, "-1536") == 0);
            CHECK(maktabasauti_opus_desc.get_tag(st, "r128_album_gain", tag, sizeof tag, &needed) == MAKTABASAUTI_OK);
            CHECK(strcmp(tag, "1536") == 0);
            maktabasauti_opus_desc.close(st);
            CHECK(mem.live == 0 && mem.bad == 0);
            free(file);
        }
    }
    if (g_failures) { printf("%d FAILURES\n", g_failures); return 1; }
    printf("ALL OK\n");
    return 0;
}
