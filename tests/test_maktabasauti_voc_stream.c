/* MaktabaSauti: STRUMIENIOWY dekoder VOC (modul maktabasauti_voc, src/decoders/retro/pc/maktabasauti_voc.c).
 *
 * Wzorzec PCM to dawny adapter z calym buforem (sauti_decoder_voc_ops) na tych samych bajtach.  Pliki sa generowane (bloki 1/2/3/4/5/8/9: 8 bit mono, stereo przez blok 8, 8/16 bit przez blok 9, cisza,
 * znaczniki, z blokiem konca i bez), wiec test nie zalezy od plikow uzytkownika.  Wlasnosci:
 *   1. PCM bit w bit jak wzorzec: wejscie przewijalne (dlugosc znana, indeks czesci) i nieprzewijalne (tryb strumieniowy, dlugosc nieznana), odczyty po 1/7 bajtow, losowe E_WOULD_BLOCK;
 *   2. E_WOULD_BLOCK w kazdym numerze wywolania wejscia po otwarciu oraz przy otwarciu (wejscie przewijalne);
 *   3. seek dokladny (losowe cele, granice czesci, do tylu i do przodu), reset, poza koniec = E_OUT_OF_RANGE bez zmiany stanu;
 *   4. urwane dane na KAZDEJ dlugosci: ramki do miejsca ucięcia dokladnie jak w niezaleznym modelu, potem EOF (granica bloku) albo E_TRUNCATED;
 *   5. czesci: 16384 czesci (jak dawniej) przyjete, 16385 odrzucone przy wejsciu przewijalnym, a w trybie strumieniowym przyjete; bloki i kodeki nieznane = czysty blad;
 *   6. pamiec: ~100 MB bez rozmiaru, szczyt < 64 KiB; mutacje naglowkow: wszystko, co przyjmuje dawny adapter, przyjmuje tez modul z tym samym PCM (oba tryby);
 *   7. Creative ADPCM (4; 2,6; 2 bity) i powtorzenia: niezalezny model z wypisanymi tablicami krokow, wartosci policzone recznie, seek, uciecia, E_WOULD_BLOCK; opcjonalnie nagrania z karty (VOC_BBC=katalog). */
#define _POSIX_C_SOURCE 200809L
#include "maktabasauti/maktabasauti.h"
#include "maktabasauti/maktabasauti_codec.h"
#include "sauti_decoder_voc.h"
#include <assert.h>
#include <math.h>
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

typedef struct {
    const uint8_t *data; size_t n, pos; int seekable, size_known; size_t max_chunk;
    int block_mode; long block_at, calls; uint32_t rng; int armed, closed;
    const uint8_t *gen; size_t gen_len, gen_hdr; uint64_t gen_total, gen_done;
} Src;
static const char *g_force_codec;
static uint32_t xr(uint32_t *s) { *s ^= *s << 13; *s ^= *s >> 17; *s ^= *s << 5; return *s; }
static int64_t MAKTABASAUTI_CALL s_read(void *u, void *buf, size_t size) {
    Src *s = (Src *)u; size_t give;
    s->calls++;
    if (s->armed && ((s->block_mode == 1 && s->calls == s->block_at) || (s->block_mode == 3 && (xr(&s->rng) & 3u) == 0))) return MAKTABASAUTI_E_WOULD_BLOCK;
    if (s->max_chunk && size > s->max_chunk) size = s->max_chunk;
    if (s->gen) {
        uint8_t *o = (uint8_t *)buf; give = 0;
        while (give < size && s->gen_done < s->gen_total) {
            const uint64_t at = s->gen_done; o[give++] = at < s->gen_hdr ? s->gen[at] : s->gen[s->gen_hdr + ((at - s->gen_hdr) % (s->gen_len - s->gen_hdr))]; s->gen_done++;
        }
        return (int64_t)give;
    }
    give = s->n - s->pos; if (give > size) give = size;
    if (give) memcpy(buf, s->data + s->pos, give);
    s->pos += give;
    return (int64_t)give;
}
static int64_t MAKTABASAUTI_CALL s_seek(void *u, int64_t off, int wh) {
    Src *s = (Src *)u; int64_t base = wh == 0 ? 0 : wh == 1 ? (int64_t)s->pos : (int64_t)s->n;
    if (base + off < 0 || (uint64_t)(base + off) > (uint64_t)s->n) return MAKTABASAUTI_E_OUT_OF_RANGE;
    s->pos = (size_t)(base + off); return base + off;
}
static int64_t MAKTABASAUTI_CALL s_size(void *u) { Src *s = (Src *)u; return (int64_t)s->n; }
static void MAKTABASAUTI_CALL s_close(void *u) { ((Src *)u)->closed++; }
static maktabasauti_result_t open_src(Src *s, Mem *m, maktabasauti_decoder_t **d) {
    maktabasauti_allocator_t a; maktabasauti_open_params_t p;
    memset(&a, 0, sizeof a); a.struct_size = sizeof a; a.user = m; a.alloc = h_alloc; a.free = h_free;
    memset(&p, 0, sizeof p); p.struct_size = sizeof p; p.abi_version = MAKTABASAUTI_ABI_VERSION; p.allocator = &a; p.codec = g_force_codec;
    p.io.struct_size = sizeof p.io; p.io.user = s; p.io.read = s_read; p.io.close = s_close; p.io.seek = s->seekable ? s_seek : NULL; p.io.size = s->size_known ? s_size : NULL;
    return maktabasauti_decoder_open(&p, d);
}

/* ---- generowanie ---- */
static uint32_t g_rng = 2463534242u;
static uint32_t rnd(void) { return xr(&g_rng); }
typedef struct { uint8_t *b; size_t n, cap; } Buf;
static void bput(Buf *x, const void *p, size_t n) {
    if (x->n + n > x->cap) { x->cap = (x->n + n) * 2 + 64; x->b = (uint8_t *)realloc(x->b, x->cap); }
    memcpy(x->b + x->n, p, n); x->n += n;
}
static void b8(Buf *x, unsigned v) { uint8_t c = (uint8_t)v; bput(x, &c, 1); }
static void l16(Buf *x, unsigned v) { b8(x, v & 255u); b8(x, (v >> 8) & 255u); }
static void l32(Buf *x, uint32_t v) { l16(x, v & 0xffffu); l16(x, v >> 16); }
static void rbytes(Buf *x, size_t n) { size_t i; for (i = 0; i < n; i++) b8(x, rnd()); }

typedef struct { float *pcm; size_t frames, ch; uint32_t rate; } Ref;
static maktabasauti_result_t drain(maktabasauti_decoder_t *d, float *out, size_t ch, size_t cap, size_t chunk, size_t *got) {
    size_t n = 0; long blocked = 0; maktabasauti_result_t rr = MAKTABASAUTI_OK;
    for (;;) {
        size_t g = 0, want = chunk < cap - n ? chunk : cap - n;
        if (want == 0) { rr = MAKTABASAUTI_OK; break; }
        rr = maktabasauti_decoder_read(d, out + n * ch, want, MAKTABASAUTI_FORMAT_F32, &g);
        n += g;
        if (rr == MAKTABASAUTI_E_WOULD_BLOCK) { if (++blocked > 100000) { rr = MAKTABASAUTI_E_INTERNAL; break; } continue; }
        blocked = 0;
        if (rr != MAKTABASAUTI_OK) break;
    }
    *got = n;
    return rr;
}
static int same(const float *a, const float *b, size_t n) { return memcmp(a, b, n * sizeof(float)) == 0; }

/* ---- generowanie ---- */
typedef struct {
    uint8_t *b; size_t n; unsigned nb; size_t bstart[512], bend[512], dstart[512]; uint64_t cum[513]; uint64_t bframes[512]; unsigned bfb[512]; uint64_t frames; unsigned ch; uint32_t rate; int terminated;
} Voc;
static void voc_begin(Buf *x) { bput(x, "Creative Voice File\x1a", 20); l16(x, 26); l16(x, 0x010a); l16(x, 0x1129); }
static void voc_hdr(Buf *x, unsigned type, uint32_t len) { b8(x, type); b8(x, len & 255u); b8(x, (len >> 8) & 255u); b8(x, (len >> 16) & 255u); }
/* rejestr bloku: granice i liczba ramek (fb = bajtow na ramke; 0 = blok bez ramek) */
static void note(Voc *v, size_t start, size_t end, size_t dstart, uint64_t frames, unsigned fb) {
    v->bstart[v->nb] = start; v->bend[v->nb] = end; v->dstart[v->nb] = dstart; v->bframes[v->nb] = frames; v->bfb[v->nb] = fb; v->cum[v->nb + 1] = v->cum[v->nb] + frames; v->nb++;
}
static Voc make_voc(unsigned mode, int terminated, unsigned nblocks) {
    Buf x = { 0 }; Voc v; unsigned i, ch = 1, width = 1; uint32_t rate; const unsigned tc = 156u;                      /* 1e6 / (256-156) = 10000 Hz */
    memset(&v, 0, sizeof v); voc_begin(&x);
    rate = mode == 0 ? 10000u : mode == 1 ? 11025u : (mode == 2 ? 22050u : 44100u);
    if (mode == 3) { ch = 2; width = 2; } if (mode == 2) { ch = 2; width = 1; } if (mode == 1) { ch = 2; width = 1; }
    if (mode == 0) rate = 1000000u / (256u - tc);
    if (mode == 1) { /* blok 8: rozszerzona czestotliwosc stereo: rate = 256e6 / (65536 - tc16) / 2 */ const uint32_t tc16 = 65536u - 256000000u / (rate * 2u); rate = 256000000u / (65536u - tc16) / 2u; }
    for (i = 0; i < nblocks; i++) {
        const size_t start = x.n; const unsigned kind = i == 0 ? 0u : rnd() % 6u; const uint32_t frames = 5u + rnd() % 3000u; size_t ds;
        if (i == 0 || kind == 0) {                                                                                /* blok z naglowkiem formatu */
            if (mode == 0) { voc_hdr(&x, 1, 2u + frames); b8(&x, tc); b8(&x, 0); ds = x.n; rbytes(&x, frames); note(&v, start, x.n, ds, frames, 1); }
            else if (mode == 1) { const uint32_t tc16 = 65536u - 256000000u / (rate * 2u); voc_hdr(&x, 8, 4); l16(&x, tc16); b8(&x, 0); b8(&x, 1); { const size_t s2 = x.n; (void)s2; }
                                  note(&v, start, x.n, x.n, 0, 0); { const size_t s3 = x.n; voc_hdr(&x, 1, 2u + frames * 2u); b8(&x, 0); b8(&x, 0); ds = x.n; rbytes(&x, (size_t)frames * 2u); note(&v, s3, x.n, ds, frames, 2); } }
            else { voc_hdr(&x, 9, 12u + frames * ch * width); l32(&x, rate); b8(&x, width * 8u); b8(&x, ch); l16(&x, width == 2 ? 4u : 0u); l32(&x, 0); ds = x.n; rbytes(&x, (size_t)frames * ch * width); note(&v, start, x.n, ds, frames, ch * width); }
        } else if (kind == 1 || kind == 2) { voc_hdr(&x, 2, frames * ch * width); ds = x.n; rbytes(&x, (size_t)frames * ch * width); note(&v, start, x.n, ds, frames, ch * width); }   /* kontynuacja */
        else if (kind == 3 && mode == 0) { voc_hdr(&x, 3, 3); l16(&x, (unsigned)(frames - 1u)); b8(&x, tc); note(&v, start, x.n, x.n, frames > 0xffffu ? 0xffffu + 1u : frames, 0); v.bfb[v.nb - 1] = 0; }
        else if (kind == 4) { voc_hdr(&x, 4, 2); l16(&x, 1234); note(&v, start, x.n, x.n, 0, 0); }
        else { const unsigned len = rnd() % 40u; voc_hdr(&x, 5, len); rbytes(&x, len); note(&v, start, x.n, x.n, 0, 0); }
    }
    if (terminated) b8(&x, 0);
    v.b = x.b; v.n = x.n; v.frames = v.cum[v.nb]; v.ch = ch; v.rate = rate; v.terminated = terminated;
    return v;
}
static const SautiDecoderOps *VOC_OPS = &sauti_decoder_voc_ops;
typedef struct { uint8_t *b; size_t n; } Bytes;
static Ref reference_bytes(const uint8_t *b, size_t n) {
    Ref r; SautiPcmInfo info; void *st; size_t got = 0, cap, g;
    memset(&info, 0, sizeof info);
    st = VOC_OPS->open(b, n, &info);
    assert(st); r.ch = info.channels; r.rate = info.sample_rate; cap = (size_t)info.total_frames;
    r.pcm = (float *)malloc(cap * r.ch * sizeof(float) + 16);
    while ((g = VOC_OPS->read(st, r.pcm + got * r.ch, cap - got > 4096 ? 4096 : cap - got)) > 0) got += g;
    assert(got == cap); r.frames = got;
    VOC_OPS->close(st);
    return r;
}

static void test_inputs(const Voc *f, const Ref *ref, const char *name) {
    struct { const char *what; int seekable, size_known; size_t chunk; int block_mode; } cfg[] = {
        { "seekable, size known", 1, 1, 0, 0 }, { "seekable, 1-byte reads", 1, 1, 1, 0 }, { "non-seekable, unknown size", 0, 0, 0, 0 }, { "non-seekable, 1-byte reads", 0, 0, 1, 0 },
        { "non-seekable, 7-byte reads", 0, 0, 7, 0 }, { "non-seekable, random WOULD_BLOCK", 0, 0, 5, 3 }, { "seekable, random WOULD_BLOCK", 1, 1, 3, 3 }, { "non-seekable, size known", 0, 1, 0, 0 },
        { "seekable, size unknown", 1, 0, 0, 0 },
    };
    size_t i;
    for (i = 0; i < sizeof cfg / sizeof *cfg; i++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; float *out; size_t got = 0; maktabasauti_result_t r, rr; uint64_t act;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
        s.data = f->b; s.n = f->n; s.seekable = cfg[i].seekable; s.size_known = cfg[i].size_known; s.max_chunk = cfg[i].chunk; s.block_mode = cfg[i].block_mode; s.rng = 777u + (uint32_t)i;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_OK, "%s %s: open failed (%d)", name, cfg[i].what, (int)r);
        if (r != MAKTABASAUTI_OK) continue;
        s.armed = 1;
        info.struct_size = sizeof info; CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK, "info");
        CHECK(info.sample_rate == ref->rate && info.channels == ref->ch, "%s %s: stream parameters differ (%u Hz %u ch vs %u Hz %zu ch)", name, cfg[i].what, info.sample_rate, info.channels, ref->rate, ref->ch);
        if (cfg[i].seekable) CHECK(info.total_frames == ref->frames, "%s %s: length %llu vs %zu", name, cfg[i].what, (unsigned long long)info.total_frames, ref->frames);
        else CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH, "%s %s: streaming mode has an unknown length (%llu)", name, cfg[i].what, (unsigned long long)info.total_frames);
        CHECK((info.flags & MAKTABASAUTI_STREAM_LOSSLESS) != 0 && strcmp(info.codec_name, "pcm") == 0 && strcmp(info.container_name, "voc") == 0, "%s %s: names/flags", name, cfg[i].what);
        if (!cfg[i].seekable) {
            CHECK(!(info.flags & MAKTABASAUTI_STREAM_SEEKABLE), "%s %s: must not claim to be seekable", name, cfg[i].what);
            CHECK(maktabasauti_decoder_seek(d, 0, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_NOT_SEEKABLE, "seek on non-seekable");
            CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_E_NOT_SEEKABLE, "reset on non-seekable");
        }
        out = (float *)malloc((ref->frames + 4096) * ref->ch * sizeof(float));
        rr = drain(d, out, ref->ch, ref->frames + 4096, 333 + i * 41, &got);
        CHECK(rr == MAKTABASAUTI_EOF && got == ref->frames && same(out, ref->pcm, got * ref->ch), "%s %s: end %d, %zu/%zu frames or PCM differs", name, cfg[i].what, (int)rr, got, ref->frames);
        { size_t g2 = 7; maktabasauti_result_t r2 = maktabasauti_decoder_read(d, out, 10, MAKTABASAUTI_FORMAT_F32, &g2); CHECK(r2 == MAKTABASAUTI_EOF && g2 == 0, "%s %s: a read after the end must stay EOF (%d, %zu)", name, cfg[i].what, (int)r2, g2); }
        free(out); maktabasauti_decoder_close(d);
        CHECK(s.closed == 1 && m.live == 0 && m.bad == 0, "%s %s: closed=%d live=%zu bad=%ld", name, cfg[i].what, s.closed, m.live, m.bad);
    }
}
static void test_block_sweep(const Voc *f, const Ref *ref, const char *name) {
    long at;
    for (at = 1; at <= 40; at++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; float *out; size_t got = 0; maktabasauti_result_t r, rr;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
        s.data = f->b; s.n = f->n; s.seekable = (int)(at & 1); s.size_known = s.seekable; s.max_chunk = (at % 3 == 0) ? 11 : 0; s.block_mode = 1; s.block_at = at;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_OK, "%s block_at=%ld: open (%d)", name, at, (int)r);
        if (r != MAKTABASAUTI_OK) continue;
        s.armed = 1; s.calls = 0;
        out = (float *)malloc((ref->frames + 4096) * ref->ch * sizeof(float));
        rr = drain(d, out, ref->ch, ref->frames + 4096, 97, &got);
        CHECK(rr == MAKTABASAUTI_EOF && got == ref->frames && same(out, ref->pcm, got * ref->ch), "%s block_at=%ld: end %d, %zu frames or PCM differs", name, at, (int)rr, got);
        free(out); maktabasauti_decoder_close(d);
        CHECK(m.live == 0, "%s block_at=%ld: leak", name, at);
    }
}
static void test_open_block(const Voc *f, const Ref *ref, const char *name) {
    long at;
    for (at = 1; at <= 8; at++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; float *out; size_t got = 0; maktabasauti_result_t r, rr; int tries = 0;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
        s.data = f->b; s.n = f->n; s.seekable = 1; s.size_known = 1; s.max_chunk = (at & 1) ? 0 : 7; s.block_mode = 1; s.block_at = at; s.armed = 1;
        do { r = open_src(&s, &m, &d); } while (r == MAKTABASAUTI_E_WOULD_BLOCK && ++tries < 5);
        CHECK(r == MAKTABASAUTI_OK && tries <= 1, "%s open block_at=%ld: open (%d) after %d tries", name, at, (int)r, tries);
        if (r != MAKTABASAUTI_OK) continue;
        s.armed = 0;
        out = (float *)malloc((ref->frames + 4096) * ref->ch * sizeof(float));
        rr = drain(d, out, ref->ch, ref->frames + 4096, 97, &got);
        CHECK(rr == MAKTABASAUTI_EOF && got == ref->frames && same(out, ref->pcm, got * ref->ch), "%s open block_at=%ld: end %d, %zu frames or PCM differs", name, at, (int)rr, got);
        free(out); maktabasauti_decoder_close(d);
        CHECK(m.live == 0, "%s open block_at=%ld: leak", name, at);
    }
}
static void test_seek(const Voc *f, const Ref *ref, const char *name) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; float *buf = (float *)malloc(2000 * ref->ch * sizeof(float)); size_t i; uint64_t act; maktabasauti_result_t r;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
    s.data = f->b; s.n = f->n; s.seekable = 1; s.size_known = 1;
    r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "%s seek: open", name); if (r != MAKTABASAUTI_OK) { free(buf); return; }
    for (i = 0; i < 250; i++) {
        uint64_t target = i == 0 ? 0 : i == 1 ? ref->frames : i == 2 ? ref->frames - 1 : (rnd() % (ref->frames + 1)); size_t want = 1500, got = 0, avail;
        if (i > 3 && (i & 3) == 0) { const unsigned bi = rnd() % f->nb; target = f->cum[bi] + ((rnd() & 1) ? 0u : (f->bframes[bi] ? f->bframes[bi] - 1u : 0u)); if (target > ref->frames) target = ref->frames; }
        r = maktabasauti_decoder_seek(d, target, MAKTABASAUTI_SEEK_EXACT, &act);
        CHECK(r == MAKTABASAUTI_OK && act == target, "%s seek %llu: %d", name, (unsigned long long)target, (int)r);
        if (r != MAKTABASAUTI_OK) break;
        avail = (size_t)(ref->frames - target); if (want > avail) want = avail;
        if (want) {
            r = maktabasauti_decoder_read(d, buf, want, MAKTABASAUTI_FORMAT_F32, &got);
            CHECK((r == MAKTABASAUTI_OK || r == MAKTABASAUTI_EOF) && got >= 1 && same(buf, ref->pcm + target * ref->ch, got * ref->ch), "%s after seek %llu: %d, %zu frames or PCM differs", name, (unsigned long long)target, (int)r, got);
        } else { r = maktabasauti_decoder_read(d, buf, 10, MAKTABASAUTI_FORMAT_F32, &got); CHECK(r == MAKTABASAUTI_EOF && got == 0, "%s read at the end: %d", name, (int)r); }
    }
    { uint64_t before = 0, after = 1; (void)maktabasauti_decoder_tell(d, &before);
      CHECK(maktabasauti_decoder_seek(d, ref->frames + 1, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_OUT_OF_RANGE, "%s seek past the end", name);
      (void)maktabasauti_decoder_tell(d, &after); CHECK(before == after, "%s: a failed seek must not change the position", name); }
    CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_OK, "%s reset", name);
    { size_t got = 0; r = maktabasauti_decoder_read(d, buf, 100 < ref->frames ? 100 : ref->frames, MAKTABASAUTI_FORMAT_F32, &got); CHECK((r == MAKTABASAUTI_OK) && same(buf, ref->pcm, got * ref->ch), "%s after reset", name); }
    maktabasauti_decoder_close(d); free(buf);
    CHECK(m.live == 0, "%s seek: leak", name);
}
/* ucięcie na kazdej dlugosci: model niezalezny od dekodera (granice blokow zapisane przy generowaniu) */
static void test_truncation(const Voc *f, const Ref *ref, const char *name) {
    size_t cut; float *out = (float *)malloc((ref->frames + 4096) * ref->ch * sizeof(float));
    for (cut = 0; cut <= f->n; cut += (cut < f->bstart[0] + 20 || cut + 60 > f->n) ? 1u : 1u + rnd() % 17u) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; size_t got = 0; uint64_t expect = 0; unsigned j; int boundary = 0, any_audio_before = 0, short_audio = 0; maktabasauti_result_t r, rr;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f->b; s.n = cut; s.seekable = (int)(cut & 1); s.size_known = s.seekable && ((cut % 4) == 1); s.max_chunk = (cut % 3) ? 0 : 5;
        for (j = 0; j < f->nb; j++) {
            if (cut >= f->bend[j]) { expect = f->cum[j + 1]; if (cut == f->bend[j]) boundary = 1; if (f->bframes[j]) any_audio_before = 1; continue; }
            if (cut > f->bstart[j]) boundary = 0;
            if (f->bfb[j] && cut >= f->dstart[j]) short_audio = 1;                                                /* dane bloku audio urwane (naglowek bloku kompletny) */
            if (f->bfb[j] && cut > f->dstart[j]) { uint64_t fr = (cut - f->dstart[j]) / f->bfb[j]; if (fr > f->bframes[j]) fr = f->bframes[j]; expect = f->cum[j] + fr; }
            else expect = f->cum[j];
            if (f->bframes[j] && f->bfb[j] == 0 && cut > f->bstart[j]) expect = f->cum[j];                    /* cisza: naglowek ucięty = brak ramek (blok jest wazny dopiero w calosci) */
            if (f->bframes[j] && cut > f->bstart[j]) any_audio_before = any_audio_before || f->bfb[j] != 0;
            break;
        }
        if (cut == f->bstart[0]) boundary = 1;
        r = open_src(&s, &m, &d);
        if (cut < f->bstart[0] || (!any_audio_before && f->bfb[0] != 0 && cut <= f->dstart[0] && 0)) { CHECK(r != MAKTABASAUTI_OK && !d && s.closed == 0 && m.live == 0, "%s cut %zu: a cut header must fail cleanly (%d)", name, cut, (int)r); continue; }
        if (r != MAKTABASAUTI_OK) {                                                                           /* otwarcie moze zawiesc tylko wtedy, gdy nie ma jeszcze zadnego bloku audio z naglowkiem formatu */
            unsigned first_audio = 0; while (first_audio < f->nb && f->bfb[first_audio] == 0 && f->bframes[first_audio] == 0) first_audio++;
            CHECK(cut < f->dstart[first_audio < f->nb ? first_audio : 0] + (s.seekable ? 0u : 0u) + 1u + 3u, "%s cut %zu: open failed (%d) although the first audio block header is complete", name, cut, (int)r);
            CHECK(!d && s.closed == 0 && m.live == 0, "%s cut %zu: failed open must leave the input", name, cut);
            continue;
        }
        rr = drain(d, out, ref->ch, ref->frames + 4096, 211, &got);
        CHECK(got == expect && (rr == MAKTABASAUTI_EOF || rr == MAKTABASAUTI_E_TRUNCATED) && same(out, ref->pcm, got * ref->ch), "%s cut %zu: end %d, %zu/%llu frames (boundary %d)", name, cut, (int)rr, got, (unsigned long long)expect, boundary);
        if (boundary || cut == f->n) CHECK(rr == MAKTABASAUTI_EOF, "%s cut %zu: a cut on a block boundary is a clean end (%d)", name, cut, (int)rr);
        else if (!s.seekable) CHECK(rr == MAKTABASAUTI_E_TRUNCATED, "%s cut %zu: streaming mode: a cut inside a block must be E_TRUNCATED (%d)", name, cut, (int)rr);
        else CHECK(rr == (short_audio ? MAKTABASAUTI_E_TRUNCATED : MAKTABASAUTI_EOF), "%s cut %zu: indexed mode: E_TRUNCATED only when audio data is missing (%d, short=%d)", name, cut, (int)rr, short_audio);
        if (rr == MAKTABASAUTI_E_TRUNCATED) {
            size_t g2 = 0; maktabasauti_result_t r2 = maktabasauti_decoder_read(d, out, 10, MAKTABASAUTI_FORMAT_F32, &g2);
            CHECK(r2 == MAKTABASAUTI_E_TRUNCATED && g2 == 0, "%s cut %zu: E_TRUNCATED must be sticky (%d)", name, cut, (int)r2);
            if (s.seekable && expect >= 2) {                                                                      /* seek czysci blad lepki */
                uint64_t act; size_t g3 = 0; maktabasauti_result_t r3 = maktabasauti_decoder_seek(d, 0, MAKTABASAUTI_SEEK_EXACT, &act);
                CHECK(r3 == MAKTABASAUTI_OK, "%s cut %zu: seek after E_TRUNCATED (%d)", name, cut, (int)r3);
                r3 = maktabasauti_decoder_read(d, out, 2, MAKTABASAUTI_FORMAT_F32, &g3);
                CHECK(r3 == MAKTABASAUTI_OK && g3 == 2 && same(out, ref->pcm, 2 * ref->ch), "%s cut %zu: read after a seek past a sticky E_TRUNCATED (%d, %zu)", name, cut, (int)r3, g3);
            }
        }
        maktabasauti_decoder_close(d);
        CHECK(m.live == 0 && s.closed == 1, "%s cut %zu: leak or close count %d", name, cut, s.closed);
    }
    free(out);
}

/* ---- czesci, nieobslugiwane bloki, pamiec ---- */
static void try_open_decode(const uint8_t *b, size_t n, int seekable, maktabasauti_result_t *r_out, size_t *frames_out, float *out, size_t cap) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; size_t got = 0;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = n; s.seekable = seekable; s.size_known = seekable; s.max_chunk = seekable ? 0 : 13;
    *r_out = open_src(&s, &m, &d); *frames_out = 0;
    if (*r_out == MAKTABASAUTI_OK) { (void)drain(d, out, 1, cap, 500, &got); *frames_out = got; maktabasauti_decoder_close(d); }
    else CHECK(!d && s.closed == 0, "failed open must leave the input with the caller");
    CHECK(m.live == 0 && m.bad == 0, "leak");
}
static void test_parts(void) {
    unsigned cnt; static float out[40000];
    for (cnt = 16384; cnt <= 16385; cnt++) {
        Buf x = { 0 }; unsigned i; maktabasauti_result_t r; size_t fr; voc_begin(&x);
        voc_hdr(&x, 1, 3); b8(&x, 156); b8(&x, 0); b8(&x, 77);
        for (i = 1; i < cnt; i++) { voc_hdr(&x, 2, 1); b8(&x, (unsigned)i); }
        b8(&x, 0);
        { SautiPcmInfo info; void *st; memset(&info, 0, sizeof info); st = VOC_OPS->open(x.b, x.n, &info); CHECK((st != NULL) == (cnt == 16384), "%u parts: the old adapter accepts exactly 16384 (%d)", cnt, st != NULL); if (st) VOC_OPS->close(st); }
        try_open_decode(x.b, x.n, 1, &r, &fr, out, 40000);
        CHECK((r == MAKTABASAUTI_OK) == (cnt == 16384), "%u parts, seekable: expected %s (%d)", cnt, cnt == 16384 ? "accepted" : "rejected", (int)r);
        if (cnt == 16384) CHECK(fr == cnt, "%u parts: %zu frames", cnt, fr);
        try_open_decode(x.b, x.n, 0, &r, &fr, out, 40000);
        CHECK(r == MAKTABASAUTI_OK && fr == cnt, "%u parts, non-seekable: the streaming mode has no part limit (%d, %zu frames)", cnt, (int)r, fr);
        free(x.b);
    }
}
/* limit blokow przy skanowaniu (2^20 naglowkow): 1048574 znacznikow + blok audio + koniec jest jeszcze przyjete, o jeden wiecej nie (dawny adapter nie mial limitu; to ochrona przed plikami z milionami pustych blokow) */
static void test_block_limit(void) {
    unsigned n; static float out[64];
    for (n = 1048574u; n <= 1048575u; n++) {
        Buf x = { 0 }; unsigned i; maktabasauti_result_t r; size_t fr;
        voc_begin(&x);
        for (i = 0; i < n; i++) voc_hdr(&x, 5, 0);
        voc_hdr(&x, 1, 6); b8(&x, 156); b8(&x, 0); rbytes(&x, 4); b8(&x, 0);
        try_open_decode(x.b, x.n, 1, &r, &fr, out, 64);
        if (n == 1048574u) CHECK(r == MAKTABASAUTI_OK && fr == 4, "%u marker blocks: accepted (%d, %zu frames)", n, (int)r, fr);
        else CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "%u marker blocks: the scan limit must reject it with E_UNSUPPORTED_FEATURE (%d)", n, (int)r);
        free(x.b);
    }
}
static void test_unsupported_blocks(void) {
    static const unsigned types[] = { 7, 10, 11, 100, 255 }; size_t k; static float out[4096];
    for (k = 0; k < sizeof types / sizeof *types; k++) {
        unsigned where; for (where = 0; where < 2; where++) {
            Buf x = { 0 }; maktabasauti_result_t r; size_t fr; voc_begin(&x);
            if (where == 0) { voc_hdr(&x, types[k], 2); l16(&x, 1); }
            voc_hdr(&x, 1, 6); b8(&x, 156); b8(&x, 0); rbytes(&x, 4);
            if (where == 1) { voc_hdr(&x, types[k], 2); l16(&x, 1); }
            b8(&x, 0);
            try_open_decode(x.b, x.n, 1, &r, &fr, out, 4096);
            CHECK(r != MAKTABASAUTI_OK, "block type %u (%u): the seekable scan must reject it at open", types[k], where);
            try_open_decode(x.b, x.n, 0, &r, &fr, out, 4096);
            if (where == 0) CHECK(r != MAKTABASAUTI_OK, "block type %u before the audio: non-seekable open must fail", types[k]);
            else CHECK(r == MAKTABASAUTI_OK && fr == 4, "block type %u after the audio: the 4 frames before it are delivered (%d, %zu)", types[k], (int)r, fr);
            free(x.b);
        }
    }
    {   /* nieznany kodek w bloku 1 */
        Buf x = { 0 }; maktabasauti_result_t r; size_t fr; voc_begin(&x); voc_hdr(&x, 1, 6); b8(&x, 156); b8(&x, 4); rbytes(&x, 4); b8(&x, 0);
        try_open_decode(x.b, x.n, 1, &r, &fr, out, 4096); CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "codec 4 in block 1 must be E_UNSUPPORTED_FEATURE (%d)", (int)r);
        try_open_decode(x.b, x.n, 0, &r, &fr, out, 4096); CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "codec 4 (non-seekable) must be E_UNSUPPORTED_FEATURE (%d)", (int)r);
        free(x.b);
    }
    {   /* inna czestotliwosc w srodku */
        Buf x = { 0 }; maktabasauti_result_t r; size_t fr; voc_begin(&x); voc_hdr(&x, 1, 6); b8(&x, 156); b8(&x, 0); rbytes(&x, 4); voc_hdr(&x, 1, 6); b8(&x, 200); b8(&x, 0); rbytes(&x, 4); b8(&x, 0);
        try_open_decode(x.b, x.n, 1, &r, &fr, out, 4096); CHECK(r != MAKTABASAUTI_OK, "a rate change must be rejected at open (seekable)");
        try_open_decode(x.b, x.n, 0, &r, &fr, out, 4096); CHECK(r == MAKTABASAUTI_OK && fr == 4, "a rate change mid-stream: the frames before it are delivered (%d, %zu)", (int)r, fr);
        free(x.b);
    }
}
static void test_memory(void) {
    Voc v = make_voc(3, 0, 8); Buf cyc = { 0 }; Src s; Mem m; maktabasauti_decoder_t *d = NULL; static float out[4096 * 2]; size_t got, total = 0; maktabasauti_result_t r;
    bput(&cyc, v.b, v.n); free(v.b);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
    s.gen = cyc.b; s.gen_len = cyc.n; s.gen_hdr = 26; s.gen_total = (uint64_t)100 << 20; s.max_chunk = 4096; s.n = cyc.n;
    r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "generator: open (%d)", (int)r);
    if (r == MAKTABASAUTI_OK) {
        for (;;) { r = maktabasauti_decoder_read(d, out, 4096, MAKTABASAUTI_FORMAT_F32, &got); if (r != MAKTABASAUTI_OK) { CHECK(r == MAKTABASAUTI_EOF || r == MAKTABASAUTI_E_TRUNCATED, "generator: code %d", (int)r); break; } total += got; }
        CHECK(total > 10000000u, "generator: decoded only %zu frames", total);
        CHECK(m.peak < 65536u, "generator: memory peak %zu bytes for an unbounded source", m.peak);
        maktabasauti_decoder_close(d);
    }
    CHECK(m.live == 0, "generator: leak");
    free(cyc.b);
}


/* ---- macierz blokow: dla plikow o cechach granicznych modul (wejscie przewijalne) przyjmuje dokladnie to, co dawny adapter, z tym samym PCM, takze w trybie strumieniowym ---- */
static int old_accepts(const uint8_t *b, size_t n) { SautiPcmInfo info; void *st; memset(&info, 0, sizeof info); st = VOC_OPS->open(b, n, &info); if (st) VOC_OPS->close(st); return st != NULL; }
static long g_agree;
static void agree_voc(const uint8_t *b, size_t n, const char *what) {
    const int o1 = old_accepts(b, n); static float oldf[65536 * 2], newf[65536 * 2]; maktabasauti_result_t r; size_t got;
    r = MAKTABASAUTI_OK; got = 0;
    try_open_decode(b, n, 1, &r, &got, newf, 65536 * 2);
    CHECK((r == MAKTABASAUTI_OK) == (o1 != 0), "%s: old %d, module (seekable) %d", what, o1, (int)r);
    if (o1) {
        SautiPcmInfo info; void *st; size_t g2, g3 = 0; maktabasauti_result_t r2;
        memset(&info, 0, sizeof info); st = VOC_OPS->open(b, n, &info);
        g2 = VOC_OPS->read(st, oldf, 65536 * 2 / info.channels > info.total_frames ? (size_t)info.total_frames : 65536 * 2 / info.channels);
        VOC_OPS->close(st);
        {   Src s; Mem m; maktabasauti_decoder_t *d = NULL; int mode;
            for (mode = 0; mode < 2; mode++) {
                memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = n; s.seekable = mode == 0; s.size_known = mode == 0; s.max_chunk = mode ? 7 : 0;
                r2 = open_src(&s, &m, &d);
                CHECK(r2 == MAKTABASAUTI_OK, "%s: the old adapter accepts, the module (%s) rejects (%d)", what, mode ? "non-seekable" : "seekable", (int)r2);
                if (r2 == MAKTABASAUTI_OK) { (void)drain(d, newf, info.channels, g2, 300, &g3); CHECK(g3 == g2 && same(newf, oldf, g2 * info.channels), "%s (%s): PCM differs (%zu vs %zu frames)", what, mode ? "non-seekable" : "seekable", g3, g2);
                    { size_t g4 = 9; maktabasauti_result_t r4 = maktabasauti_decoder_read(d, newf, 10, MAKTABASAUTI_FORMAT_F32, &g4); CHECK(r4 == MAKTABASAUTI_EOF && g4 == 0, "%s (%s): after the last frame the stream must end (%d, %zu frames)", what, mode ? "non-seekable" : "seekable", (int)r4, g4); }
                    maktabasauti_decoder_close(d); }
                CHECK(m.live == 0, "%s: leak", what);
            }
        }
        g_agree++;
    }
}
static void vblk(Buf *x, unsigned type, uint32_t len, const void *body, size_t nbody) { voc_hdr(x, type, len); if (nbody) bput(x, body, nbody); }
static void vt1(Buf *x, unsigned tc, unsigned codec, size_t nbytes) { voc_hdr(x, 1, (uint32_t)(2u + nbytes)); b8(x, tc); b8(x, codec); rbytes(x, nbytes); }
static void vt2(Buf *x, size_t nbytes) { voc_hdr(x, 2, (uint32_t)nbytes); rbytes(x, nbytes); }
static void vt3(Buf *x, uint32_t len, unsigned count, unsigned tc) { uint32_t k; voc_hdr(x, 3, len); if (len >= 2) l16(x, count); if (len >= 3) b8(x, tc); for (k = 3; k < len; k++) b8(x, 0); }
static void vt4(Buf *x, uint32_t len) { voc_hdr(x, 4, len); { uint32_t k; for (k = 0; k < len; k++) b8(x, 1); } }
static void vt5(Buf *x, uint32_t len) { voc_hdr(x, 5, len); rbytes(x, len); }
static void vt8(Buf *x, uint32_t len, unsigned tc16, unsigned b2, unsigned b3) { uint32_t k; voc_hdr(x, 8, len); if (len >= 2) l16(x, tc16); if (len >= 3) b8(x, b2); if (len >= 4) b8(x, b3); for (k = 4; k < len; k++) b8(x, 0); }
static void vt9(Buf *x, uint32_t len, uint32_t rate, unsigned bits, unsigned ch, unsigned codec, size_t ndata) {
    size_t k; voc_hdr(x, 9, len); if (len >= 4) l32(x, rate); if (len >= 5) b8(x, bits); if (len >= 6) b8(x, ch); if (len >= 8) l16(x, codec); for (k = 8; k < 12 && k < len; k++) b8(x, 0); if (len > 12) rbytes(x, ndata);
}
static void test_block_matrix(void) {
    unsigned id; static const uint32_t r9[] = { 999, 1000, 1001, 191999, 192000, 192001, 0, 22050 };
    for (id = 0; id < 91; id++) {
        Buf x = { 0 }; char what[40]; int term = 1; voc_begin(&x);
        switch (id) {
        case 0: vt1(&x, 156, 0, 20); break;
        case 1: vt1(&x, 156, 0, 0); vt1(&x, 156, 0, 8); break;  /* blok o dlugosci 2 przed poprawnym */
        case 2: vt1(&x, 156, 0, 1); break;
        case 3: vt1(&x, 156, 1, 10); break;                     /* ADPCM */
        case 4: vt1(&x, 250, 0, 10); break;
        case 5: vt1(&x, 251, 0, 10); break;
        case 6: vt1(&x, 0, 0, 10); break;
        case 7: case 8: case 9: case 10: case 11: case 12: case 13: case 14: vt9(&x, 13 + 3, r9[id - 7], 8, 1, 0, 4); break;
        case 15: vt9(&x, 17, 22050, 8, 0, 0, 5); break;        /* kanaly 0 */
        case 16: vt9(&x, 17, 22050, 8, 1, 0, 5); break;
        case 17: vt9(&x, 17, 22050, 8, 2, 0, 5); break;
        case 18: vt9(&x, 18, 22050, 8, 3, 0, 6); break;
        case 19: vt9(&x, 16, 22050, 8, 1, 0, 4); break;
        case 20: vt9(&x, 16, 22050, 8, 1, 4, 4); break;         /* 8 bit z kodekiem 4 */
        case 21: vt9(&x, 16, 22050, 16, 1, 4, 4); break;
        case 22: vt9(&x, 16, 22050, 16, 1, 0, 4); break;
        case 23: vt9(&x, 16, 22050, 12, 1, 0, 4); break;
        case 24: vt9(&x, 16, 22050, 16, 1, 3, 4); break;
        case 25: vt1(&x, 156, 0, 8); vt9(&x, 11, 10000, 8, 1, 0, 0); break;         /* dlugosc 11 po poprawnym bloku */
        case 26: vt1(&x, 156, 0, 8); vt9(&x, 12, 10000, 8, 1, 0, 0); break;         /* dlugosc 12: brak danych, ale dawny adapter odrzuca (< 13) */
        case 27: vt9(&x, 13, 22050, 8, 1, 0, 1); break;
        case 28: vt9(&x, 14, 22050, 16, 2, 4, 2); break;        /* (14-12) % 4 != 0 */
        case 29: vt9(&x, 18, 22050, 16, 2, 4, 6); break;
        case 30: vt9(&x, 20, 22050, 16, 2, 4, 8); break;
        case 31: vt1(&x, 156, 0, 8); vt1(&x, 156, 0, 8); break;
        case 32: vt1(&x, 156, 0, 8); vt1(&x, 200, 0, 8); break;
        case 33: vt9(&x, 16, 10000, 8, 1, 0, 4); vt1(&x, 156, 0, 8); break;
        case 34: vt9(&x, 20, 10000, 8, 2, 0, 8); vt1(&x, 156, 0, 8); break;     /* stereo, potem mono ta sama czestotliwosc */
        case 35: vt9(&x, 16, 10000, 8, 1, 0, 4); vt9(&x, 20, 10000, 8, 2, 0, 8); break;
        case 36: vt9(&x, 20, 10000, 8, 2, 0, 8); vt9(&x, 16, 10000, 8, 1, 0, 4); break;
        case 37: vt9(&x, 20, 10000, 8, 2, 0, 8); vt9(&x, 20, 10000, 8, 2, 0, 8); break;
        case 38: vt9(&x, 16, 10000, 8, 1, 0, 4); vt9(&x, 16, 10001, 8, 1, 0, 4); break;
        case 39: vt8(&x, 4, 62536, 0, 1); vt1(&x, 156, 0, 8); break;               /* stereo przez blok 8 */
        case 40: vt8(&x, 4, 62536, 0, 1); vt1(&x, 156, 0, 7); break;               /* nieparzysta liczba bajtow */
        case 41: vt8(&x, 4, 62536, 0, 0); vt1(&x, 156, 0, 7); break;               /* mono przez blok 8 */
        case 42: vt8(&x, 4, 62536, 1, 0); vt1(&x, 156, 0, 8); break;
        case 43: vt8(&x, 4, 62536, 0, 2); vt1(&x, 156, 0, 8); break;
        case 44: vt8(&x, 3, 62536, 0, 0); vt1(&x, 156, 0, 8); break;
        case 45: vt8(&x, 5, 62536, 0, 1); vt1(&x, 156, 0, 8); break;
        case 46: vt8(&x, 4, 62536, 0, 1); vt1(&x, 156, 0, 8); vt1(&x, 156, 0, 8); break;     /* drugi blok 1 po stereo: mono -> niezgodnosc */
        case 47: vt8(&x, 4, 62536, 0, 1); vt1(&x, 156, 0, 8); vt2(&x, 8); break;
        case 48: vt2(&x, 8); break;                                                   /* kontynuacja bez formatu */
        case 49: vt3(&x, 3, 5, 156); break;                                           /* sama cisza */
        case 50: vt3(&x, 3, 5, 156); vt2(&x, 8); break;                               /* kontynuacja po ciszy: brak last_width */
        case 51: vt3(&x, 2, 5, 156); break;
        case 52: vt3(&x, 4, 5, 156); break;
        case 53: vt1(&x, 156, 0, 8); vt3(&x, 3, 5, 150); break;                       /* inna czestotliwosc ciszy */
        case 54: vt1(&x, 156, 0, 8); vt3(&x, 3, 0, 156); break;                       /* cisza o 1 ramce */
        case 55: vt1(&x, 156, 0, 8); vt3(&x, 3, 65535, 156); break;                   /* 65536 ramek ciszy */
        case 56: vt9(&x, 20, 10000, 16, 2, 4, 8); vt2(&x, 6); break;                  /* kontynuacja: dlugosc niepodzielna przez 4 */
        case 57: vt9(&x, 20, 10000, 16, 2, 4, 8); vt2(&x, 8); break;
        case 58: vt1(&x, 156, 0, 8); vt2(&x, 0); break;
        case 59: vt1(&x, 156, 0, 8); vt4(&x, 1); break;
        case 60: vt1(&x, 156, 0, 8); vt4(&x, 2); break;
        case 61: vt1(&x, 156, 0, 8); vt4(&x, 3); break;
        case 62: vt1(&x, 156, 0, 8); vt5(&x, 0); break;
        case 63: vt1(&x, 156, 0, 8); vt5(&x, 7); vt2(&x, 4); break;
        case 64: vt5(&x, 3); vt1(&x, 156, 0, 8); break;
        case 65: vt4(&x, 2); vt1(&x, 156, 0, 8); break;
        case 66: vt1(&x, 156, 0, 8); b8(&x, 0); b8(&x, 77); b8(&x, 1); b8(&x, 0); b8(&x, 0); b8(&x, 5); term = 0; break;      /* koniec, potem smieci (ignorowane) */
        case 67: b8(&x, 0); term = 0; break;                                          /* sam koniec: brak audio */
        case 68: term = 0; break;                                                     /* brak blokow */
        case 69: vt5(&x, 9); break;                                                   /* same znaczniki */
        case 70: vt1(&x, 156, 0, 8); vt5(&x, 9); term = 0; break;                     /* bez konca */
        case 71: vt1(&x, 156, 0, 8); vblk(&x, 6, 2, "\x01\x00", 2); break;            /* powtorzenie */
        case 72: vt1(&x, 156, 0, 8); vblk(&x, 7, 0, NULL, 0); break;
        case 73: vt1(&x, 156, 0, 8); vblk(&x, 10, 2, "\x01\x00", 2); break;
        case 74: vt9(&x, 20, 44100, 16, 2, 4, 8); vt8(&x, 4, 62536, 0, 1); vt1(&x, 156, 0, 8); break;       /* blok 8 po audio, czestotliwosc inna */
        case 75: vt1(&x, 156, 0, 8); vt8(&x, 4, 62536, 0, 0); vt1(&x, 156, 0, 8); break;                      /* blok 8 mono o innej czestotliwosci */
        case 76: vt1(&x, 156, 0, 8); vt8(&x, 4, 62536, 0, 0); vt5(&x, 3); vt1(&x, 156, 0, 8); break;
        case 77: vt1(&x, 156, 0, 8); voc_hdr(&x, 1, 1); b8(&x, 5); term = 0; break;                            /* blok 1 o dlugosci 1 na samym koncu pliku */
        case 78: vt1(&x, 156, 0, 8); voc_hdr(&x, 9, 5); rbytes(&x, 5); term = 0; break;                       /* blok 9 skrocony */
        default: {
            /* naglowek pliku: rozmiar 25 / 26 / 27 / 30 (dopelnienie), suma kontrolna +-1 */
            const unsigned hv = id - 79; Buf y = { 0 }; size_t k;
            bput(&y, "Creative Voice File\x1a", 20);
            l16(&y, hv == 0 ? 25u : hv == 1 ? 26u : hv == 2 ? 27u : hv == 3 ? 30u : 26u); l16(&y, 0x010a); l16(&y, hv == 4 ? 0x1128u : hv == 5 ? 0x112au : 0x1129u);
            if (hv == 2) b8(&y, 0);
            if (hv == 3) { for (k = 0; k < 4; k++) b8(&y, 0); }
            { Buf blocks = { 0 }; vt1(&blocks, 156, 0, 8); bput(&y, blocks.b, blocks.n); free(blocks.b); }
            b8(&y, 0); free(x.b); x = y; term = 0;
        }
        }
        if (term) b8(&x, 0);
        snprintf(what, sizeof what, "VOC block case %u", id);
        if (id == 3 || id == 42 || id == 71) {                       /* ADPCM i otwarte powtorzenie: dawny adapter odrzuca, modul gra (wynik sprawdza test_adpcm / test_repeat) */
            static float out[256]; maktabasauti_result_t r; size_t fr;
            CHECK(!old_accepts(x.b, x.n), "%s: the old adapter must reject", what);
            try_open_decode(x.b, x.n, 1, &r, &fr, out, 256); CHECK(r == MAKTABASAUTI_OK && fr == (id == 3 ? 19u : id == 42 ? 15u : 8u), "%s: %d, %zu frames", what, (int)r, fr);
            free(x.b); continue;
        }
        agree_voc(x.b, x.n, what);
        free(x.b);
    }
    {   /* dlugosc gornego limitu czesci z blokami o 0 ramek (nie licza sie jako czesci) */
        Buf x = { 0 }; unsigned i; maktabasauti_result_t r; size_t fr; static float out[40000];
        voc_begin(&x); voc_hdr(&x, 1, 3); b8(&x, 156); b8(&x, 0); b8(&x, 77);
        for (i = 1; i < 16384; i++) { voc_hdr(&x, 2, 1); b8(&x, (unsigned)i); if (i % 100 == 0) { voc_hdr(&x, 2, 0); } }
        b8(&x, 0);
        { SautiPcmInfo info; void *st; memset(&info, 0, sizeof info); st = VOC_OPS->open(x.b, x.n, &info); CHECK(st != NULL, "16384 parts with empty continuation blocks: the old adapter accepts"); if (st) VOC_OPS->close(st); }
        try_open_decode(x.b, x.n, 1, &r, &fr, out, 40000); CHECK(r == MAKTABASAUTI_OK && fr == 16384, "empty continuation blocks do not count as parts (%d, %zu frames)", (int)r, fr);
        free(x.b);
    }
    {   /* sam naglowek pliku: probe */
        extern const maktabasauti_codec_t maktabasauti_voc_desc; const maktabasauti_codec_t *c = &maktabasauti_voc_desc; uint8_t h[26]; Buf y = { 0 };
        bput(&y, "Creative Voice File\x1a", 20); l16(&y, 26); l16(&y, 0x010a); l16(&y, 0x1129); memcpy(h, y.b, 26);
        CHECK(c->probe(c, h, 26, NULL) > 0 && c->probe(c, h, 25, NULL) == 0 && c->probe(c, NULL, 26, NULL) == 0, "VOC probe: length");
        h[20] = 25; CHECK(c->probe(c, h, 26, NULL) == 0, "VOC probe: header size 25"); h[20] = 26; h[24] ^= 1; CHECK(c->probe(c, h, 26, NULL) == 0, "VOC probe: checksum"); h[24] ^= 1; h[0] = 'X'; CHECK(c->probe(c, h, 26, NULL) == 0, "VOC probe: signature");
        free(y.b);
    }
    {   /* ujemny przypadek: prefiks krotszy niz 26 bajtow z kodekiem wymuszonym po nazwie */
        size_t n; uint8_t b[40]; size_t i;
        for (n = 0; n <= 30; n++) {
            Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
            for (i = 0; i < sizeof b; i++) b[i] = (uint8_t)rnd();
            if (n >= 20) memcpy(b, "Creative Voice File\x1a", 20);
            if (n >= 26) { b[20] = 26; b[21] = 0; b[22] = 0x0a; b[23] = 0x01; b[24] = 0x29; b[25] = 0x11; }
            memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = n; s.seekable = (int)(n & 1); s.size_known = s.seekable;
            g_force_codec = "creative-voc-pcm"; r = open_src(&s, &m, &d); g_force_codec = NULL;
            CHECK(r != MAKTABASAUTI_OK && !d && s.closed == 0 && m.live == 0, "VOC with %zu bytes: must fail cleanly (%d)", n, (int)r);
        }
    }
    printf("block matrix: old and new agree everywhere (%ld accepted files)\n", g_agree);
}

/* ---- mutacje naglowkow: wszystko, co przyjmuje dawny adapter, przyjmuje modul z tym samym PCM (oba tryby) ---- */
static void test_mutations(const Voc *base, const char *name, int rounds) {
    long both = 0, only_new = 0, rej = 0; int i; uint8_t *b = (uint8_t *)malloc(base->n); static float oldf[16384], newf[16384];
    for (i = 0; i < rounds; i++) {
        size_t k, n = base->n; int mode;
        memcpy(b, base->b, base->n);
        for (k = 0; k < 1u + rnd() % 3u; k++) {
            const size_t at = (rnd() % 3 == 0) ? rnd() % (base->n < 200 ? base->n : 200) : (base->bstart[rnd() % base->nb] + rnd() % 8u); const unsigned how = rnd() % 4u;
            if (at >= base->n) continue;
            if (how == 0) b[at] = (uint8_t)rnd(); else if (how == 1) b[at] ^= (uint8_t)(1u << (rnd() & 7u)); else if (how == 2) b[at] = (rnd() & 1) ? 0xff : 0x00; else b[at]++;
        }
        if (i % 9 == 0) n = rnd() % (base->n + 1);
        for (mode = 0; mode < 2; mode++) {
            Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; SautiPcmInfo info; void *st; size_t got = 0;
            memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = n; s.seekable = mode == 0; s.size_known = mode == 0; s.max_chunk = mode ? 9 : 0;
            r = open_src(&s, &m, &d);
            memset(&info, 0, sizeof info); st = VOC_OPS->open(b, n, &info);
            if (st) {
                CHECK(r == MAKTABASAUTI_OK, "%s mutation (%s): the old adapter accepts, the module rejects (%d)", name, mode ? "non-seekable" : "seekable", (int)r);
                if (r == MAKTABASAUTI_OK) {
                    const size_t want = info.total_frames < 16384u / info.channels ? (size_t)info.total_frames : 16384u / info.channels; size_t g2;
                    maktabasauti_stream_info_t si; si.struct_size = sizeof si; (void)maktabasauti_decoder_get_info(d, &si);
                    CHECK(si.sample_rate == info.sample_rate && si.channels == info.channels, "%s mutation: parameters differ", name);
                    (void)drain(d, newf, info.channels, want, 300, &got); g2 = VOC_OPS->read(st, oldf, want);
                    CHECK(got == g2 && same(newf, oldf, g2 * info.channels), "%s mutation (%s): PCM differs (%zu vs %zu frames)", name, mode ? "non-seekable" : "seekable", got, g2);
                    both++;
                }
            } else if (r == MAKTABASAUTI_OK) only_new++; else rej++;
            if (st) VOC_OPS->close(st);
            if (r == MAKTABASAUTI_OK) { uint64_t act; (void)drain(d, newf, 1, 4096, 123, &got); (void)maktabasauti_decoder_seek(d, 3, MAKTABASAUTI_SEEK_EXACT, &act); (void)drain(d, newf, 1, 1000, 77, &got); maktabasauti_decoder_close(d); }
            else CHECK(!d && s.closed == 0, "%s mutation: failed open must leave the input with the caller", name);
            CHECK(m.live == 0 && m.bad == 0, "%s mutation: leak", name);
        }
    }
    printf("%s mutations: %d rounds, both accept %ld, only the module accepts %ld, rejected %ld\n", name, rounds, both, only_new, rej);
    free(b);
}
static void test_hostile_random(void) {
    size_t k; uint8_t b[300];
    for (k = 0; k < 4000; k++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; size_t i;
        for (i = 0; i < sizeof b; i++) b[i] = (uint8_t)rnd();
        memcpy(b, "Creative Voice File\x1a", 20); b[20] = 26; b[21] = 0; b[22] = 0x0a; b[23] = 0x01; b[24] = 0x29; b[25] = 0x11;
        if (k & 1) { b[26] = (uint8_t)(rnd() % 12); b[27] = (uint8_t)(rnd() % 40); b[28] = 0; b[29] = 0; }
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = (k % 5 == 0) ? rnd() % sizeof b : sizeof b; s.seekable = (int)(k & 2) != 0; s.size_known = s.seekable;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) { static float out[4096]; size_t got; uint64_t act; (void)maktabasauti_decoder_read(d, out, 500, MAKTABASAUTI_FORMAT_F32, &got); (void)maktabasauti_decoder_seek(d, 7, MAKTABASAUTI_SEEK_EXACT, &act); (void)maktabasauti_decoder_read(d, out, 500, MAKTABASAUTI_FORMAT_F32, &got); maktabasauti_decoder_close(d); }
        else CHECK(!d && s.closed == 0, "hostile %zu: failed open must leave the input with the caller", k);
        CHECK(m.live == 0 && m.bad == 0, "hostile %zu: leak", k);
    }
}

/* ---- Creative ADPCM: model niezalezny od modulu (jawne tablice zmian dla kazdej skali) ---- */
static const int M4[4][8] = { { 0, 1, 2, 3, 4, 5, 6, 7 }, { 1, 3, 5, 7, 9, 11, 13, 15 }, { 2, 6, 10, 14, 18, 22, 26, 30 }, { 4, 12, 20, 28, 36, 44, 52, 60 } };
static const int M3[5][4] = { { 0, 1, 2, 3 }, { 1, 3, 5, 7 }, { 2, 6, 10, 14 }, { 4, 12, 20, 28 }, { 8, 24, 40, 56 } };
static const int M2[6][2] = { { 0, 1 }, { 1, 3 }, { 2, 6 }, { 4, 12 }, { 8, 24 }, { 16, 48 } };
typedef struct { int v, s; } Model;
typedef struct { float *p; size_t n, cap; } Pcm;
static void ppush(Pcm *o, int v) { if (o->n == o->cap) { o->cap = o->cap * 2 + 256; o->p = (float *)realloc(o->p, o->cap * sizeof(float)); } o->p[o->n++] = ((float)v - 128.0f) / 128.0f; }
static void model_code(Model *m, unsigned codec, unsigned c, Pcm *o) {
    int d, neg, mag;
    if (codec == 1) { neg = c >> 3; mag = c & 7; d = M4[m->s][mag]; } else if (codec == 2) { neg = c >> 2; mag = c & 3; d = M3[m->s][mag]; } else { neg = c >> 1; mag = c & 1; d = M2[m->s][mag]; }
    m->v += neg ? -d : d; if (m->v < 0) m->v = 0; if (m->v > 255) m->v = 255;
    if (mag == 0) { if (m->s) m->s--; }
    else if (codec == 1) { if (mag >= 5 && m->s < 3) m->s++; } else if (codec == 2) { if (mag == 3 && m->s < 4) m->s++; } else if (m->s < 5) m->s++;
    ppush(o, m->v);
}
static void model_data(Model *m, unsigned codec, const uint8_t *b, size_t n, int start, Pcm *o) {
    size_t i = 0;
    if (start) { m->v = b[0]; m->s = 0; ppush(o, m->v); i = 1; }
    for (; i < n; i++) {
        if (codec == 1) { model_code(m, 1, b[i] / 16u, o); model_code(m, 1, b[i] % 16u, o); }
        else if (codec == 2) { model_code(m, 2, b[i] / 32u, o); model_code(m, 2, (b[i] / 4u) % 8u, o); model_code(m, 2, (b[i] % 4u) / 2u * 4u + b[i] % 2u, o); }
        else { model_code(m, 3, b[i] / 64u, o); model_code(m, 3, (b[i] / 16u) % 4u, o); model_code(m, 3, (b[i] / 4u) % 4u, o); model_code(m, 3, b[i] % 4u, o); }
    }
}
/* caly plik w obu trybach, potem seek i WOULD_BLOCK w kazdym wywolaniu wejscia */
static void check_pcm(const Buf *x, const Pcm *e, const char *what, int streamable, int lossless) {
    int mode; long at; float *out = (float *)malloc((e->n + 64) * sizeof(float)); uint64_t act; size_t got;
    for (mode = 0; mode < 6; mode++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; maktabasauti_stream_info_t info; int i; const int seekable = !(mode & 1);
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x->b; s.n = x->n; s.seekable = seekable; s.size_known = seekable; s.max_chunk = mode < 2 ? 0 : mode < 4 ? 1 : 7; s.block_mode = mode > 3 ? 3 : 0; s.rng = 99u + (uint32_t)mode;
        r = open_src(&s, &m, &d);
        if (!seekable && !streamable) { CHECK(r == MAKTABASAUTI_OK || r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "%s: streaming open %d", what, (int)r); if (d) { r = drain(d, out, 1, e->n + 64, 50, &got); CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE && same(out, e->p, got), "%s: a repeat in a stream: %d", what, (int)r); maktabasauti_decoder_close(d); } CHECK(!m.live, "leak"); continue; }
        CHECK(r == MAKTABASAUTI_OK, "%s mode %d: open %d", what, mode, (int)r); if (r != MAKTABASAUTI_OK) continue;
        info.struct_size = sizeof info; (void)maktabasauti_decoder_get_info(d, &info);
        CHECK(!(info.flags & MAKTABASAUTI_STREAM_LOSSLESS) == !lossless && !strcmp(info.codec_name, lossless ? "pcm" : "creative-adpcm") && (!seekable || info.total_frames == e->n), "%s mode %d: info (%llu vs %zu frames)", what, mode, (unsigned long long)info.total_frames, e->n);
        s.armed = 1; r = drain(d, out, 1, e->n + 64, 37 + (size_t)mode * 50, &got);
        CHECK(r == MAKTABASAUTI_EOF && got == e->n && same(out, e->p, got), "%s mode %d: end %d, %zu/%zu frames or PCM differs", what, mode, (int)r, got, e->n);
        for (i = 0; seekable && i < 120; i++) {
            const uint64_t t = i < 3 ? (uint64_t)i : rnd() % (e->n + 1); size_t want = 1 + rnd() % 90; if (want > e->n - t) want = (size_t)(e->n - t);
            r = maktabasauti_decoder_seek(d, t, MAKTABASAUTI_SEEK_EXACT, &act); CHECK(r == MAKTABASAUTI_OK && act == t, "%s seek %d", what, (int)r);
            if (want) { r = drain(d, out, 1, want, 41, &got); CHECK(r == MAKTABASAUTI_OK && got == want && same(out, e->p + t, got), "%s mode %d: after a seek to %llu: %d, %zu/%zu", what, mode, (unsigned long long)t, (int)r, got, want); }
        }
        maktabasauti_decoder_close(d); CHECK(!m.live && !m.bad, "%s mode %d: leak", what, mode);
    }
    for (at = 1; at <= 30; at++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x->b; s.n = x->n; s.seekable = !streamable || (at & 1); s.size_known = s.seekable; s.max_chunk = 11; s.block_mode = 1; s.block_at = at;
        r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "%s block %ld: open %d", what, at, (int)r); if (r != MAKTABASAUTI_OK) continue;
        if (s.seekable) (void)maktabasauti_decoder_seek(d, e->n / 2, MAKTABASAUTI_SEEK_EXACT, &act);
        s.armed = 1; s.calls = 0; r = drain(d, out, 1, e->n + 64, 19, &got);
        { const size_t t = s.seekable ? e->n / 2 : 0; CHECK(r == MAKTABASAUTI_EOF && got == e->n - t && same(out, e->p + t, got), "%s block %ld: %d, %zu frames", what, at, (int)r, got); }
        maktabasauti_decoder_close(d); CHECK(!m.live, "leak");
    }
    free(out);
}
static void hand(unsigned codec, const uint8_t *b, size_t n, const int *e, size_t ne) {
    Buf x = { 0 }; Pcm p = { 0 }; size_t i; char w[40]; voc_begin(&x); voc_hdr(&x, 1, (uint32_t)(2 + n)); b8(&x, 156); b8(&x, codec); bput(&x, b, n); b8(&x, 0);
    for (i = 0; i < ne; i++) ppush(&p, e[i]);
    snprintf(w, sizeof w, "by hand, codec %u", codec); check_pcm(&x, &p, w, 1, 0); free(x.b); free(p.p);
}
static void test_adpcm(void) {
    unsigned codec, kind, k;
    {   /* policzone recznie z opisu kodu: 100; +5 (skala 1); -11 (2); +30 (3); -60 (3); +4 (2); -2 (1) */
        static const uint8_t b4[] = { 100, 0x5d, 0x7f, 0x08 }; static const int e4[] = { 100, 105, 94, 124, 64, 68, 66 };
        /* 128; +3 (1), -7 (2), ostatni kod 2-bitowy 3 = -1 przy skali 2 = -6 (2); +14 (3), +28 (4), 0: +8 (3) */
        static const uint8_t b3[] = { 128, 0x7f, 0x6c }; static const int e3[] = { 128, 131, 124, 118, 132, 160, 168 };
        /* 10; +1 (1), -3 (2), +6 (3), -12 -> 2; potem +24 (5), +48 (5), -16 (4), +8 (3) */
        static const uint8_t b2[] = { 10, 0x77, 0x58 }; static const int e2[] = { 10, 11, 8, 14, 2, 26, 74, 58, 66 };
        hand(1, b4, sizeof b4, e4, 7); hand(2, b3, sizeof b3, e3, 7); hand(3, b2, sizeof b2, e2, 9);
    }
    for (codec = 1; codec <= 3; codec++) for (kind = 0; kind < 3; kind++) for (k = 0; k < 4; k++) {       /* naglowek: blok 1, 8+1, 9; ciag dalszy, cisza, znacznik, PCM, nowy poczatek */
        Buf x = { 0 }; Pcm e = { 0 }; Model m = { 0, 0 }; unsigned i; char w[60]; voc_begin(&x);
        for (i = 0; i < 9; i++) {
            const unsigned what = i == 0 ? 0u : rnd() % 7u; const size_t n = 1 + rnd() % 400; size_t at, j;
            if (what == 0) {
                if (kind == 0) { voc_hdr(&x, 1, (uint32_t)(2 + n)); b8(&x, 156); b8(&x, codec); }
                else if (kind == 1) { vt8(&x, 4, 65536u - 25600u, codec, 0); voc_hdr(&x, 1, (uint32_t)(2 + n)); b8(&x, 7); b8(&x, 0); }
                else { voc_hdr(&x, 9, (uint32_t)(12 + n)); l32(&x, 10000); b8(&x, codec == 1 ? 4 : codec == 2 ? 3 : 2); b8(&x, 1); l16(&x, codec); l32(&x, 0); }
                at = x.n; rbytes(&x, n); model_data(&m, codec, x.b + at, n, 1, &e);
            } else if (what < 4) { voc_hdr(&x, 2, (uint32_t)n); at = x.n; rbytes(&x, n); model_data(&m, codec, x.b + at, n, 0, &e); }
            else if (what == 4) { vt3(&x, 3, (unsigned)n - 1, 156); for (j = 0; j < n; j++) ppush(&e, 128); }
            else if (what == 5) vt5(&x, 5);
            else { voc_hdr(&x, 1, (uint32_t)(2 + n)); b8(&x, 156); b8(&x, 0); at = x.n; rbytes(&x, n); for (j = 0; j < n; j++) ppush(&e, x.b[at + j]); i = 0; }       /* po PCM blok 2 znaczy PCM: zaraz nowy poczatek ADPCM */
            if (what == 6 && e.n > 20000) break;
            if (what == 6) { const size_t n2 = 3 + rnd() % 50; voc_hdr(&x, 1, (uint32_t)(2 + n2)); b8(&x, 156); b8(&x, codec); at = x.n; rbytes(&x, n2); model_data(&m, codec, x.b + at, n2, 1, &e); i = 4; }
        }
        b8(&x, 0); snprintf(w, sizeof w, "adpcm codec %u header %u #%u", codec, kind, k); check_pcm(&x, &e, w, 1, 0);
        free(x.b); free(e.p);
    }
    for (codec = 1; codec <= 3; codec++) {                                                                  /* ucięcie: dokladnie tyle probek, ile daja obecne bajty */
        size_t cut; Buf x = { 0 }; static float out[400]; voc_begin(&x); voc_hdr(&x, 1, 42); b8(&x, 156); b8(&x, codec); rbytes(&x, 40);
        for (cut = 33; cut <= x.n; cut++) {
            int sk; for (sk = 0; sk < 2; sk++) {
                Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; size_t got = 0; Pcm e = { 0 }; Model md = { 0, 0 };
                memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = cut; s.seekable = sk; s.size_known = sk; model_data(&md, codec, x.b + 32, cut - 32, 1, &e);
                r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "codec %u cut %zu: open %d", codec, cut, (int)r); if (!d) { free(e.p); continue; }
                r = drain(d, out, 1, 400, 9, &got); CHECK(got == e.n && same(out, e.p, got) && r == (cut == x.n ? MAKTABASAUTI_EOF : MAKTABASAUTI_E_TRUNCATED), "codec %u cut %zu: %d, %zu/%zu frames", codec, cut, (int)r, got, e.n);
                maktabasauti_decoder_close(d); CHECK(!m.live, "leak"); free(e.p);
            }
        }
        free(x.b);
    }
    for (k = 0; k < 6; k++) {                                                                               /* odrzucane: stereo, zla liczba bitow w bloku 9, kodek 4 w bloku 8 */
        Buf x = { 0 }; static float out[64]; maktabasauti_result_t r; size_t fr; voc_begin(&x);
        if (k == 0) { vt8(&x, 4, 62536, 1, 1); vt1(&x, 156, 0, 8); } else if (k == 1) vt9(&x, 20, 10000, 4, 2, 1, 8); else if (k == 2) vt9(&x, 20, 10000, 8, 1, 1, 8);
        else if (k == 3) vt9(&x, 20, 10000, 3, 1, 3, 8); else if (k == 4) { vt8(&x, 4, 62536, 4, 0); vt1(&x, 156, 0, 8); } else vt9(&x, 20, 10000, 2, 1, 2, 8);
        b8(&x, 0); try_open_decode(x.b, x.n, (int)(k & 1), &r, &fr, out, 64); CHECK(r != MAKTABASAUTI_OK, "adpcm variant %u must be rejected", k); free(x.b);
    }
}
static void test_mixed(void) {       /* blok 2 ciagnie kodek ostatniego bloku danych: po PCM znaczy PCM, po ADPCM znaczy ADPCM (bloki 1 i 9) */
    unsigned kind;
    for (kind = 0; kind < 2; kind++) {
        Buf x = { 0 }; Pcm e = { 0 }; Model m = { 0, 0 }; size_t at, j; voc_begin(&x);
        voc_hdr(&x, 1, 12); b8(&x, 156); b8(&x, 1); at = x.n; rbytes(&x, 10); model_data(&m, 1, x.b + at, 10, 1, &e);
        if (kind) vt9(&x, 32, 10000, 8, 1, 0, 20); else vt1(&x, 156, 0, 20);
        for (j = 0; j < 20; j++) ppush(&e, x.b[x.n - 20 + j]);
        vt2(&x, 30); for (j = 0; j < 30; j++) ppush(&e, x.b[x.n - 30 + j]);
        b8(&x, 0); check_pcm(&x, &e, kind ? "ADPCM, PCM (block 9), continuation" : "ADPCM, PCM (block 1), continuation", 1, 0); free(x.b); free(e.p);
    }
}
/* G.711 w bloku 9 (kodeki 6 i 7): wszystkie 256 kodow, mono i stereo, ciag dalszy w bloku 2, powrot do PCM.  Model: wartosci progowe z tablic ITU-T G.711 wypisane recznie (poczatek i krok segmentu). */
static int law_model(unsigned law, unsigned c) {
    static const int a_base[8] = { 8, 264, 528, 1056, 2112, 4224, 8448, 16896 }, a_step[8] = { 16, 16, 32, 64, 128, 256, 512, 1024 };
    static const int u_base[8] = { 0, 132, 396, 924, 1980, 4092, 8316, 16764 }, u_step[8] = { 8, 16, 32, 64, 128, 256, 512, 1024 };
    const unsigned x = law == 6u ? c ^ 0x55u : 255u - c, seg = (x / 16u) % 8u, m = x % 16u;
    const int v = law == 6u ? a_base[seg] + (int)m * a_step[seg] : u_base[seg] + (int)m * u_step[seg];
    return (law == 6u) == (x >= 128u) ? v : -v;
}
static void test_law(void) {
    unsigned law, ch, c, mode;
    for (law = 6; law <= 7; law++) for (ch = 1; ch <= 2; ch++) for (mode = 0; mode < 2; mode++) {
        Buf x = { 0 }; static float e[1024], o[1400]; size_t n = 0, got = 0; Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; maktabasauti_stream_info_t info; char what[64];
        snprintf(what, sizeof what, "G.711 law %u, %u ch, %s", law, ch, mode ? "seekable" : "streaming");
        voc_begin(&x);
        voc_hdr(&x, 9, 12u + 256u); l32(&x, 8000); b8(&x, 8); b8(&x, ch); l16(&x, law); l32(&x, 0);
        for (c = 0; c < 256; c++) { b8(&x, c); e[n++] = (float)law_model(law, c) / 32768.0f; }
        voc_hdr(&x, 2, 256u);
        for (c = 0; c < 256; c++) { b8(&x, 255u - c); e[n++] = (float)law_model(law, 255u - c) / 32768.0f; }
        voc_hdr(&x, 9, 12u + 4u); l32(&x, 8000); b8(&x, 8); b8(&x, ch); l16(&x, 0); l32(&x, 0);
        for (c = 0; c < 4; c++) { b8(&x, 64u * c); e[n++] = ((float)(64 * (int)c) - 128.0f) / 128.0f; }
        voc_hdr(&x, 2, 4u);                                                                         /* po PCM blok 2 znaczy PCM, nie G.711 */
        for (c = 0; c < 4; c++) { b8(&x, 1u + c); e[n++] = ((float)(1 + (int)c) - 128.0f) / 128.0f; }
        b8(&x, 0);
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = (int)mode; s.size_known = (int)mode; s.max_chunk = 7;
        r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "%s: open %d", what, (int)r);
        if (d) {
            memset(&info, 0, sizeof info); info.struct_size = sizeof info; (void)maktabasauti_decoder_get_info(d, &info);
            CHECK(!strcmp(info.codec_name, law == 6u ? "g711-alaw" : "g711-ulaw") && !(info.flags & MAKTABASAUTI_STREAM_LOSSLESS), "%s: info %s", what, info.codec_name);
            r = drain(d, o, ch, sizeof o / sizeof o[0] / ch, 11, &got);
            CHECK(r == MAKTABASAUTI_EOF && got * ch == n && same(o, e, n), "%s: %d, %zu of %zu samples", what, (int)r, got * ch, n);
            if (mode) { uint64_t at = 0; r = maktabasauti_decoder_seek(d, 200 / ch, 0, &at); CHECK(r == MAKTABASAUTI_OK, "%s: seek %d", what, (int)r); r = drain(d, o, ch, sizeof o / sizeof o[0] / ch, 11, &got); CHECK(got * ch == n - 200 && same(o, e + 200, n - 200), "%s: after seek", what); }
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0 && m.bad == 0, "%s: leak", what); free(x.b);
    }
}
static void test_repeat(void) {
    static const unsigned counts[] = { 0, 1, 2, 7, 300, 0xffff }; unsigned c, adp;
    for (adp = 0; adp < 2; adp++) for (c = 0; c < 6; c++) {
        Buf x = { 0 }; Pcm e = { 0 }; Model m = { 0, 0 }; unsigned t; size_t a1, a2, j; char w[40]; const unsigned times = counts[c] == 0xffff ? 1u : counts[c] + 1u; voc_begin(&x);
        voc_hdr(&x, 1, 22); b8(&x, 156); b8(&x, adp); a1 = x.n; rbytes(&x, 20);
        if (adp) model_data(&m, 1, x.b + a1, 20, 1, &e); else for (j = 0; j < 20; j++) ppush(&e, x.b[a1 + j]);
        voc_hdr(&x, 6, 2); l16(&x, counts[c]); vt2(&x, 15); a2 = x.n - 15; vt3(&x, 3, 4, 156); vt4(&x, 2); voc_hdr(&x, 7, 0);
        for (t = 0; t < times; t++) { if (adp) model_data(&m, 1, x.b + a2, 15, 0, &e); else for (j = 0; j < 15; j++) ppush(&e, x.b[a2 + j]); for (j = 0; j < 5; j++) ppush(&e, 128); }
        vt2(&x, 9); if (adp) model_data(&m, 1, x.b + x.n - 9, 9, 0, &e); else for (j = 0; j < 9; j++) ppush(&e, x.b[x.n - 9 + j]);
        b8(&x, 0); snprintf(w, sizeof w, "repeat %u%s", counts[c], adp ? " adpcm" : ""); check_pcm(&x, &e, w, times == 1, !adp); free(x.b); free(e.p);
    }
    for (c = 0; c < 11; c++) {
        /* 0: dwie petle po kolei; 1: petla bez konca bloku; 2: pusta petla; 3: 65535 razy = za duzo czesci przy dwoch blokach... 4: tuz pod limitem; 5: zagniezdzona; 6: blok 7 z trescia; 7: blok 6 za dlugi; 8: dwa otwarcia, jedno zamkniecie;
         * 9: petla obejmuje pierwszy blok audio; 10: blok 8 z kodekiem 4, potem blok 9 */
        Buf x = { 0 }; static float out[200000]; maktabasauti_result_t r; size_t fr, want = 0; voc_begin(&x);
        if (c == 9) { voc_hdr(&x, 6, 2); l16(&x, 2); }
        vt1(&x, 156, 0, 1);
        if (c == 0) { voc_hdr(&x, 6, 2); l16(&x, 1); vt2(&x, 3); voc_hdr(&x, 7, 0); voc_hdr(&x, 6, 2); l16(&x, 2); vt2(&x, 5); voc_hdr(&x, 7, 0); want = 1 + 6 + 15; }
        if (c == 1) { voc_hdr(&x, 6, 2); l16(&x, 9); vt2(&x, 3); want = 4; }
        if (c == 2) { voc_hdr(&x, 6, 2); l16(&x, 60000); vt5(&x, 3); voc_hdr(&x, 7, 0); want = 1; }
        if (c == 3 || c == 4) { voc_hdr(&x, 6, 2); l16(&x, c == 3 ? 65534 : 65533); vt2(&x, 1); vt3(&x, 3, 0, 156); if (c == 3) vt2(&x, 1); voc_hdr(&x, 7, 0); want = c == 3 ? 0 : 1 + 2 * 65534; }
        if (c == 5) { voc_hdr(&x, 6, 2); l16(&x, 1); voc_hdr(&x, 6, 2); l16(&x, 1); vt2(&x, 1); voc_hdr(&x, 7, 0); voc_hdr(&x, 7, 0); }
        if (c == 6) { voc_hdr(&x, 6, 2); l16(&x, 1); vt2(&x, 1); voc_hdr(&x, 7, 1); b8(&x, 0); }
        if (c == 7) { voc_hdr(&x, 6, 3); l16(&x, 1); b8(&x, 0); voc_hdr(&x, 7, 0); }
        if (c == 8) { voc_hdr(&x, 6, 2); l16(&x, 1); voc_hdr(&x, 6, 2); l16(&x, 1); vt2(&x, 1); voc_hdr(&x, 7, 0); }
        if (c == 9) { voc_hdr(&x, 7, 0); want = 3; }
        if (c == 10) { vt8(&x, 4, 62536, 4, 0); vt9(&x, 16, 10000, 8, 1, 0, 4); }
        if (c == 9) { try_open_decode(x.b, x.n, 0, &r, &fr, out, 200000); CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "a repeat around the first block needs a seekable input (%d)", (int)r); }
        b8(&x, 0); try_open_decode(x.b, x.n, 1, &r, &fr, out, 200000);
        if (want) CHECK(r == MAKTABASAUTI_OK && fr == want, "repeat case %u: %d, %zu/%zu frames", c, (int)r, fr, want); else CHECK(r != MAKTABASAUTI_OK, "repeat case %u must be rejected", c);
        free(x.b);
    }
}
/* to samo nagranie w trzech kompresjach (fate-suite FFmpeg, creative/BBC_*BIT.VOC): kazde musi byc bliskie pozostalym */
static void test_real(void) {
    const char *dir = getenv("VOC_BBC"); static float pcm[3][200000]; size_t n[3] = { 0, 0, 0 }; unsigned k, j;
    if (!dir) return;
    for (k = 0; k < 3; k++) {
        char path[600]; FILE *f; static uint8_t b[1 << 17]; size_t len; maktabasauti_result_t r; snprintf(path, sizeof path, "%s/BBC_%uBIT.VOC", dir, 4 - k);
        f = fopen(path, "rb"); CHECK(f != NULL, "%s", path); if (!f) return;
        len = fread(b, 1, sizeof b, f); fclose(f); try_open_decode(b, len, 1, &r, &n[k], pcm[k], 200000); CHECK(r == MAKTABASAUTI_OK && n[k] > 1000, "%s: %d", path, (int)r);
    }
    for (k = 0; k < 3; k++) for (j = k + 1; j < 3; j++) {
        const size_t len = n[k] < n[j] ? n[k] : n[j]; size_t i; double a = 0, b = 0, ab = 0, e = 0;
        for (i = 0; i < len; i++) { a += pcm[k][i] * pcm[k][i]; b += pcm[j][i] * pcm[j][i]; ab += pcm[k][i] * pcm[j][i]; e += (pcm[k][i] - pcm[j][i]) * (pcm[k][i] - pcm[j][i]); }
        printf("BBC %u vs %u bit: %zu / %zu frames, correlation %.4f, level ratio %.3f, SNR %.1f dB\n", 4 - k, 4 - j, n[k], n[j], ab / sqrt(a * b), sqrt(b / a), 10 * log10(a / e));
        /* zmierzone: 0,95 / 0,87 / 0,91 (2 bity sa z natury najgorsze); kazdy sprawdzony sasiedni wariant progow i skal daje najwyzej 0,57 */
        CHECK(ab / sqrt(a * b) > 0.85 && sqrt(b / a) > 0.85 && sqrt(b / a) < 1.15, "the same recording must come out alike");
    }
}

int main(void) {
    static Voc cases[24]; static char names[24][48]; size_t nc = 0, i; unsigned mode, term, k;
    for (mode = 0; mode < 4; mode++) for (term = 0; term < 2; term++) for (k = 0; k < 3; k++) {
        const unsigned nblocks = k == 0 ? 1u : (k == 1 ? 4u : 12u);
        cases[nc] = make_voc(mode, (int)term, nblocks);
        snprintf(names[nc], sizeof names[nc], "voc mode%u %s %u block%s", mode, term ? "terminated" : "unterminated", nblocks, nblocks == 1 ? "" : "s");
        nc++;
    }
    for (i = 0; i < nc; i++) {
        Voc *c = &cases[i]; Ref ref = reference_bytes(c->b, c->n);
        printf("%s: %zu bytes, %zu frames x %zu ch @ %u Hz\n", names[i], c->n, ref.frames, ref.ch, ref.rate);
        CHECK(ref.frames == c->frames && ref.ch == c->ch, "%s: the model disagrees with the old adapter (%zu vs %llu frames)", names[i], ref.frames, (unsigned long long)c->frames);
        test_inputs(c, &ref, names[i]);
        test_block_sweep(c, &ref, names[i]);
        test_open_block(c, &ref, names[i]);
        test_seek(c, &ref, names[i]);
        test_truncation(c, &ref, names[i]);
        test_mutations(c, names[i], 80);
        free(ref.pcm);
    }
    test_block_matrix(); test_block_limit(); test_parts(); test_unsupported_blocks(); test_adpcm(); test_mixed(); test_law(); test_repeat(); test_real(); test_memory(); test_hostile_random();
    for (i = 0; i < nc; i++) free(cases[i].b);
    printf("VOC streaming: %s (%d failures)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
