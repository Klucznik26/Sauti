/* MaktabaSauti: ALAC w MP4 / M4A (modul maktabasauti_alac, src/decoders/modern/maktabasauti_alac.c).
 *   1. pliki z kodera FFmpeg `alac` z syntetycznych sygnalow (tests/data/alac/, tests/data/make_alac_fixtures.py): mono do 7.1, 16 i 24 bit, poziomy kompresji, rzedy predykcji 1 i 30, serie zer
 *      (cisza), wartosci skrajne, pakiety verbatim, niepelny ostatni pakiet, 1 ramka; wzorzec = dekoder FFmpeg, probki musza byc IDENTYCZNE (rozpoznanie przez rejestr, bez nazwy kodeka);
 *   2. odczyty po 1 / 7 / 4097 / 100000 ramek, seek dokladny (takze na granicach pakietow, do konca, poza koniec), reset;
 *   3. wejscie nieprzewijalne: czyste E_NOT_SEEKABLE (nic nie zuzyte, bez wyciekow);
 *   4. uszkodzone dane (losowe bajty w calym pliku, takze w moov): zadnych awarii pod ASan / UBSan, bez wyciekow, ograniczona pamiec.
 * Test czyta pliki wzgledem katalogu repozytorium. */
#define _POSIX_C_SOURCE 200809L
#include "maktabasauti/maktabasauti.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s -- ", __FILE__, __LINE__, #c); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); g_failures++; } } while (0)

typedef struct { size_t live, peak; long bad; } Mem;
typedef struct { size_t n; size_t pad[3]; } Hdr;
static void *MAKTABASAUTI_CALL h_alloc(void *u, size_t n) { Mem *m = (Mem *)u; Hdr *h = (Hdr *)malloc(sizeof(Hdr) + n); if (!h) return NULL; h->n = n; m->live += n; if (m->live > m->peak) m->peak = m->live; return h + 1; }
static void MAKTABASAUTI_CALL h_free(void *u, void *p) { Mem *m = (Mem *)u; Hdr *h; if (!p) { m->bad++; return; } h = (Hdr *)p - 1; m->live -= h->n; free(h); }

typedef struct { const uint8_t *data; size_t n, pos, max_chunk; int seekable, size_known, closed; } Src;
static int64_t MAKTABASAUTI_CALL s_read(void *u, void *buf, size_t size) {
    Src *s = (Src *)u; size_t give = s->n - s->pos;
    if (s->max_chunk && size > s->max_chunk) size = s->max_chunk;
    if (give > size) give = size;
    if (give) memcpy(buf, s->data + s->pos, give);
    s->pos += give;
    return (int64_t)give;
}
static int64_t MAKTABASAUTI_CALL s_seek(void *u, int64_t off, int wh) {
    Src *s = (Src *)u; const int64_t base = wh == 0 ? 0 : wh == 1 ? (int64_t)s->pos : (int64_t)s->n;
    if (base + off < 0 || (uint64_t)(base + off) > (uint64_t)s->n) return MAKTABASAUTI_E_OUT_OF_RANGE;
    s->pos = (size_t)(base + off); return base + off;
}
static int64_t MAKTABASAUTI_CALL s_size(void *u) { return (int64_t)((Src *)u)->n; }
static void MAKTABASAUTI_CALL s_close(void *u) { ((Src *)u)->closed++; }
static maktabasauti_result_t open_src(Src *s, Mem *m, maktabasauti_decoder_t **d) {
    maktabasauti_allocator_t a; maktabasauti_open_params_t p;
    memset(&a, 0, sizeof a); a.struct_size = sizeof a; a.user = m; a.alloc = h_alloc; a.free = h_free;
    memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION; p.allocator = &a;
    p.io.struct_size = sizeof p.io; p.io.user = s; p.io.read = s_read; p.io.close = s_close; p.io.seek = s->seekable ? s_seek : NULL; p.io.size = s->size_known ? s_size : NULL;
    return maktabasauti_decoder_open(&p, d);
}
static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); uint8_t *b; long sz;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    b = (uint8_t *)malloc((size_t)sz + 1u);
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f); *n = (size_t)sz; return b;
}
static uint32_t rng = 0x2611u;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

typedef struct { const char *name; unsigned ch, bits, rate; } Fx;
/* czyta wszystko porcjami po `chunk` ramek; zwraca ostatni wynik (EOF albo blad) */
static maktabasauti_result_t drain(maktabasauti_decoder_t *d, float *out, size_t cap_frames, unsigned ch, size_t chunk, size_t *got) {
    maktabasauti_result_t r; size_t cnt = 0;
    for (;;) {
        size_t g = 0, want = chunk; if (cnt + want > cap_frames) want = cap_frames - cnt;
        r = maktabasauti_decoder_read(d, out + cnt * ch, want, MAKTABASAUTI_FORMAT_F32, &g);
        cnt += g;
        if (r != MAKTABASAUTI_OK || cnt >= cap_frames) break;
    }
    *got = cnt; return r;
}
static void check_fixture(const Fx *x) {
    static const size_t chunks[] = { 5000, 1, 7, 4097, 100000 };
    char pa[128], pr[128]; size_t fn, rn, k, nref; uint8_t *file, *rb; int32_t *ref; float *out; float scale;
    const int full = strchr(x->name, '.') != NULL;                                             /* "nazwa.caf": ten sam material w innym kontenerze, wspolny wzorzec nazwa.ref */
    snprintf(pa, sizeof pa, full ? "tests/data/alac/%s" : "tests/data/alac/%s.m4a", x->name); snprintf(pr, sizeof pr, "tests/data/alac/%.*s.ref", (int)strcspn(x->name, "."), x->name);
    file = slurp(pa, &fn); rb = slurp(pr, &rn);
    CHECK(file && rb && rn % 4u == 0, "%s: fixture missing (run from the repository root)", x->name);
    if (!file || !rb || rn % 4u) { free(file); free(rb); return; }
    nref = rn / 4u; ref = (int32_t *)malloc(rn); memcpy(ref, rb, rn); free(rb);
    out = (float *)malloc((nref + 64u) * sizeof(float)); scale = 1.0f / (float)(1u << (x->bits - 1u));
    for (k = 0; k < sizeof chunks / sizeof chunks[0]; k++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; size_t got = 0, i; maktabasauti_result_t r;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file; s.n = fn; s.seekable = 1; s.size_known = 1;
        if (chunks[k] == 7u) s.max_chunk = 3u;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_OK, "%s: open (%d)", x->name, (int)r);
        if (r != MAKTABASAUTI_OK) continue;
        memset(&info, 0, sizeof info); info.struct_size = sizeof info; maktabasauti_decoder_get_info(d, &info);
        { static const uint32_t masks[8] = { 4u, 3u, 7u, 0x107u, 0x37u, 0x3fu, 0x13fu, 0xffu };
          CHECK(info.channel_mask == masks[x->ch - 1u] && !strcmp(info.container_name, strstr(x->name, ".caf") ? "caf" : "mp4"), "%s: mask %#x, container %s", x->name, (unsigned)info.channel_mask, info.container_name); }
        CHECK(info.channels == x->ch && info.sample_rate == x->rate && info.bits_per_sample == x->bits && info.total_frames == nref / x->ch && strcmp(info.codec_name, "alac") == 0,
              "%s: info %u ch %u Hz %u bit %llu frames codec %s", x->name, info.channels, info.sample_rate, info.bits_per_sample, (unsigned long long)info.total_frames, info.codec_name);
        r = drain(d, out, nref / x->ch + 16u, x->ch, chunks[k], &got);
        CHECK(r == MAKTABASAUTI_EOF && got == nref / x->ch, "%s chunk %zu: end %d, %zu frames vs %zu", x->name, chunks[k], (int)r, got, nref / x->ch);
        for (i = 0; i < got * x->ch && i < nref; i++) if (out[i] != (float)ref[i] * scale) { CHECK(0, "%s chunk %zu: sample %zu is %.9g, expected %.9g", x->name, chunks[k], i, (double)out[i], (double)((float)ref[i] * scale)); break; }
        if (k == 0) {                                                                       /* seek dokladny: losowe pozycje, granice pakietow, koniec, poza koniec, reset */
            static const uint64_t fixed[] = { 0, 1, 4095, 4096, 4097, 8191, 8192 }; unsigned q; uint64_t total = nref / x->ch, act = 0;
            for (q = 0; q < 12u + sizeof fixed / sizeof fixed[0]; q++) {
                const uint64_t t = q < sizeof fixed / sizeof fixed[0] ? fixed[q] : (rnd() % (total + 1u)); size_t want = 300, g2 = 0;
                if (t > total) continue;
                r = maktabasauti_decoder_seek(d, t, MAKTABASAUTI_SEEK_EXACT, &act);
                CHECK(r == MAKTABASAUTI_OK && act == t, "%s: seek %llu (%d)", x->name, (unsigned long long)t, (int)r);
                if (r != MAKTABASAUTI_OK) break;
                if (want > total - t) want = (size_t)(total - t);
                if (!want) { r = maktabasauti_decoder_read(d, out, 10, MAKTABASAUTI_FORMAT_F32, &g2); CHECK(r == MAKTABASAUTI_EOF && g2 == 0, "%s: read at the end (%d)", x->name, (int)r); continue; }
                r = maktabasauti_decoder_read(d, out, want, MAKTABASAUTI_FORMAT_F32, &g2);
                CHECK(r == MAKTABASAUTI_OK && g2 >= 1, "%s: read after seek %llu (%d)", x->name, (unsigned long long)t, (int)r);
                for (i = 0; i < g2 * x->ch; i++) if (out[i] != (float)ref[(size_t)t * x->ch + i] * scale) { CHECK(0, "%s: PCM after seek %llu differs at %zu", x->name, (unsigned long long)t, i); break; }
            }
            CHECK(maktabasauti_decoder_seek(d, total + 1u, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_OUT_OF_RANGE, "%s: seek past the end", x->name);
            CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_OK, "%s: reset", x->name);
            r = drain(d, out, nref / x->ch + 16u, x->ch, 5000, &got);
            CHECK(r == MAKTABASAUTI_EOF && got == nref / x->ch && out[0] == (float)ref[0] * scale, "%s: decode after reset", x->name);
        }
        maktabasauti_decoder_close(d);
        CHECK(m.live == 0 && s.closed == 1, "%s: leak %zu, close %d", x->name, m.live, s.closed);
    }
    {                                                                                       /* wejscie nieprzewijalne: czysty blad, nic nie zuzyte */
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file; s.n = fn; s.seekable = 0; s.size_known = 0;
        r = open_src(&s, &m, &d);
        CHECK(r != MAKTABASAUTI_OK && !d && s.closed == 0 && m.live == 0, "%s non-seekable: must fail cleanly (%d)", x->name, (int)r);
    }
    free(out); free(ref); free(file);
}
/* uszkodzone dane: dowolny wynik poza awaria; pamiec ograniczona, brak wyciekow */
static void check_fuzz(const char *name, unsigned iters) {
    char pa[128]; size_t fn, it; uint8_t *file, *w; float *out = (float *)malloc(20000u * 8u * sizeof(float));
    snprintf(pa, sizeof pa, strchr(name, '.') ? "tests/data/alac/%s" : "tests/data/alac/%s.m4a", name);
    file = slurp(pa, &fn);
    CHECK(file != NULL, "%s: missing", name);
    if (!file) { free(out); return; }
    w = (uint8_t *)malloc(fn);
    for (it = 0; it < iters; it++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; size_t nmut = 1u + rnd() % 6u, q, got = 0, cut = fn; maktabasauti_result_t r;
        memcpy(w, file, fn);
        for (q = 0; q < nmut; q++) {
            const size_t pos = (rnd() & 1u) ? (size_t)(rnd() % fn) : (size_t)(fn - 1u - rnd() % (fn < 400u ? fn : 400u));        /* cala plik, czesto koniec (moov) */
            w[pos] = (uint8_t)(rnd() & 1u ? rnd() : w[pos] ^ (1u << (rnd() & 7u)));
        }
        if (it % 7u == 0) cut = (size_t)(rnd() % fn);
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = w; s.n = cut; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) {
            r = drain(d, out, 20000u, 1u, 4096, &got);          /* kanaly nieznane po zepsuciu: bufor na 8 kanalow, odczyt w jednostkach ramek*/
            (void)r; (void)maktabasauti_decoder_flush(d);
            { uint64_t act; (void)maktabasauti_decoder_seek(d, rnd() % 20000u, MAKTABASAUTI_SEEK_EXACT, &act); }
            (void)maktabasauti_decoder_read(d, out, 500, MAKTABASAUTI_FORMAT_F32, &got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0 && m.bad == 0, "%s fuzz %zu: leak %zu bad %ld", name, it, m.live, m.bad);
        CHECK(m.peak < (size_t)96u << 20, "%s fuzz %zu: peak memory %zu", name, it, m.peak);
    }
    free(w); free(file); free(out);
}
/* --- warianty skladane w pamieci: lista edycji, CAF z nowym cookie, tabela przed danymi, ramki wstepne --- */
static void p32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void p64(uint8_t *p, uint64_t v) { p32(p, (uint32_t)(v >> 32)); p32(p + 4, (uint32_t)v); }
static uint32_t g32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static size_t find4(const uint8_t *b, size_t n, const char *t) { size_t i; for (i = 0; i + 4u <= n; i++) if (!memcmp(b + i, t, 4)) return i; return (size_t)-1; }
/* plik w pamieci musi dac dokladnie ref[from .. from + len); want != OK = oczekiwany blad otwarcia */
static void expect(const char *what, const uint8_t *f, size_t n, int size_known, maktabasauti_result_t want, const int32_t *ref, unsigned ch, float scale, size_t from, size_t len) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; float *out = (float *)malloc((len + 64u) * ch * sizeof *out); size_t got = 0, i, pass; maktabasauti_result_t r; uint64_t act = 0;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f; s.n = n; s.seekable = 1; s.size_known = size_known;
    r = open_src(&s, &m, &d);
    CHECK(r == want, "%s: open %d, expected %d", what, (int)r, (int)want);
    if (r == MAKTABASAUTI_OK) {
        memset(&info, 0, sizeof info); info.struct_size = sizeof info; maktabasauti_decoder_get_info(d, &info);
        CHECK(info.total_frames == len, "%s: %llu frames, expected %zu", what, (unsigned long long)info.total_frames, len);
        for (pass = 0; pass < 2u; pass++) {
            r = drain(d, out, len + 32u, ch, 777, &got);
            CHECK(r == MAKTABASAUTI_EOF && got == len, "%s: end %d after %zu frames, expected %zu", what, (int)r, got, len);
            for (i = 0; i < got * ch && i < len * ch; i++) if (out[i] != (float)ref[from * ch + i] * scale) { CHECK(0, "%s: sample %zu differs", what, i); break; }
            CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_OK, "%s: reset", what);
        }
        CHECK(maktabasauti_decoder_seek(d, len / 2u, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_OK, "%s: seek", what);
        r = drain(d, out, len + 32u, ch, 777, &got);
        CHECK(r == MAKTABASAUTI_EOF && got == len - len / 2u && out[0] == (float)ref[(from + len / 2u) * ch] * scale, "%s: %zu frames after seek", what, got);
        CHECK(maktabasauti_decoder_seek(d, len + 1u, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_OUT_OF_RANGE, "%s: seek past the end", what);
        maktabasauti_decoder_close(d);
    }
    CHECK(m.live == 0 && m.bad == 0, "%s: leak %zu", what, m.live);
    free(out);
}
static void check_edits(void) {
    size_t fn, rn, e, mv; uint8_t *f = slurp("tests/data/alac/silence.m4a", &fn), *rb = slurp("tests/data/alac/silence.ref", &rn), *w; int32_t *ref; uint32_t scale_mv; size_t total;
    CHECK(f && rb, "silence fixture missing");
    if (!f || !rb) { free(f); free(rb); return; }
    ref = (int32_t *)malloc(rn); memcpy(ref, rb, rn); total = rn / 8u; w = (uint8_t *)malloc(fn);
    e = find4(f, fn, "elst"); mv = find4(f, fn, "mvhd");
    CHECK(e != (size_t)-1 && mv != (size_t)-1 && g32(f + e + 8) == 1u && f[e + 4] == 0, "silence.m4a must carry a one-entry edit list");
    if (e != (size_t)-1 && mv != (size_t)-1) {
        scale_mv = g32(f + mv + 16);
#define EDIT(dur, start) (memcpy(w, f, fn), p32(w + e + 12, (dur)), p32(w + e + 16, (uint32_t)(start)), (void)0)
        EDIT(g32(f + e + 12), 1000); expect("edit: start 1000", w, fn, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 1000, total - 1000u);
        EDIT(0, 5000); expect("edit: start in packet 2, unknown length", w, fn, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 5000, total - 5000u);
        EDIT(scale_mv / 10u, 441); expect("edit: 0.1 s", w, fn, 0, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 441, 4410);
        EDIT((uint32_t)((uint64_t)total * scale_mv / 44100u), 0); expect("edit: rounded length keeps every sample", w, fn, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, total);
        EDIT(scale_mv / 10u, -1); expect("edit: only an empty edit", w, fn, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, total);
        EDIT(scale_mv / 10u, total); expect("edit: start past the end", w, fn, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, total);
    }
    {   static const char *const parents[] = { "moov", "trak", "edts", "elst" }; const size_t mo = find4(f, fn, "moov"), tr = find4(f, fn, "trak"), md = find4(f, fn, "mdat"); unsigned k; uint8_t *v = (uint8_t *)malloc(fn + 12u);
        CHECK(md < mo && mo < tr && tr < e, "silence.m4a: moov must follow the samples");            /* wtedy wstawienie wpisu nie zmienia pozycji pakietow */
        memcpy(v, f, e + 12u); memcpy(v + e + 24u, f + e + 12u, fn - e - 12u);
        for (k = 0; k < 4u; k++) { const size_t at = find4(v, fn, parents[k]) - 4u; p32(v + at, g32(v + at) + 12u); }
        p32(v + e + 8, 2); p32(v + e + 12, 500); p32(v + e + 16, UINT32_MAX); p32(v + e + 20, 0x10000u); p32(v + e + 28, 1000);
        expect("edit: an empty edit before the media", v, fn + 12u, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 1000, total - 1000u);
        p32(v + e + 16, 2000); expect("edit: two fragments are ignored", v, fn + 12u, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, total);
        free(v);
    }
    free(w); free(ref); free(rb); free(f);
}
static void check_caf(void) {
    size_t fn, rn, pos = 8, n = 0, desc = 0, kuki = 0, pakt = 0, data = 0, total, pn = 0, dn = 0, k, pv; uint8_t *f = slurp("tests/data/alac/silence.caf", &fn), *rb = slurp("tests/data/alac/silence.ref", &rn), *w; int32_t *ref;
    CHECK(f && rb, "silence.caf missing");
    if (!f || !rb) { free(f); free(rb); return; }
    ref = (int32_t *)malloc(rn); memcpy(ref, rb, rn); total = rn / 8u; w = (uint8_t *)malloc(fn + 64u);
    while (pos + 12u <= fn) {
        const size_t z = g32(f + pos + 8);
        if (!memcmp(f + pos, "desc", 4)) desc = pos; else if (!memcmp(f + pos, "kuki", 4)) kuki = pos; else if (!memcmp(f + pos, "pakt", 4)) { pakt = pos; pn = z; } else if (!memcmp(f + pos, "data", 4)) { data = pos; dn = z; }
        pos += 12u + z;
    }
    CHECK(desc == 8u && kuki && data && pakt > data, "silence.caf: unexpected chunk order");
    if (desc == 8u && kuki && data && pakt > data) {
        memcpy(w, f, 8 + 44); n = 52;                                                           /* naglowek i desc, potem samo cookie 24 B, tabela, dane do konca pliku */
        memcpy(w + n, "kuki", 4); p64(w + n + 4, 24); memcpy(w + n + 12, f + kuki + 12 + 24, 24); n += 36;
        pv = n; memcpy(w + n, f + pakt, 12u + pn); n += 12u + pn; k = n;
        memcpy(w + n, f + data, 12u + dn); p64(w + n + 4, UINT64_MAX); n += 12u + dn;
        expect("caf: bare cookie, table first, open data", w, n, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, total);
        expect("caf: the same without a known size", w, n, 0, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, total);
        p64(w + pv + 20, total - 700u); p32(w + pv + 28, 500);
        expect("caf: priming 500, 200 frames dropped at the end", w, n, 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 500, total - 700u);
        p64(w + k + 4, dn - 1u); p64(w + pv + 20, total); p32(w + pv + 28, 0);
        expect("caf: packets past the data chunk", w, n - 1u, 1, MAKTABASAUTI_E_CORRUPT_DATA, ref, 2, 1.0f, 0, 0);
        memcpy(w, f, fn); p64(w + pakt + 20, (uint64_t)1 << 40); expect("caf: more valid frames than packets hold", w, fn, 1, MAKTABASAUTI_E_CORRUPT_DATA, ref, 2, 1.0f, 0, 0);
        memcpy(w, f, fn); p32(w + 8 + 32, 1024); expect("caf: desc disagrees with the cookie", w, fn, 1, MAKTABASAUTI_E_UNSUPPORTED_FEATURE, ref, 2, 1.0f, 0, 0);
        expect("caf: cut before the packet table", f, pakt - 5u, 1, MAKTABASAUTI_E_TRUNCATED, ref, 2, 1.0f, 0, 0);
    }
    free(w); free(ref); free(rb); free(f);
}
/* pierwszy fragment bez wlasnych wartosci domyslnych: dlugosc i rozmiar pakietu musza przyjsc z trex */
static void check_trex(void) {
    size_t fn, rn, tf, tx, md; uint8_t *f = slurp("tests/data/alac/silence.frag.m4a", &fn), *rb = slurp("tests/data/alac/silence.ref", &rn); int32_t *ref; uint32_t fl;
    CHECK(f && rb, "silence.frag.m4a missing");
    if (!f || !rb) { free(f); free(rb); return; }
    ref = (int32_t *)malloc(rn); memcpy(ref, rb, rn); tf = find4(f, fn, "tfhd"); tx = find4(f, fn, "trex"); md = find4(f, fn, "mdat"); fl = g32(f + tf + 4);
    CHECK((fl & 0x3bu) == 0x38u && f[find4(f, fn, "trun") + 6] == 0, "silence.frag.m4a: unexpected tfhd flags %#x", (unsigned)fl);
    p32(f + tx + 16, g32(f + tf + 12)); p32(f + tx + 20, g32(f + tf + 16)); p32(f + tf + 4, fl & ~0x38u);
    expect("fragment: defaults from trex", f, md - 4u + g32(f + md - 4u), 1, MAKTABASAUTI_OK, ref, 2, 1.0f / 32768.0f, 0, 4096);
    free(ref); free(rb); free(f);
}
int main(void) {
    static const Fx fx[] = {
        { "m16", 1, 16, 44100 }, { "s16_noise", 2, 16, 44100 }, { "s24", 2, 24, 48000 }, { "c3", 3, 16, 44100 }, { "c5", 5, 16, 44100 }, { "c6", 6, 16, 48000 }, { "c7", 7, 16, 48000 },
        { "c8", 8, 16, 48000 }, { "c6_24", 6, 24, 48000 }, { "silence", 2, 16, 44100 }, { "extreme", 2, 16, 44100 }, { "tiny24", 2, 24, 48000 }, { "verbatim", 2, 16, 44100 },
        { "ord1", 2, 16, 44100 }, { "ord30", 2, 24, 44100 }, { "one", 2, 16, 44100 }, { "r8k", 1, 16, 8000 }, { "s24_silence", 1, 24, 96000 },
        { "wide20_1_0", 1, 20, 44100 }, { "wide20_1_8", 1, 20, 44100 }, { "wide20_2_0", 2, 20, 44100 }, { "wide20_2_8", 2, 20, 44100 },
        { "wide32_1_0", 1, 32, 44100 }, { "wide32_1_16", 1, 32, 44100 }, { "wide32_2_0", 2, 32, 44100 }, { "wide32_2_16", 2, 32, 44100 },
        { "s16_noise.caf", 2, 16, 44100 }, { "c6_24.caf", 6, 24, 48000 }, { "silence.caf", 2, 16, 44100 }, { "silence.frag.m4a", 2, 16, 44100 }, { "s24.frag.m4a", 2, 24, 48000 }, { "m16.frag.m4a", 1, 16, 44100 },
    };
    size_t k;
    for (k = 0; k < sizeof fx / sizeof fx[0]; k++) check_fixture(&fx[k]);
    check_fuzz("one", 400); check_fuzz("m16", 300); check_fuzz("silence", 300); check_fuzz("c6", 300);
    check_fuzz("s16_noise.caf", 400); check_fuzz("silence.caf", 400); check_fuzz("silence.frag.m4a", 400); check_fuzz("s24.frag.m4a", 400);
    check_edits(); check_caf(); check_trex();
    if (g_failures) { fprintf(stderr, "ALAC: %d FAILURES\n", g_failures); return 1; }
    printf("ALAC: PASS (%zu files matching reference PCM)\n", sizeof fx / sizeof fx[0]);
    return 0;
}
