/* Organya: parser Org-01/02/03, zegar melodii i odmowy.
 * Grajaca nuta nie wydaje PCM: skala bajtu glosnosci nie jest w nocie.
 * Perkusja, miks wielu sciezek i Org-10/16 tez sa odmowa.
 * Petla bez przeciecia granicy nie ma konca odczytu.
 * loop=off konczy ja po jednym pasie [0, koniec). Odmowa zostaje odmowa.
 * Bajt glosnosci 255 znaczy brak zmiany. Bajty 0..254 nie graja.
 * Ogon pi, ktory dochodzi do nastepnej nuty, jest odmowa. */
#include "maktabasauti/maktabasauti_org.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d\n", __FILE__, __LINE__); return 1; } } while (0)

typedef struct {
    const uint8_t *p;
    size_t n, pos;
    int seekable, known;
    const char *rate;
    const char *loop;
    size_t live;
    int bad;
} Mem;

static void *H_alloc(void *user, size_t n) {
    Mem *m = user;
    void *p = malloc(n ? n : 1);
    if (p) m->live++;
    return p;
}
static void H_free(void *user, void *p) {
    Mem *m = user;
    if (!p) { m->bad++; return; }
    free(p);
    m->live--;
}
static void *H_realloc(void *user, void *p, size_t n) {
    (void)user;
    return realloc(p, n ? n : 1);
}
static int64_t H_read(void *user, maktabasauti_reader_t *rd, void *buf, size_t n) {
    Mem *m = user;
    size_t k;
    (void)rd;
    if (m->pos >= m->n) return 0;
    k = m->n - m->pos;
    if (k > n) k = n;
    memcpy(buf, m->p + m->pos, k);
    m->pos += k;
    return (int64_t)k;
}
static int64_t H_seek(void *user, maktabasauti_reader_t *rd, int64_t off, int whence) {
    Mem *m = user;
    (void)rd;
    (void)whence;
    if (!m->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE;
    if (off < 0 || (size_t)off > m->n) return MAKTABASAUTI_E_OUT_OF_RANGE;
    m->pos = (size_t)off;
    return off;
}
static int64_t H_size(void *user, maktabasauti_reader_t *rd) {
    Mem *m = user;
    (void)rd;
    return m->known ? (int64_t)m->n : -1;
}
static const char *H_opt(void *user, const char *key) {
    Mem *m = user;
    if (key && strcmp(key, "org.rate") == 0) return m->rate;
    if (key && strcmp(key, "loop") == 0) return m->loop;
    return NULL;
}
static void host_of(maktabasauti_host_t *h, Mem *m) {
    memset(h, 0, sizeof *h);
    h->struct_size = sizeof *h;
    h->user = m;
    h->alloc = H_alloc;
    h->realloc = H_realloc;
    h->free = H_free;
    h->read = H_read;
    h->seek = H_seek;
    h->size = H_size;
    h->option = H_opt;
}

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

typedef struct {
    uint16_t freq;
    uint8_t wave, pipi, n;
    uint32_t x[4];
    uint8_t key[4], len[4], vol[4], pan[4];
} Tr;

static uint8_t *build(size_t *out_n, const char *magic, unsigned wait, unsigned line, unsigned dot,
                      uint32_t loop_a, uint32_t loop_b, const Tr *tr) {
    size_t bytes = 114u, pos = 18u;
    unsigned t, i;
    uint8_t *b;
    for (t = 0; t < 16u; t++) bytes += (size_t)tr[t].n * 8u;
    b = (uint8_t *)calloc(1, bytes);
    if (!b) return NULL;
    memcpy(b, magic, 6);
    put16(b + 6, wait);
    b[8] = (uint8_t)line;
    b[9] = (uint8_t)dot;
    put32(b + 10, loop_a);
    put32(b + 14, loop_b);
    for (t = 0; t < 16u; t++) {
        put16(b + pos, tr[t].freq ? tr[t].freq : 1000u);
        b[pos + 2] = tr[t].wave;
        b[pos + 3] = tr[t].pipi;
        put16(b + pos + 4, tr[t].n);
        pos += 6u;
    }
    for (t = 0; t < 16u; t++) {
        for (i = 0; i < tr[t].n; i++) put32(b + pos + (size_t)i * 4u, tr[t].x[i]);
        pos += (size_t)tr[t].n * 4u;
        for (i = 0; i < tr[t].n; i++) b[pos++] = tr[t].key[i];
        for (i = 0; i < tr[t].n; i++) b[pos++] = tr[t].len[i];
        for (i = 0; i < tr[t].n; i++) b[pos++] = tr[t].vol[i];
        for (i = 0; i < tr[t].n; i++) b[pos++] = tr[t].pan[i];
    }
    *out_n = bytes;
    return b;
}

static maktabasauti_result_t do_open_loop(Mem *mem, const uint8_t *p, size_t n, int seekable, int known, const char *rate,
                                         const char *loop, void **st, maktabasauti_stream_info_t *info, maktabasauti_host_t *h) {
    memset(mem, 0, sizeof *mem);
    mem->p = p;
    mem->n = n;
    mem->seekable = seekable;
    mem->known = known;
    mem->rate = rate;
    mem->loop = loop;
    host_of(h, mem);
    *st = NULL;
    return maktabasauti_org_desc.open(&maktabasauti_org_desc, h, NULL, info, st);
}

static maktabasauti_result_t do_open(Mem *mem, const uint8_t *p, size_t n, int seekable, int known, const char *rate,
                                    void **st, maktabasauti_stream_info_t *info, maktabasauti_host_t *h) {
    return do_open_loop(mem, p, n, seekable, known, rate, NULL, st, info, h);
}

static void close_st(void *st) { if (st) maktabasauti_org_desc.close(st); }

static int near(float a, float b) { float d = a - b; if (d < 0) d = -d; return d < 1e-5f; }

static Tr silence_tracks(void) {
    Tr z;
    memset(&z, 0, sizeof z);
    return z;
}

int main(void) {
    int8_t wave[256];
    int sample = 0;
    float amp = 0, left = 0, right = 0;
    uint8_t access[114];
    uint8_t *b;
    size_t n = 0, got = 0;
    void *st = NULL;
    Mem mem;
    maktabasauti_host_t h;
    maktabasauti_stream_info_t info;
    float pcm[16];
    uint64_t actual = 0;
    maktabasauti_result_t r;
    Tr tr[16];
    unsigned i;
    const uint8_t hdr[18] = {
        0x4f, 0x72, 0x67, 0x2d, 0x30, 0x32, 0x64, 0x00, 0x04, 0x04,
        0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00
    };

    CHECK(maktabasauti_org_point_rate(45u, 1000u) == 56320u);
    CHECK(maktabasauti_org_period(45u) == 128u);
    CHECK(maktabasauti_org_point_rate(45u, 1000u) / maktabasauti_org_period(45u) == 440u);
    CHECK(maktabasauti_org_point_rate(45u, 1001u) == 56321u);
    CHECK(maktabasauti_org_point_rate(0u, 100u) == 32508u);
    CHECK(maktabasauti_org_point_rate(0u, 1000u) == 33408u);
    CHECK(maktabasauti_org_point_rate(95u, 1000u) == 63232u);
    CHECK(maktabasauti_org_period(95u) == 8u);
    CHECK(maktabasauti_org_point_rate(96u, 1000u) == 0u);
    CHECK(maktabasauti_org_point_rate(255u, 1000u) == 0u);
    CHECK(maktabasauti_org_point_rate(45u, 99u) == 0u);
    CHECK(maktabasauti_org_point_rate(45u, 1901u) == 0u);
    CHECK(maktabasauti_org_period(96u) == 0u);

    memset(wave, 7, sizeof wave);
    wave[0] = 10;
    wave[1] = 11;
    wave[2] = 12;
    wave[4] = 14;
    wave[64] = 20;
    CHECK(maktabasauti_org_point(0u, 3u, wave, &sample) == 1 && sample == 10);
    CHECK(maktabasauti_org_point(0u, 4u, wave, &sample) == 1 && sample == 11);
    CHECK(maktabasauti_org_point(12u, 2u, wave, &sample) == 1 && sample == 11);
    CHECK(maktabasauti_org_point(24u, 2u, wave, &sample) == 1 && sample == 12);
    CHECK(maktabasauti_org_point(36u, 2u, wave, &sample) == 1 && sample == 14);
    CHECK(maktabasauti_org_point(84u, 2u, wave, &sample) == 1 && sample == 20);
    wave[0] = -5;
    CHECK(maktabasauti_org_point(0u, 0u, wave, &sample) == 1 && sample == -5);
    CHECK(maktabasauti_org_point(0u, 0u, NULL, &sample) == 0);

    CHECK(maktabasauti_org_amplitude(0.0f, &amp) == 1 && near(amp, 0.1f));
    CHECK(maktabasauti_org_amplitude(1.0f, &amp) == 1 && amp == 1.0f);
    CHECK(maktabasauti_org_amplitude(-0.01f, &amp) == 0);
    CHECK(maktabasauti_org_amplitude(1.01f, &amp) == 0);
    CHECK(maktabasauti_org_pan(0.0f, &left, &right) == 1 && left == 1.0f && near(right, 0.05f));
    CHECK(maktabasauti_org_pan(0.5f, &left, &right) == 1 && left == 1.0f && right == 1.0f);
    CHECK(maktabasauti_org_pan(1.0f, &left, &right) == 1 && near(left, 0.05f) && right == 1.0f);
    CHECK(maktabasauti_org_pan(0.25f, &left, &right) == 1 && left == 1.0f && near(right, 0.2236068f));
    CHECK(maktabasauti_org_pan(-0.1f, &left, &right) == 0);

    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"Org-01", 6, NULL) == 90);
    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"Org-02xxxx", 10, NULL) == 90);
    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"Org-03", 6, ".org") == 90);
    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"Org-10", 6, NULL) == 0);
    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"Org-16", 6, NULL) == 0);
    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"org-02", 6, NULL) == 0);
    CHECK(maktabasauti_org_desc.probe(&maktabasauti_org_desc, (const uint8_t *)"Org-0", 5, NULL) == 0);

    memset(access, 0, sizeof access);
    memcpy(access, hdr, sizeof hdr);
    r = do_open(&mem, access, sizeof access, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && st);
    CHECK(info.sample_rate == 10u && info.channels == 2u && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_STEREO);
    CHECK(info.native_format == MAKTABASAUTI_FORMAT_F32);
    CHECK(strcmp(info.codec_name, "org") == 0);
    CHECK(strcmp(info.codec_profile, "Org-02") == 0);
    CHECK(strcmp(info.container_name, "org") == 0);
    CHECK(maktabasauti_org_desc.last_error(st) == NULL);
    memset(pcm, 0x5a, sizeof pcm);
    r = maktabasauti_org_desc.read(st, pcm, 3, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 3u);
    CHECK(pcm[0] == 0.0f && pcm[5] == 0.0f);
    CHECK(maktabasauti_org_desc.seek(st, 128u, 0, &actual) == MAKTABASAUTI_OK && actual == 128u);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f && pcm[1] == 0.0f);
    CHECK(maktabasauti_org_desc.seek(st, 129u, 0, &actual) == MAKTABASAUTI_OK && actual == 129u);
    CHECK(maktabasauti_org_desc.seek(st, 1000000u, 0, &actual) == MAKTABASAUTI_OK && actual == 1000000u);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f && pcm[1] == 0.0f);
    CHECK(maktabasauti_org_desc.reset(st) == MAKTABASAUTI_OK);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f && pcm[1] == 0.0f);
    close_st(st);
    st = NULL;
    CHECK(mem.live == 0 && mem.bad == 0);

    r = do_open(&mem, access, sizeof access, 0, 0, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(maktabasauti_org_desc.seek(st, 4u, 0, &actual) == MAKTABASAUTI_OK && actual == 4u);
    close_st(st);
    st = NULL;
    CHECK(mem.live == 0 && mem.bad == 0);

    r = do_open(&mem, access, sizeof access, 1, 1, NULL, &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL && mem.live == 0);
    r = do_open(&mem, access, sizeof access, 1, 1, "44100", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    close_st(st);
    st = NULL;
    CHECK(mem.live == 0 && mem.bad == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    b = build(&n, "Org-02", 128u, 4u, 4u, 0u, 2u, tr);
    CHECK(b);
    r = do_open(&mem, b, n, 1, 1, "125", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    close_st(st);
    st = NULL;
    free(b);
    CHECK(mem.live == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    b = build(&n, "Org-02", 128u, 4u, 4u, 0u, 2u, tr);
    r = do_open(&mem, b, n, 1, 1, "44100", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL);
    free(b);
    CHECK(mem.live == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    b = build(&n, "Org-01", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH && strcmp(info.codec_profile, "Org-01") == 0);
    r = maktabasauti_org_desc.read(st, pcm, 8, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 8u && pcm[0] == 0.0f);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f);
    close_st(st);
    st = NULL;
    free(b);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    b = build(&n, "Org-02", 0u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL);
    free(b);
    b = build(&n, "Org-02", 2001u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "1", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL);
    free(b);
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 0u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL);
    free(b);
    b = build(&n, "Org-02", 100u, 4u, 4u, 8u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL);
    free(b);
    CHECK(mem.live == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 1;
    tr[0].x[0] = 4;
    tr[0].key[0] = 45;
    tr[0].len[0] = 1;
    tr[0].vol[0] = 200;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 4u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(maktabasauti_org_desc.last_error(st) == NULL);
    pcm[0] = 1.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f);
    close_st(st);
    st = NULL;
    free(b);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 1;
    tr[0].key[0] = 45;
    tr[0].len[0] = 1;
    tr[0].vol[0] = 200;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    pcm[0] = 3.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got == 0u && pcm[0] == 3.0f);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].pan[0] = 255;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "pan bez wartosci bezwzglednej") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 2;
    tr[0].x[0] = 0;
    tr[0].x[1] = 1;
    tr[0].key[0] = 255;
    tr[0].key[1] = 45;
    tr[0].len[0] = 1;
    tr[0].len[1] = 1;
    tr[0].pan[0] = 6;
    tr[0].pan[1] = 255;
    tr[0].vol[0] = 255;
    tr[0].vol[1] = 255;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "glosnosc bez wartosci bezwzglednej") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].vol[0] = 200;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 2;
    tr[0].x[1] = 2;
    tr[0].key[0] = 45;
    tr[0].key[1] = 47;
    tr[0].vol[0] = 200;
    tr[0].vol[1] = 200;
    tr[0].len[0] = 2;
    tr[0].len[1] = 2;
    tr[0].pan[0] = 6;
    tr[0].pan[1] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].x[1] = 1;
    tr[0].len[0] = 2;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nakladajace sie nuty") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 1;
    tr[0].len[0] = 5;
    tr[0].x[0] = 0;
    tr[0].key[0] = 45;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 4u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina koniec pasa") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].len[0] = 1;
    tr[0].key[0] = 100;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "klawisz poza 0..95") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].key[0] = 45;
    tr[0].freq = 50;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "czestotliwosc poza 100..1900") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].freq = 1000;
    tr[0].wave = 100;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "fala poza 0..99") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].wave = 0;
    tr[0].pan[0] = 13;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "pan poza 0..12") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].pan[0] = 6;
    tr[0].pipi = 1;
    tr[0].key[0] = 45;
    tr[0].len[0] = 1;
    b = build(&n, "Org-02", 1u, 4u, 4u, 0u, 10u, tr);
    r = do_open(&mem, b, n, 1, 1, "1000", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "siatka okresu") == 0);
    close_st(st);
    st = NULL;
    free(b);

    b = build(&n, "Org-01", 1u, 4u, 4u, 0u, 10u, tr);
    r = do_open(&mem, b, n, 1, 1, "1000", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 1u, tr);
    r = do_open(&mem, b, n, 1, 1, "56320", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina koniec pasa") == 0);
    close_st(st);
    st = NULL;
    free(b);

    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 2u, tr);
    r = do_open(&mem, b, n, 1, 1, "56320", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].pipi = 0;
    tr[1] = tr[0];
    tr[1].x[0] = 0;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "miks wielu sciezek nie ma opisu") == 0);
    close_st(st);
    st = NULL;
    free(b);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[8].n = 1;
    tr[8].key[0] = 200;
    tr[8].len[0] = 1;
    tr[8].pan[0] = 6;
    b = build(&n, "Org-03", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && strcmp(info.codec_profile, "Org-03") == 0);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "perkusja nie ma opisu odtwarzania") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[8].key[0] = 255;
    b = build(&n, "Org-03", 100u, 4u, 4u, 0u, 4u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && maktabasauti_org_desc.last_error(st) == NULL);
    r = maktabasauti_org_desc.read(st, pcm, 4, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 4u && pcm[0] == 0.0f);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f);
    close_st(st);
    st = NULL;
    free(b);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 2;
    tr[0].x[0] = 2;
    tr[0].x[1] = 2;
    tr[0].key[0] = 45;
    tr[0].key[1] = 47;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && st == NULL);
    free(b);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].pipi = 2;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && st == NULL);
    free(b);

    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    b = (uint8_t *)realloc(b, n + 1u);
    CHECK(b);
    b[n] = 0;
    r = do_open(&mem, b, n + 1u, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && st == NULL);
    free(b);

    r = do_open(&mem, hdr, sizeof hdr, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_TRUNCATED && st == NULL && mem.live == 0);
    r = do_open(&mem, (const uint8_t *)"Org-10", 6, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && st == NULL && mem.live == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 1;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n - 1u, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_TRUNCATED && st == NULL);
    free(b);
    CHECK(mem.live == 0 && mem.bad == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 1;
    tr[0].x[0] = 2;
    tr[0].key[0] = 45;
    tr[0].len[0] = 3;
    tr[0].vol[0] = 200;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina poczatek petli") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].x[0] = 0;
    tr[0].len[0] = 10;
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina koniec pasa") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].x[0] = 2;
    tr[0].len[0] = 2;
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].x[0] = 4;
    tr[0].len[0] = 2;
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].x[0] = 0;
    tr[0].len[0] = 1;
    tr[0].pipi = 1;
    b = build(&n, "Org-02", 25u, 4u, 4u, 1u, 2u, tr);
    r = do_open(&mem, b, n, 1, 1, "56320", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina poczatek petli") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].len[0] = 2;
    b = build(&n, "Org-02", 1u, 4u, 4u, 1u, 10u, tr);
    r = do_open(&mem, b, n, 1, 1, "1000", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina poczatek petli") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].pipi = 0;
    tr[0].len[0] = 1;
    tr[1] = tr[0];
    tr[1].x[0] = 4;
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "miks wielu sciezek nie ma opisu") == 0);
    close_st(st);
    st = NULL;
    free(b);
    CHECK(mem.live == 0 && mem.bad == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 1;
    tr[0].key[0] = 45;
    tr[0].len[0] = 1;
    tr[0].vol[0] = 255;
    tr[0].pan[0] = 255;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "pan bez wartosci bezwzglednej") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].pan[0] = 6;
    tr[0].vol[0] = 0;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    pcm[0] = 4.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got == 0u && pcm[0] == 4.0f);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].vol[0] = 254;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    pcm[0] = 5.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got == 0u && pcm[0] == 5.0f);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 1;
    tr[0].key[0] = 255;
    tr[0].len[0] = 20;
    tr[0].x[0] = 0;
    tr[0].vol[0] = 200;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 4u, tr);
    r = do_open(&mem, b, n, 1, 1, "10", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && maktabasauti_org_desc.last_error(st) == NULL);
    pcm[0] = 6.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f);
    close_st(st);
    st = NULL;
    free(b);
    CHECK(mem.live == 0 && mem.bad == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    tr[0].n = 2;
    tr[0].pipi = 1;
    tr[0].x[0] = 0;
    tr[0].x[1] = 1;
    tr[0].key[0] = 45;
    tr[0].key[1] = 45;
    tr[0].len[0] = 1;
    tr[0].len[1] = 1;
    tr[0].vol[0] = 200;
    tr[0].vol[1] = 200;
    tr[0].pan[0] = 6;
    tr[0].pan[1] = 6;
    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 2u, tr);
    r = do_open(&mem, b, n, 1, 1, "440", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "ogon pi nachodzi na nastepna nute") == 0);
    pcm[0] = 7.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got == 0u && pcm[0] == 7.0f);
    close_st(st);
    st = NULL;
    free(b);

    b = build(&n, "Org-01", 25u, 4u, 4u, 0u, 2u, tr);
    r = do_open(&mem, b, n, 1, 1, "440", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].len[0] = 2;
    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 4u, tr);
    r = do_open(&mem, b, n, 1, 1, "440", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nakladajace sie nuty") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 3;
    tr[0].len[0] = 1;
    tr[0].x[1] = 1;
    tr[0].x[2] = 2;
    tr[0].key[1] = 255;
    tr[0].key[2] = 45;
    tr[0].len[1] = 1;
    tr[0].len[2] = 1;
    tr[0].vol[2] = 200;
    tr[0].pan[2] = 6;
    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 4u, tr);
    r = do_open(&mem, b, n, 1, 1, "440", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 2;
    tr[0].key[1] = 45;
    tr[0].x[1] = 1;
    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 1u, tr);
    r = do_open(&mem, b, n, 1, 1, "440", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina koniec pasa") == 0);
    close_st(st);
    st = NULL;
    free(b);
    CHECK(mem.live == 0 && mem.bad == 0);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, NULL, "zle", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && st == NULL && mem.live == 0);
    r = do_open_loop(&mem, b, n, 1, 1, "10", "zle", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_E_INVALID_ARGUMENT && st == NULL && mem.live == 0);
    r = do_open_loop(&mem, b, n, 1, 1, "10", "on", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    r = maktabasauti_org_desc.read(st, pcm, 8, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 8u && pcm[0] == 0.0f);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f);
    close_st(st);
    st = NULL;
    free(b);

    for (i = 0; i < 16u; i++) tr[i] = silence_tracks();
    b = build(&n, "Org-02", 100u, 4u, 4u, 4u, 8u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, "10", "off", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && maktabasauti_org_desc.last_error(st) == NULL);
    CHECK(info.total_frames == 8u);
    pcm[0] = 8.0f;
    pcm[6] = 8.0f;
    pcm[7] = 8.0f;
    r = maktabasauti_org_desc.read(st, pcm, 5, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 5u && pcm[0] == 0.0f && pcm[9] == 0.0f);
    pcm[6] = 8.0f;
    pcm[7] = 8.0f;
    r = maktabasauti_org_desc.read(st, pcm, 4, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 3u && pcm[0] == 0.0f && pcm[5] == 0.0f && pcm[6] == 8.0f && pcm[7] == 8.0f);
    pcm[0] = 9.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0u && pcm[0] == 9.0f);
    CHECK(maktabasauti_org_desc.seek(st, 8u, 0, &actual) == MAKTABASAUTI_OK && actual == 8u);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0u);
    actual = 3u;
    CHECK(maktabasauti_org_desc.seek(st, 9u, 0, &actual) == MAKTABASAUTI_E_OUT_OF_RANGE && actual == 3u);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0u);
    CHECK(maktabasauti_org_desc.reset(st) == MAKTABASAUTI_OK);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 1u && pcm[0] == 0.0f && pcm[1] == 0.0f);
    CHECK(maktabasauti_org_desc.get_info(st, &info) == MAKTABASAUTI_OK && info.total_frames == 8u);
    close_st(st);
    st = NULL;
    free(b);

    b = build(&n, "Org-02", 128u, 4u, 4u, 0u, 2u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, "125", "off", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == 32u);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 1;
    tr[0].key[0] = 255;
    tr[0].len[0] = 20;
    tr[0].x[0] = 0;
    tr[0].vol[0] = 200;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 4u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, "10", "off", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && maktabasauti_org_desc.last_error(st) == NULL && info.total_frames == 4u);
    r = maktabasauti_org_desc.read(st, pcm, 4, &got);
    CHECK(r == MAKTABASAUTI_OK && got == 4u && pcm[0] == 0.0f);
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_EOF && got == 0u);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].key[0] = 45;
    tr[0].len[0] = 1;
    tr[0].vol[0] = 200;
    tr[0].pan[0] = 6;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 8u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, "10", "off", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "skala glosnosci bajtu nie jest w opisie") == 0);
    pcm[0] = 4.0f;
    r = maktabasauti_org_desc.read(st, pcm, 1, &got);
    CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && got == 0u && pcm[0] == 4.0f);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].len[0] = 8;
    b = build(&n, "Org-02", 100u, 4u, 4u, 0u, 4u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, "10", "off", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "nuta przecina koniec pasa") == 0);
    close_st(st);
    st = NULL;
    free(b);

    tr[0].n = 2;
    tr[0].pipi = 1;
    tr[0].len[0] = 1;
    tr[0].len[1] = 1;
    tr[0].x[0] = 0;
    tr[0].x[1] = 1;
    tr[0].key[0] = 45;
    tr[0].key[1] = 45;
    tr[0].vol[0] = 200;
    tr[0].vol[1] = 200;
    tr[0].pan[0] = 6;
    tr[0].pan[1] = 6;
    b = build(&n, "Org-02", 25u, 4u, 4u, 0u, 2u, tr);
    r = do_open_loop(&mem, b, n, 1, 1, "440", "off", &st, &info, &h);
    CHECK(r == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(strcmp(maktabasauti_org_desc.last_error(st), "ogon pi nachodzi na nastepna nute") == 0);
    close_st(st);
    st = NULL;
    free(b);
    CHECK(mem.live == 0 && mem.bad == 0);

    puts("ok");
    return 0;
}
