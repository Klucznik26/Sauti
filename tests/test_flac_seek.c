/* FLAC seeking by bisection (maktabasauti_flac.c): every target gives the samples of a linear decode, and the input read for one seek does not grow with the length of the file.
 * tests/data/flac_seek.flac: 75 s of a synthetic tone with noise and a silent part (constant frames are short, so bytes and samples are far from proportional); the other files are changed
 * copies made here: a variable block size strategy, a stream whose numbers start later (cut out of a longer one), damage, an input that blocks. */
#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/modern/flac/frame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_flac_desc;
static int g_failures;
#define CHECK(c) do { if (!(c)) { g_failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef struct { const uint8_t *p; size_t n, pos, taken; long live, calls, block_at; } Mem;
static void *H_alloc(void *u, size_t n) { ((Mem *)u)->live++; return malloc(n ? n : 1); }
static void H_free(void *u, void *p) { ((Mem *)u)->live--; free(p); }
static int64_t H_read(void *u, maktabasauti_reader_t *r, void *b, size_t n) {
    Mem *m = u; (void)r;
    if (++m->calls == m->block_at) return MAKTABASAUTI_E_WOULD_BLOCK;
    if (n > m->n - m->pos) n = m->n - m->pos;
    memcpy(b, m->p + m->pos, n); m->pos += n; m->taken += n; return (int64_t)n;
}
static int64_t H_peek(void *u, maktabasauti_reader_t *r, void *b, size_t n) { Mem *m = u; (void)r; if (n > m->n - m->pos) n = m->n - m->pos; memcpy(b, m->p + m->pos, n); return (int64_t)n; }
static int64_t H_seek(void *u, maktabasauti_reader_t *r, int64_t o, int w) { Mem *m = u; (void)r; if (w || o < 0 || (size_t)o > m->n) return MAKTABASAUTI_E_OUT_OF_RANGE; m->pos = (size_t)o; return o; }
static int64_t H_size(void *u, maktabasauti_reader_t *r) { (void)r; return (int64_t)((Mem *)u)->n; }
static uint32_t H_flags(void *u, maktabasauti_reader_t *r) { (void)u; (void)r; return MAKTABASAUTI_INPUT_SEEKABLE | MAKTABASAUTI_INPUT_SIZE_KNOWN; }

static uint32_t g_rng = 2463534242u;
static uint32_t rnd(void) { g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5; return g_rng; }

typedef struct { Mem m; maktabasauti_host_t h; maktabasauti_stream_info_t info; void *st; float *all; size_t total; } Dec;
static int start(Dec *d, const uint8_t *p, size_t n) {
    size_t got = 0;
    memset(d, 0, sizeof *d); d->m.p = p; d->m.n = n;
    d->h.user = &d->m; d->h.alloc = H_alloc; d->h.free = H_free; d->h.read = H_read; d->h.peek = H_peek; d->h.seek = H_seek; d->h.size = H_size; d->h.input_flags = H_flags;
    if (maktabasauti_flac_desc.open(&maktabasauti_flac_desc, &d->h, NULL, &d->info, &d->st) != MAKTABASAUTI_OK) return 0;
    d->all = calloc((size_t)d->info.total_frames + 1u, sizeof(float));
    while (d->total < d->info.total_frames && maktabasauti_flac_desc.read(d->st, d->all + d->total, 4096, &got) == MAKTABASAUTI_OK && got) d->total += got;
    return 1;
}
static void stop(Dec *d) { if (d->st) maktabasauti_flac_desc.close(d->st); free(d->all); CHECK(d->m.live == 0); }
static size_t check_at(Dec *d, uint64_t at) {          /* returns the bytes the seek read */
    static float out[3000]; uint64_t actual = 0; size_t got = 0, have = 0, want = d->total - (size_t)at, used;
    const size_t before = d->m.taken;
    CHECK(maktabasauti_flac_desc.seek(d->st, at, 0, &actual) == MAKTABASAUTI_OK && actual == at);
    used = d->m.taken - before;
    if (want > 3000u) want = 3000u;
    while (have < want && maktabasauti_flac_desc.read(d->st, out + have, want - have, &got) == MAKTABASAUTI_OK && got) have += got;
    CHECK(have == want && !memcmp(out, d->all + at, want * sizeof(float)));
    return used;
}
static void put_crc(uint8_t *f, size_t header, size_t bytes) {
    f[header] = (uint8_t)sauti_flac_crc(f, header, 8, 7);
    const unsigned c = sauti_flac_crc(f, bytes - 2u, 16, 0x8005); f[bytes - 2u] = (uint8_t)(c >> 8); f[bytes - 1u] = (uint8_t)c;
}
static size_t number_bytes(uint8_t *o, uint64_t v) {
    if (v < 0x80u) { o[0] = (uint8_t)v; return 1; }
    if (v < 0x800u) { o[0] = (uint8_t)(0xc0u | v >> 6); o[1] = (uint8_t)(0x80u | (v & 63u)); return 2; }
    if (v < 0x10000u) { o[0] = (uint8_t)(0xe0u | v >> 12); o[1] = (uint8_t)(0x80u | (v >> 6 & 63u)); o[2] = (uint8_t)(0x80u | (v & 63u)); return 3; }
    o[0] = (uint8_t)(0xf0u | v >> 18); o[1] = (uint8_t)(0x80u | (v >> 12 & 63u)); o[2] = (uint8_t)(0x80u | (v >> 6 & 63u)); o[3] = (uint8_t)(0x80u | (v & 63u)); return 4;
}
/* the same audio with other frame numbers: `variable` writes sample numbers, `shift` adds frames to the numbers of a fixed-size stream */
static uint8_t *renumber(const uint8_t *p, size_t n, size_t first, const SautiFlacFormat *fmt, int variable, unsigned shift, size_t *out_n) {
    uint8_t *o = malloc(n + 4u * (n / 20u)); int64_t *pcm = malloc(fmt->max_block * sizeof *pcm); size_t at = first, w = first; uint64_t sample = 0;
    memcpy(o, p, first);
    while (at < n) {
        SautiFlacFrame f; uint8_t *q = o + w; size_t k = 1, extra, head, old;
        if (sauti_flac_frame(p + at, n - at, fmt, pcm, &f)) break;
        if (p[at + 4u] & 0x80u) for (k = 2; p[at + 4u] & 0x80u >> k; k++) { }
        extra = (p[at + 2u] >> 4 == 6 ? 1u : p[at + 2u] >> 4 == 7 ? 2u : 0u) + ((p[at + 2u] & 15u) == 12u ? 1u : (p[at + 2u] & 15u) > 12u ? 2u : 0u);
        old = 4u + k + extra;
        memcpy(q, p + at, 4); if (variable) q[1] |= 1u;
        head = 4u + number_bytes(q + 4, variable ? sample : f.number + shift);
        memcpy(q + head, p + at + 4u + k, extra); head += extra;
        memcpy(q + head + 1u, p + at + old + 1u, f.bytes - old - 1u);
        put_crc(q, head, f.bytes - old + head);
        w += f.bytes - old + head; at += f.bytes; sample += f.count;
    }
    CHECK(at == n); free(pcm); *out_n = w; return o;
}

int main(void) {
    FILE *f = fopen("tests/data/flac_seek.flac", "rb"); uint8_t *p, *q; size_t n, qn, first = 4, most = 0, sum = 0; Dec d; SautiFlacFormat fmt = { 8000, 1, 16, 0, 0 };
    if (!f) { puts("FAIL: no fixture"); return 1; }
    fseek(f, 0, SEEK_END); n = (size_t)ftell(f); rewind(f); p = malloc(n); CHECK(fread(p, 1, n, f) == n); fclose(f);
    for (int last = 0; !last;) { last = p[first] >> 7; first += 4u + ((size_t)p[first + 1u] << 16 | (size_t)p[first + 2u] << 8 | p[first + 3u]); }
    fmt.max_block = p[10] * 256u + p[11];
    CHECK(start(&d, p, n) && d.total == 600000u); fmt.total = d.total;
    for (unsigned i = 0; i < 400; i++) {                                           /* random targets, frame borders and both ends */
        const uint64_t at = i == 0 ? 0 : i == 1 ? d.total : i == 2 ? d.total - 1u : i % 4u ? rnd() % (d.total + 1u) : rnd() % (d.total / fmt.max_block) * (uint64_t)fmt.max_block + i % 3u;
        const size_t used = check_at(&d, at); if (used > most) most = used; sum += used;
    }
    (void)check_at(&d, d.total - 3000u);                                            /* to the end after a seek: EOF, the MD5 of a part says nothing */
    { float x; size_t got = 0; CHECK(maktabasauti_flac_desc.read(d.st, &x, 1, &got) == MAKTABASAUTI_EOF && !got); }
    printf("file %zu bytes, one seek reads at most %zu, on average %zu\n", n, most, sum / 400u);
    CHECK(most < n / 4u && sum / 400u < n / 5u);
    stop(&d);
    for (int kind = 0; kind < 2; kind++) {                                           /* sample numbers in the frames; frame numbers that do not start at 0 (then from the beginning, still exact) */
        q = renumber(p, n, first, &fmt, kind == 0, kind ? 20u : 0u, &qn);
        CHECK(start(&d, q, qn) && d.total == 600000u);
        for (unsigned i = 0; i < 60; i++) { const uint64_t at = rnd() % (d.total + 1u); const size_t used = check_at(&d, at); if (!kind) CHECK(used < qn / 4u); }
        stop(&d); free(q);
    }
    for (unsigned i = 0; i < 120; i++) {                                           /* damage: a clean error or the right samples, never others */
        uint8_t *c = malloc(n); uint64_t at, actual; size_t got = 0; float x[64]; Dec e; maktabasauti_result_t r;
        memcpy(c, p, n); for (unsigned k = 0; k < 6; k++) c[first + rnd() % (n - first)] ^= (uint8_t)(1u << rnd() % 8u);
        CHECK(start(&d, p, n) && start(&e, c, n)); at = rnd() % (d.total - 64u);
        r = maktabasauti_flac_desc.seek(e.st, at, 0, &actual);
        if (r == MAKTABASAUTI_OK) { r = maktabasauti_flac_desc.read(e.st, x, 64, &got); CHECK(!memcmp(x, d.all + at, got * sizeof(float))); }
        stop(&e); stop(&d); free(c);
    }
    for (long k = 1; k < 40; k++) {                                                  /* the input blocks at the k-th read: the same seek, repeated, is exact */
        uint64_t actual; maktabasauti_result_t r;
        CHECK(start(&d, p, n)); d.m.calls = 0; d.m.block_at = k;
        r = maktabasauti_flac_desc.seek(d.st, 500001u, 0, &actual);
        CHECK(r == MAKTABASAUTI_OK || r == MAKTABASAUTI_E_WOULD_BLOCK);
        if (k <= 3) {                                                              /* blocked while probing: the decoder stands at the start, not inside a probe */
            float x[64]; size_t got = 0;
            CHECK(r == MAKTABASAUTI_E_WOULD_BLOCK && maktabasauti_flac_desc.read(d.st, x, 64, &got) == MAKTABASAUTI_OK && got == 64u && !memcmp(x, d.all, sizeof x));
        }
        d.m.block_at = 0; (void)check_at(&d, 500001u); stop(&d);
    }
    free(p);
    printf("test_flac_seek: %s\n", g_failures ? "FAIL" : "ok"); return g_failures != 0;
}
