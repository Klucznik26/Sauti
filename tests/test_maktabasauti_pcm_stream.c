/* MaktabaSauti: STRUMIENIOWE dekodery WAV i AIFF (modul maktabasauti_pcm, src/decoders/modern/maktabasauti_pcm.c).
 *
 * Wzorzec PCM to dawne adaptery z calym buforem (sauti_decoder_wav_ops / sauti_decoder_aiff_ops) na tych samych bajtach.  Pliki sa generowane (WAV 8/16/24/32 bit, 1..8 kanalow, WAVE_FORMAT_EXTENSIBLE,
 * chunki LIST i o nieparzystym rozmiarze przed danymi, fmt za danymi; AIFF 8/16/24/32 bit, mono/stereo, AIFF-C NONE/sowt, COMM za SSND, przesuniecie SSND), wiec test nie zalezy od plikow uzytkownika.
 *   1. PCM bit w bit jak wzorzec: wejscie przewijalne ze znanym rozmiarem, nieprzewijalne bez rozmiaru, odczyty po 1/7 bajtow, losowe E_WOULD_BLOCK; dlugosc z naglowka, takze bez rozmiaru wejscia;
 *   2. E_WOULD_BLOCK w KAZDYM numerze wywolania wejscia (takze przy otwarciu): nic nie ginie;
 *   3. seek dokladny (losowe cele, 0, koniec, do tylu i do przodu), reset, seek poza koniec = E_OUT_OF_RANGE bez zmiany stanu;
 *   4. urwane dane na KAZDEJ dlugosci: ramki sprzed ucięcia identyczne z wzorcem, potem E_TRUNCATED; urwany naglowek = czysty blad;
 *   5. fmt/COMM za danymi: wejscie nieprzewijalne = E_NOT_SEEKABLE, bez zuzycia wejscia; duzy chunk przed danymi dziala bez seek;
 *   6. WAV zapisany strumieniowo (rozmiary 0 / 0xFFFFFFFF), WAV float 32/64 bit (NaN/Inf -> 0), pamiec: ~100 MB bez rozmiaru, szczyt < 64 KiB;
 *   7. mutacje naglowka: wszystko, co przyjmuje dawny adapter, przyjmuje tez modul i daje ten sam PCM; wrogie naglowki = czysty blad, bez wycieku.
 *   8. WAVE_FORMAT_EXTENSIBLE dwChannelMask: publikowana, gdy liczba bitow = liczba kanalow; maska 0 i niezgodna liczba bitow = nieokreslone;
 *      PCM bez przestawiania kanalow; zwykly fmt (takze 18-bajtowy) i AIFF zostaja przy ukladzie domyslnym.
 *   9. wValidBitsPerSample: PCM calkowity zeruje dolne bity kontenera (wyrownanie do lewej, skala kontenera); float i G.711 bez maski.
 *      bits_per_sample WAV = precyzja; AIFF zostaje 0.
 *  10. chunk fact: niezerowa liczba ramek skraca data, a przy nieznanej dlugosci data sama ja ustala. Zero, fact krotszy niz 4 bajty
 *      i fact dluzszy niz dane nie wydluzaja. Fact za data (gdy fmt jest wczesniej) nie jest czytany. PCM probek bez zmian.
 *  11. RF64 i BW64: ds64 podaje 64-bitowe rozmiary (0xFFFFFFFF) i sampleCount jak fact. Bez ds64 plik odpada. RIFF bez ds64
 *      przy 0xFFFFFFFF zostaje strumieniem. Pole 32-bitowe data, gdy nie jest 0xFFFFFFFF, wygrywa z dataSize. */
#define _POSIX_C_SOURCE 200809L
#include "maktabasauti/maktabasauti.h"
#include "maktabasauti/maktabasauti_codec.h"
#include "sauti_decoder_aiff.h"
#include "sauti_decoder_wav.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s -- ", __FILE__, __LINE__, #c); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); g_failures++; } } while (0)

typedef struct { size_t live, peak; long bad; size_t fail_size; } Mem;
typedef struct { size_t n; size_t pad[3]; } Hdr;
static void *MAKTABASAUTI_CALL h_alloc(void *u, size_t n) { Mem *m = (Mem *)u; if (m->fail_size && n >= m->fail_size) return NULL; Hdr *h = (Hdr *)malloc(sizeof(Hdr) + n); if (!h) return NULL; h->n = n; m->live += n; if (m->live > m->peak) m->peak = m->live; return h + 1; }
static void MAKTABASAUTI_CALL h_free(void *u, void *p) { Mem *m = (Mem *)u; Hdr *h; if (!p) { m->bad++; return; } h = (Hdr *)p - 1; m->live -= h->n; free(h); }

typedef struct {
    const uint8_t *data; size_t n, pos; int seekable, size_known; size_t max_chunk;
    int block_mode; long block_at, calls; uint32_t rng; int armed, closed;
    const uint8_t *gen; size_t gen_len, gen_hdr; uint64_t gen_total, gen_done; long seeks, fail_seek_at;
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
    s->seeks++; if (s->fail_seek_at && s->seeks == s->fail_seek_at) return MAKTABASAUTI_E_IO;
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
static void l64(Buf *x, uint64_t v) { l32(x, (uint32_t)v); l32(x, (uint32_t)(v >> 32)); }
static void bb16(Buf *x, unsigned v) { b8(x, (v >> 8) & 255u); b8(x, v & 255u); }
static void bb32(Buf *x, uint32_t v) { bb16(x, v >> 16); bb16(x, v & 0xffffu); }
static void tag(Buf *x, const char *t) { bput(x, t, 4); }
static void rbytes(Buf *x, size_t n) { size_t i; for (i = 0; i < n; i++) b8(x, rnd()); }
static void patch32le(Buf *x, size_t at, uint32_t v) { x->b[at] = (uint8_t)v; x->b[at + 1] = (uint8_t)(v >> 8); x->b[at + 2] = (uint8_t)(v >> 16); x->b[at + 3] = (uint8_t)(v >> 24); }
static void patch64le(Buf *x, size_t at, uint64_t v) { patch32le(x, at, (uint32_t)v); patch32le(x, at + 4, (uint32_t)(v >> 32)); }
static void patch32be(Buf *x, size_t at, uint32_t v) { x->b[at] = (uint8_t)(v >> 24); x->b[at + 1] = (uint8_t)(v >> 16); x->b[at + 2] = (uint8_t)(v >> 8); x->b[at + 3] = (uint8_t)v; }

typedef struct { uint8_t *b; size_t n, data_off; unsigned ch, fb; uint64_t frames; int needs_seek; int aiff; const SautiDecoderOps *ops; } File;
typedef struct { unsigned ch, bits; uint32_t rate; uint32_t frames; size_t list_bytes; int odd_chunk, fmt_after, ext, trailing; } WavOpt;
static File make_wav(const WavOpt *o) {
    Buf x = { 0 }; File f; const unsigned fb = o->ch * (o->bits / 8u); const size_t data = (size_t)o->frames * fb;
    tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE");
    if (!o->fmt_after) {
        tag(&x, "fmt "); l32(&x, o->ext ? 40u : 16u); l16(&x, o->ext ? 0xfffeu : 1u); l16(&x, o->ch); l32(&x, o->rate); l32(&x, o->rate * fb); l16(&x, fb); l16(&x, o->bits);
        if (o->ext) { static const uint8_t g[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 }; l16(&x, 22); l16(&x, o->bits); l32(&x, 3); l16(&x, 1); l16(&x, 0); bput(&x, g, 12); }
    }
    if (o->list_bytes) { tag(&x, "LIST"); l32(&x, (uint32_t)o->list_bytes); rbytes(&x, o->list_bytes); if (o->list_bytes & 1u) b8(&x, 0); }
    if (o->odd_chunk) { tag(&x, "junk"); l32(&x, 5); rbytes(&x, 5); b8(&x, 0); }
    tag(&x, "data"); l32(&x, (uint32_t)data); f.data_off = x.n; rbytes(&x, data);
    if (data & 1u) b8(&x, 0);
    if (o->fmt_after) { tag(&x, "fmt "); l32(&x, 16); l16(&x, 1); l16(&x, o->ch); l32(&x, o->rate); l32(&x, o->rate * fb); l16(&x, fb); l16(&x, o->bits); }
    if (o->trailing) { tag(&x, "LIST"); l32(&x, 11); rbytes(&x, 11); b8(&x, 0); }
    patch32le(&x, 4, (uint32_t)(x.n - 8u));
    f.b = x.b; f.n = x.n; f.ch = o->ch; f.fb = fb; f.frames = o->frames; f.needs_seek = o->fmt_after; f.aiff = 0; f.ops = &sauti_decoder_wav_ops;
    return f;
}
static void put_ext80(Buf *x, uint32_t rate) {
    unsigned e = 31u; uint64_t mant;
    while (!((rate >> e) & 1u)) e--;
    mant = (uint64_t)rate << (63u - e);
    bb16(x, 16383u + e); bb32(x, (uint32_t)(mant >> 32)); bb32(x, (uint32_t)mant);
}
typedef struct { unsigned ch, bits; uint32_t rate, frames; int aifc, sowt, comm_after, offset, trailing; } AiffOpt;
static File make_aiff(const AiffOpt *o) {
    Buf x = { 0 }; File f; const unsigned w = o->bits / 8u, fb = o->ch * w; const size_t data = (size_t)o->frames * fb; const size_t comm = o->aifc ? 24u : 18u, ssnd = 8u + (size_t)o->offset + data;
    size_t k;
    tag(&x, "FORM"); bb32(&x, 0); tag(&x, o->aifc ? "AIFC" : "AIFF");
    for (k = 0; k < 2; k++) {
        const int do_comm = o->comm_after ? (k == 1) : (k == 0);
        if (do_comm) {
            tag(&x, "COMM"); bb32(&x, (uint32_t)comm); bb16(&x, o->ch); bb32(&x, o->frames); bb16(&x, o->bits); put_ext80(&x, o->rate);
            if (o->aifc) { tag(&x, o->sowt ? "sowt" : "NONE"); b8(&x, 0); b8(&x, 0); }
        } else {
            tag(&x, "SSND"); bb32(&x, (uint32_t)ssnd); bb32(&x, (uint32_t)o->offset); bb32(&x, 0); rbytes(&x, (size_t)o->offset); f.data_off = x.n; rbytes(&x, data);
            if (ssnd & 1u) b8(&x, 0);
        }
    }
    if (o->trailing) { tag(&x, "ANNO"); bb32(&x, 7); rbytes(&x, 7); b8(&x, 0); }
    patch32be(&x, 4, (uint32_t)(x.n - 8u));
    f.b = x.b; f.n = x.n; f.ch = o->ch; f.fb = fb; f.frames = o->frames; f.needs_seek = o->comm_after; f.aiff = 1; f.ops = &sauti_decoder_aiff_ops;
    return f;
}

typedef struct { float *pcm; size_t frames, ch; uint32_t rate; } Ref;
static Ref reference(const File *f) {
    Ref r; SautiPcmInfo info; void *st; size_t got = 0, cap, g;
    memset(&info, 0, sizeof info);
    st = f->ops->open(f->b, f->n, &info);
    assert(st); r.ch = info.channels; r.rate = info.sample_rate; cap = (size_t)info.total_frames;
    r.pcm = (float *)malloc(cap * r.ch * sizeof(float) + 16);
    while ((g = f->ops->read(st, r.pcm + got * r.ch, cap - got > 4096 ? 4096 : cap - got)) > 0) got += g;
    assert(got == cap); r.frames = got;
    f->ops->close(st);
    return r;
}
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

static void test_inputs(const File *f, const Ref *ref, const char *name) {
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
        if (f->needs_seek && !cfg[i].seekable) {                                       /* fmt / COMM za danymi: nie da sie bez cofniecia */
            CHECK(r == MAKTABASAUTI_E_NOT_SEEKABLE && !d && s.closed == 0 && m.live == 0, "%s %s: header after the data on a non-seekable input must be E_NOT_SEEKABLE (%d)", name, cfg[i].what, (int)r);
            if (f->n > 30000) CHECK(s.pos < f->n / 2, "%s %s: the failed open consumed %zu of %zu bytes (must stop at the data chunk)", name, cfg[i].what, s.pos, f->n);
            continue;
        }
        CHECK(r == MAKTABASAUTI_OK, "%s %s: open failed (%d)", name, cfg[i].what, (int)r);
        if (r != MAKTABASAUTI_OK) continue;
        s.armed = 1;
        info.struct_size = sizeof info; CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK, "info");
        CHECK(info.sample_rate == ref->rate && info.channels == ref->ch, "%s %s: stream parameters differ", name, cfg[i].what);
        CHECK(info.total_frames == (ref->frames ? ref->frames : MAKTABASAUTI_UNKNOWN_LENGTH), "%s %s: length %llu vs %zu", name, cfg[i].what, (unsigned long long)info.total_frames, ref->frames);
        CHECK((info.flags & MAKTABASAUTI_STREAM_LOSSLESS) != 0 && strcmp(info.codec_name, "pcm") == 0 && strcmp(info.container_name, f->aiff ? "aiff" : "wav") == 0, "%s %s: names/flags", name, cfg[i].what);
        if (!cfg[i].seekable) {
            CHECK(!(info.flags & MAKTABASAUTI_STREAM_SEEKABLE), "%s %s: must not claim to be seekable", name, cfg[i].what);
            CHECK(maktabasauti_decoder_seek(d, 0, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_NOT_SEEKABLE, "seek on non-seekable");
            CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_E_NOT_SEEKABLE, "reset on non-seekable");
        }
        out = (float *)malloc((ref->frames + 4096) * ref->ch * sizeof(float));
        rr = drain(d, out, ref->ch, ref->frames + 4096, 333 + i * 41, &got);
        CHECK(rr == MAKTABASAUTI_EOF && got == ref->frames && same(out, ref->pcm, got * ref->ch), "%s %s: end %d, %zu/%zu frames or PCM differs", name, cfg[i].what, (int)rr, got, ref->frames);
        free(out); maktabasauti_decoder_close(d);
        CHECK(s.closed == 1 && m.live == 0 && m.bad == 0, "%s %s: closed=%d live=%zu bad=%ld", name, cfg[i].what, s.closed, m.live, m.bad);
    }
}
/* E_WOULD_BLOCK w kazdym numerze wywolania wejscia po otwarciu: nic nie ginie (otwarcie przy wejsciu nieprzewijalnym nie jest wznawialne: patrz test_open_block) */
static void test_block_sweep(const File *f, const Ref *ref, const char *name) {
    long at;
    if (f->needs_seek) return;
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
/* E_WOULD_BLOCK podczas otwarcia (wejscie przewijalne: host cofa wejscie, ponowienie dziala; naglowek jest czytany z prefiksu przez peek) */
static void test_open_block(const File *f, const Ref *ref, const char *name) {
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
static void test_seek(const File *f, const Ref *ref, const char *name) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; float *buf = (float *)malloc(2000 * ref->ch * sizeof(float)); size_t i; uint64_t act; maktabasauti_result_t r;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
    if (!ref->frames) { free(buf); return; }
    s.data = f->b; s.n = f->n; s.seekable = 1; s.size_known = 1;
    r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "%s seek: open", name); if (r != MAKTABASAUTI_OK) { free(buf); return; }
    for (i = 0; i < 200; i++) {
        uint64_t target = i == 0 ? 0 : i == 1 ? ref->frames : i == 2 ? ref->frames - 1 : (rnd() % (ref->frames + 1)); size_t want = 1500, got = 0, avail;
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
      (void)maktabasauti_decoder_tell(d, &after); CHECK(before == after, "%s: a failed seek must not change the position (%llu -> %llu)", name, (unsigned long long)before, (unsigned long long)after); }
    CHECK(maktabasauti_decoder_reset(d) == MAKTABASAUTI_OK, "%s reset", name);
    { size_t got = 0; r = maktabasauti_decoder_read(d, buf, 100 < ref->frames ? 100 : ref->frames, MAKTABASAUTI_FORMAT_F32, &got); CHECK((r == MAKTABASAUTI_OK) && same(buf, ref->pcm, got * ref->ch), "%s after reset", name); }
    maktabasauti_decoder_close(d); free(buf);
    CHECK(m.live == 0, "%s seek: leak", name);
}
/* ucięcie na kazdej dlugosci (tylko pliki z fmt/COMM przed danymi): naglowek ucięty = czysty blad; potem ramki sprzed ucięcia i E_TRUNCATED, gdy brakuje danych */
static void test_truncation(const File *f, const Ref *ref, const char *name) {
    size_t cut; float *out; if (f->needs_seek) return;
    out = (float *)malloc((ref->frames + 4096) * ref->ch * sizeof(float));
    for (cut = 0; cut <= f->n; cut += (cut < f->data_off + 40 || cut + 80 > f->n) ? 1u : 1u + rnd() % 97u) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; size_t got = 0, expect; maktabasauti_result_t r, rr;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f->b; s.n = cut; s.seekable = (int)(cut & 1); s.size_known = (cut % 4) == 0 || (cut % 4) == 1; s.max_chunk = (cut % 3) ? 0 : 5;
        r = open_src(&s, &m, &d);
        if (cut < f->data_off) { CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "%s cut %zu: a cut header must fail cleanly with E_UNSUPPORTED_FORMAT (%d)", name, cut, (int)r); continue; }
        CHECK(r == MAKTABASAUTI_OK, "%s cut %zu: open (%d)", name, cut, (int)r);
        if (r != MAKTABASAUTI_OK) continue;
        expect = (cut - f->data_off) / f->fb; if (expect > ref->frames) expect = (size_t)ref->frames;
        rr = drain(d, out, ref->ch, ref->frames + 4096, 211, &got);
        CHECK(got == expect && rr == (expect == ref->frames ? MAKTABASAUTI_EOF : MAKTABASAUTI_E_TRUNCATED) && same(out, ref->pcm, got * ref->ch), "%s cut %zu: end %d, %zu/%zu frames", name, cut, (int)rr, got, expect);
        if (rr == MAKTABASAUTI_E_TRUNCATED) {
            size_t g2 = 0; maktabasauti_result_t r2 = maktabasauti_decoder_read(d, out, 10, MAKTABASAUTI_FORMAT_F32, &g2);
            CHECK(r2 == MAKTABASAUTI_E_TRUNCATED && g2 == 0, "%s cut %zu: E_TRUNCATED must be sticky (%d)", name, cut, (int)r2);
            if (s.seekable && ref->frames >= 3) {                                                                 /* seek czysci blad lepki: ramki sprzed ucięcia znowu czytelne */
                uint64_t act; size_t g3 = 0; maktabasauti_result_t r3 = maktabasauti_decoder_seek(d, 0, MAKTABASAUTI_SEEK_EXACT, &act);
                CHECK(r3 == MAKTABASAUTI_OK, "%s cut %zu: seek after E_TRUNCATED (%d)", name, cut, (int)r3);
                if (expect >= 2) { r3 = maktabasauti_decoder_read(d, out, 2, MAKTABASAUTI_FORMAT_F32, &g3); CHECK(r3 == MAKTABASAUTI_OK && g3 == 2 && same(out, ref->pcm, 2 * ref->ch), "%s cut %zu: read after seek past a sticky E_TRUNCATED (%d, %zu)", name, cut, (int)r3, g3); }
            }
        }
        maktabasauti_decoder_close(d);
        CHECK(m.live == 0 && s.closed == 1, "%s cut %zu: leak or close count %d", name, cut, s.closed);
    }
    free(out);
}

/* ---- WAV zapisany strumieniowo i float ---- */
static File wav_with_sizes(const File *src, uint32_t riff, uint32_t data) { File f = *src; f.b = (uint8_t *)malloc(src->n + 1); memcpy(f.b, src->b, src->n); patch32le(&(Buf){ f.b, f.n, f.n }, 4, riff); patch32le(&(Buf){ f.b, f.n, f.n }, 40, data); return f; }
static void test_placeholder(void) {
    const WavOpt o = { 2, 16, 22050, 5000, 0, 0, 0, 0, 0 }; size_t variant;
    for (variant = 0; variant < 5; variant++) {
        /* 0: oba 0xFFFFFFFF, 1: oba 0, 2: RIFF prawdziwy + data 0xFFFFFFFF (niespojne: odrzucone jak dawniej), 3: RIFF 0xFFFFFFFF + data prawdziwy, 4: jak 0, ale z jednym zbednym bajtem na koncu */
        File g = make_wav(&o), f; Ref ref = reference(&g); const uint32_t real_riff = (uint32_t)(g.n - 8u), real_data = 5000u * 4u; size_t pass; const int bounded = variant == 3;
        f = wav_with_sizes(&g, variant == 1 || variant == 4 ? 0u : variant == 2 ? real_riff : 0xffffffffu, variant == 1 || variant == 4 ? 0u : variant == 3 ? real_data : 0xffffffffu);
        if (variant == 4) { f.b = (uint8_t *)realloc(f.b, f.n + 1); f.b[f.n++] = 0x55; }
        for (pass = 0; pass < 4; pass++) {                                                           /* 0: nieprzewijalne bez rozmiaru, 1: z rozmiarem, 2: przewijalne z rozmiarem, 3: przewijalne bez rozmiaru */
            Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; float *out; size_t got = 0; maktabasauti_result_t r, rr; uint64_t act;
            memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
            s.data = f.b; s.n = f.n; s.seekable = pass >= 2; s.size_known = pass == 1 || pass == 2; s.max_chunk = 17;
            r = open_src(&s, &m, &d);
            if (variant == 2) { CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "placeholder 2/%zu: an inconsistent data size must be rejected (%d)", pass, (int)r); continue; }
            CHECK(r == MAKTABASAUTI_OK, "placeholder %zu/%zu: open (%d)", variant, pass, (int)r);
            if (r != MAKTABASAUTI_OK) continue;
            info.struct_size = sizeof info; (void)maktabasauti_decoder_get_info(d, &info);
            CHECK(info.total_frames == (((pass == 1 || pass == 2) || bounded) ? ref.frames : MAKTABASAUTI_UNKNOWN_LENGTH), "placeholder %zu/%zu: length %llu", variant, pass, (unsigned long long)info.total_frames);
            out = (float *)malloc((ref.frames + 4096) * ref.ch * sizeof(float));
            rr = drain(d, out, ref.ch, ref.frames + 4096, 401, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == ref.frames && same(out, ref.pcm, got * ref.ch), "placeholder %zu/%zu: end %d, %zu/%zu frames", variant, pass, (int)rr, got, ref.frames);
            if (pass >= 2) { r = maktabasauti_decoder_seek(d, 1234, MAKTABASAUTI_SEEK_EXACT, &act); CHECK(r == MAKTABASAUTI_OK && act == 1234, "placeholder seek"); got = 0; (void)maktabasauti_decoder_read(d, out, 50, MAKTABASAUTI_FORMAT_F32, &got); CHECK(got == 50 && same(out, ref.pcm + 1234 * ref.ch, 50 * ref.ch), "placeholder PCM after seek"); }
            free(out); maktabasauti_decoder_close(d);
            CHECK(m.live == 0, "placeholder: leak");
        }
        free(ref.pcm); free(f.b); free(g.b);
    }
}
static File make_float_wav(unsigned bits, unsigned ch, unsigned frames, int ext, float *expect) {
    Buf x = { 0 }; File f; const unsigned w = bits / 8u, fb = ch * w; size_t i;
    tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE"); tag(&x, "fmt "); l32(&x, ext ? 40u : 16u); l16(&x, ext ? 0xfffeu : 3u); l16(&x, ch); l32(&x, 48000); l32(&x, 48000 * fb); l16(&x, fb); l16(&x, bits);
    if (ext) { static const uint8_t g[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 }; l16(&x, 22); l16(&x, bits); l32(&x, 3); l16(&x, 3); l16(&x, 0); bput(&x, g, 12); }
    tag(&x, "data"); l32(&x, frames * fb); f.data_off = x.n;
    for (i = 0; i < (size_t)frames * ch; i++) {
        float v = (float)((int)(rnd() % 20001u) - 10000) / 7000.0f;
        if (i % 11 == 3) v = NAN;
        else if (i % 13 == 5) v = INFINITY;
        else if (i % 17 == 7) v = -INFINITY;
        expect[i] = isfinite(v) ? v : 0.0f;
        if (bits == 32) { uint32_t u; memcpy(&u, &v, 4); l32(&x, u); } else { double dv = v; uint64_t u; memcpy(&u, &dv, 8); l32(&x, (uint32_t)u); l32(&x, (uint32_t)(u >> 32)); }
    }
    patch32le(&x, 4, (uint32_t)(x.n - 8u));
    f.b = x.b; f.n = x.n; f.ch = ch; f.fb = fb; f.frames = frames; f.needs_seek = 0; f.aiff = 0; f.ops = NULL;
    return f;
}
static void test_float(void) {
    unsigned bits, ch, ext;
    for (bits = 32; bits <= 64; bits += 32) for (ch = 1; ch <= 3; ch += 2) for (ext = 0; ext < 2; ext++) {
        static float expect[3 * 2000], out[3 * 2000 + 64]; File f = make_float_wav(bits, ch, 2000, (int)ext, expect);
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; size_t got = 0; maktabasauti_result_t r, rr; SautiPcmInfo info; void *st;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f.b; s.n = f.n; s.max_chunk = 29;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_OK, "float %u/%u/%u: open (%d)", bits, ch, ext, (int)r);
        if (r == MAKTABASAUTI_OK) {
            rr = drain(d, out, ch, 2000 + 32, 311, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == 2000 && same(out, expect, 2000 * ch), "float %u/%u/%u: end %d, %zu frames or PCM differs", bits, ch, ext, (int)rr, got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "float: leak");
        memset(&info, 0, sizeof info); st = sauti_decoder_wav_ops.open(f.b, f.n, &info);
        CHECK(st == NULL, "the old adapter rejects float WAV (documented difference); if it ever accepts it, this test must compare against it");
        if (st) sauti_decoder_wav_ops.close(st);
        free(f.b);
    }
}

/* ---- duzy chunk przed danymi, wiele chunkow, pamiec ---- */
static void test_big_chunk(void) {
    const WavOpt o = { 2, 16, 44100, 3000, 9001, 1, 0, 0, 1 }, ob = { 2, 16, 44100, 3000, 40001, 1, 0, 0, 1 }; const AiffOpt a = { 2, 16, 44100, 3000, 0, 0, 0, 0, 1 }; File f[3]; size_t k, cfg;
    f[0] = make_wav(&o); f[1] = make_aiff(&a); f[2] = make_wav(&ob);   /* f[2]: LIST dluzszy niz okno czytnika (16 KiB), wiec seek naprawde dociera do wejscia */
    { Buf x = { 0 }; /* WAV: 300 malych chunkow przed danymi */
      const File w = make_wav(&(WavOpt){ 1, 8, 8000, 900, 0, 0, 0, 0, 0 }); size_t i; tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE"); bput(&x, w.b + 12, 24);
      for (i = 0; i < 300; i++) { tag(&x, "junk"); l32(&x, 3); rbytes(&x, 3); b8(&x, 0); }
      tag(&x, "data"); l32(&x, 900); rbytes(&x, 900); patch32le(&x, 4, (uint32_t)(x.n - 8u));
      free(f[0].b); f[0].b = x.b; f[0].n = x.n; f[0].data_off = x.n - 900u; f[0].ch = 1; f[0].fb = 1; f[0].frames = 900; free(w.b); }
    for (k = 0; k < 3; k++) {
        Ref ref = reference(&f[k]);
        for (cfg = 0; cfg < 3; cfg++) {
            Src s; Mem m; maktabasauti_decoder_t *d = NULL; float *out; size_t got = 0; maktabasauti_result_t r, rr;
            memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f[k].b; s.n = f[k].n; s.seekable = cfg == 2; s.size_known = cfg != 0; s.max_chunk = cfg == 1 ? 13 : 0;
            if (cfg == 2) {                                                                                      /* blad seek w czasie otwarcia (seek poza oknem czytnika dociera do wejscia) */
                long at;
                for (at = 1; at <= 3; at++) {
                    Src s2; Mem m2; maktabasauti_decoder_t *d2 = NULL; maktabasauti_result_t r2;
                    memset(&s2, 0, sizeof s2); memset(&m2, 0, sizeof m2); s2.data = f[k].b; s2.n = f[k].n; s2.seekable = 1; s2.size_known = 1; s2.fail_seek_at = at;
                    r2 = open_src(&s2, &m2, &d2);
                    if (r2 == MAKTABASAUTI_OK) { maktabasauti_decoder_close(d2); CHECK(s2.seeks < at, "big chunk %zu: seek #%ld failed but the open succeeded", k, at); }
                    else CHECK(!d2 && s2.closed == 0 && m2.live == 0, "big chunk %zu: seek failure #%ld must leave the input with the caller", k, at);
                    if (at == 1 && k == 2) CHECK(s2.seeks >= 1, "big chunk %zu: the file is expected to need at least one seek during the open (%ld)", k, s2.seeks);
                }
            }
            r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "big chunk %zu/%zu: open (%d)", k, cfg, (int)r); if (r != MAKTABASAUTI_OK) continue;
            out = (float *)malloc((ref.frames + 4096) * ref.ch * sizeof(float));
            rr = drain(d, out, ref.ch, ref.frames + 4096, 500, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == ref.frames && same(out, ref.pcm, got * ref.ch), "big chunk %zu/%zu: end %d, %zu/%zu frames or PCM differs", k, cfg, (int)rr, got, ref.frames);
            free(out); maktabasauti_decoder_close(d); CHECK(m.live == 0, "big chunk: leak");
        }
        free(ref.pcm); free(f[k].b);
    }
}
static void test_memory(void) {
    const WavOpt o = { 1, 16, 44100, 0, 0, 0, 0, 0, 0 }; File f = make_wav(&o); Buf cyc = { 0 }; Src s; Mem m; maktabasauti_decoder_t *d = NULL; static float out[4096]; size_t got, total = 0, i; maktabasauti_result_t r;
    patch32le(&(Buf){ f.b, f.n, f.n }, 4, 0xffffffffu); patch32le(&(Buf){ f.b, f.n, f.n }, 40, 0xffffffffu);
    bput(&cyc, f.b, f.n); for (i = 0; i < 1000; i++) b8(&cyc, rnd()); free(f.b);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m);
    s.gen = cyc.b; s.gen_len = cyc.n; s.gen_hdr = 44; s.gen_total = (uint64_t)100 << 20; s.max_chunk = 4096; s.n = cyc.n;
    r = open_src(&s, &m, &d); CHECK(r == MAKTABASAUTI_OK, "generator: open (%d)", (int)r);
    if (r == MAKTABASAUTI_OK) {
        for (;;) { r = maktabasauti_decoder_read(d, out, 4096, MAKTABASAUTI_FORMAT_F32, &got); if (r != MAKTABASAUTI_OK) { CHECK(r == MAKTABASAUTI_EOF, "generator: code %d", (int)r); break; } total += got; }
        CHECK(total > 50000000u, "generator: decoded only %zu frames", total);
        CHECK(m.peak < 65536u, "generator: memory peak %zu bytes for an unbounded source", m.peak);
        maktabasauti_decoder_close(d);
    }
    CHECK(m.live == 0, "generator: leak");
    free(cyc.b);
}


/* ---- macierz naglowkow: dla plikow o cechach granicznych modul przyjmuje dokladnie to, co dawny adapter (przewijalne wejscie ze znanym rozmiarem) ---- */
static int old_accepts(const File *f) { SautiPcmInfo info; void *st; memset(&info, 0, sizeof info); st = f->ops->open(f->b, f->n, &info); if (st) f->ops->close(st); return st != NULL; }
static int new_accepts(const File *f) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f->b; s.n = f->n; s.seekable = 1; s.size_known = 1;
    r = open_src(&s, &m, &d); if (r == MAKTABASAUTI_OK) maktabasauti_decoder_close(d);
    CHECK(m.live == 0 && (r == MAKTABASAUTI_OK || (!d && s.closed == 0)), "matrix: leak or input taken after a failed open");
    return r == MAKTABASAUTI_OK;
}
static void put_ext80_raw(Buf *x, unsigned exp, uint64_t mant) { bb16(x, exp); bb32(x, (uint32_t)(mant >> 32)); bb32(x, (uint32_t)mant); }
static void put_ext80_double(Buf *x, double v) { int e; const double m = frexp(v, &e); put_ext80_raw(x, (unsigned)(e - 1 + 16383), (uint64_t)ldexp(m, 64)); }
/* AIFF-C fl32 / fl64: Apple, IEEE 754, starszy bajt pierwszy.  Stary adapter i modul daja te same probki. */
static Buf aifc_float_file(const char *comp, unsigned bits, unsigned ch, unsigned frames, const uint8_t *pcm, size_t pcm_n) {
    Buf x = { 0 };
    tag(&x, "FORM"); bb32(&x, 0); tag(&x, "AIFC");
    tag(&x, "COMM"); bb32(&x, 24); bb16(&x, ch); bb32(&x, frames); bb16(&x, bits); put_ext80_double(&x, 44100.0);
    tag(&x, comp); b8(&x, 0); b8(&x, 0);
    tag(&x, "SSND"); bb32(&x, (uint32_t)(8u + pcm_n)); bb32(&x, 0); bb32(&x, 0);
    if (pcm_n) bput(&x, pcm, pcm_n);
    if (pcm_n & 1u) b8(&x, 0);
    patch32be(&x, 4, (uint32_t)(x.n - 8u));
    return x;
}
static void test_aiff_float(void) {
    static const uint8_t f32[12] = { 0x3f, 0x80, 0, 0, 0xbf, 0, 0, 0, 0x7f, 0xc0, 0, 0 };
    static const uint8_t st[16] = { 0x3f, 0x80, 0, 0, 0xbf, 0x80, 0, 0, 0x3e, 0x80, 0, 0, 0x7f, 0x80, 0, 0 };
    static const uint8_t f64[8] = { 0x3f, 0xf0, 0, 0, 0, 0, 0, 0 };
    Buf x; Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; float out[4]; size_t got = 0; SautiPcmInfo oi; void *stt; uint64_t act;
    x = aifc_float_file("fl32", 32, 1, 3, f32, sizeof f32);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1;
    CHECK(open_src(&s, &m, &d) == MAKTABASAUTI_OK, "aiff fl32 open");
    if (d) {
        info.struct_size = sizeof info; (void)maktabasauti_decoder_get_info(d, &info);
        CHECK(info.sample_rate == 44100 && info.channels == 1 && info.total_frames == 3 && (info.flags & MAKTABASAUTI_STREAM_LOSSLESS) && strcmp(info.codec_name, "pcm") == 0, "aiff fl32 info");
        CHECK(maktabasauti_decoder_read(d, out, 3, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 3 && out[0] == 1.0f && out[1] == -0.5f && out[2] == 0.0f, "aiff fl32 samples");
        CHECK(maktabasauti_decoder_seek(d, 1, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_OK && act == 1, "aiff fl32 seek");
        CHECK(maktabasauti_decoder_read(d, out, 1, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 1 && out[0] == -0.5f, "aiff fl32 after seek");
        maktabasauti_decoder_close(d); d = NULL;
    }
    memset(&oi, 0, sizeof oi); stt = sauti_decoder_aiff_ops.open(x.b, x.n, &oi);
    CHECK(stt && oi.total_frames == 3 && sauti_decoder_aiff_ops.read(stt, out, 3) == 3 && out[0] == 1.0f && out[1] == -0.5f && out[2] == 0.0f, "aiff fl32 old adapter");
    if (stt) sauti_decoder_aiff_ops.close(stt);
    free(x.b);
    x = aifc_float_file("fl32", 32, 2, 2, st, sizeof st);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) == MAKTABASAUTI_OK, "aiff fl32 stereo open");
    if (d) {
        CHECK(maktabasauti_decoder_read(d, out, 2, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 2 && out[0] == 1.0f && out[1] == -1.0f && out[2] == 0.25f && out[3] == 0.0f, "aiff fl32 stereo");
        maktabasauti_decoder_close(d);
    }
    memset(&oi, 0, sizeof oi); stt = sauti_decoder_aiff_ops.open(x.b, x.n, &oi);
    CHECK(stt && sauti_decoder_aiff_ops.read(stt, out, 2) == 2 && out[0] == 1.0f && out[1] == -1.0f && out[2] == 0.25f && out[3] == 0.0f, "aiff fl32 stereo old");
    if (stt) sauti_decoder_aiff_ops.close(stt);
    free(x.b);
    x = aifc_float_file("fl64", 64, 1, 1, f64, sizeof f64);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) == MAKTABASAUTI_OK, "aiff fl64 open");
    if (d) {
        CHECK(maktabasauti_decoder_read(d, out, 1, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 1 && out[0] == 1.0f, "aiff fl64 sample");
        maktabasauti_decoder_close(d);
    }
    memset(&oi, 0, sizeof oi); stt = sauti_decoder_aiff_ops.open(x.b, x.n, &oi);
    CHECK(stt && sauti_decoder_aiff_ops.read(stt, out, 1) == 1 && out[0] == 1.0f, "aiff fl64 old");
    if (stt) sauti_decoder_aiff_ops.close(stt);
    free(x.b);
    x = aifc_float_file("FL32", 32, 1, 1, f32, 4);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "FL32 refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "FL32 old refused");
    free(x.b);
    x = aifc_float_file("fl32", 16, 1, 1, f32, 4);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "fl32 sampleSize 16 refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "fl32 sampleSize 16 old refused");
    free(x.b);
    x = aifc_float_file("fl64", 32, 1, 1, f32, 4);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "fl64 sampleSize 32 refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "fl64 sampleSize 32 old refused");
    free(x.b);
    CHECK(m.live == 0, "aiff float leak");
}
/* AIFF-C "raw " (Apple): 8 bit offset-binary, 128 = cisza.  Oba dekodery.  twos / in24 zostaja odmowione. */
static void test_aiff_raw(void) {
    static const uint8_t mono[4] = { 0x80, 0xff, 0x00, 0x81 };
    static const uint8_t st[4] = { 0x80, 0x00, 0xff, 0xc0 };
    Buf x; Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; float out[4]; size_t got = 0; SautiPcmInfo oi; void *stt; uint64_t act;
    const float m0 = 0.0f, m1 = 127.0f / 128.0f, m2 = -1.0f, m3 = 1.0f / 128.0f, s3 = 0.5f;
    x = aifc_float_file("raw ", 8, 1, 4, mono, sizeof mono);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1;
    CHECK(open_src(&s, &m, &d) == MAKTABASAUTI_OK, "aiff raw open");
    if (d) {
        info.struct_size = sizeof info; (void)maktabasauti_decoder_get_info(d, &info);
        CHECK(info.sample_rate == 44100 && info.channels == 1 && info.total_frames == 4 && (info.flags & MAKTABASAUTI_STREAM_LOSSLESS) && strcmp(info.codec_name, "pcm") == 0, "aiff raw info");
        CHECK(maktabasauti_decoder_read(d, out, 4, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 4 && out[0] == m0 && out[1] == m1 && out[2] == m2 && out[3] == m3, "aiff raw samples");
        CHECK(maktabasauti_decoder_seek(d, 2, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_OK && act == 2, "aiff raw seek");
        CHECK(maktabasauti_decoder_read(d, out, 1, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 1 && out[0] == m2, "aiff raw after seek");
        maktabasauti_decoder_close(d); d = NULL;
    }
    memset(&oi, 0, sizeof oi); stt = sauti_decoder_aiff_ops.open(x.b, x.n, &oi);
    CHECK(stt && oi.total_frames == 4 && sauti_decoder_aiff_ops.read(stt, out, 4) == 4 && out[0] == m0 && out[1] == m1 && out[2] == m2 && out[3] == m3, "aiff raw old adapter");
    if (stt) sauti_decoder_aiff_ops.close(stt);
    free(x.b);
    x = aifc_float_file("raw ", 8, 2, 2, st, sizeof st);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) == MAKTABASAUTI_OK, "aiff raw stereo open");
    if (d) {
        CHECK(maktabasauti_decoder_read(d, out, 2, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK && got == 2 && out[0] == m0 && out[1] == m2 && out[2] == m1 && out[3] == s3, "aiff raw stereo");
        maktabasauti_decoder_close(d);
    }
    memset(&oi, 0, sizeof oi); stt = sauti_decoder_aiff_ops.open(x.b, x.n, &oi);
    CHECK(stt && sauti_decoder_aiff_ops.read(stt, out, 2) == 2 && out[0] == m0 && out[1] == m2 && out[2] == m1 && out[3] == s3, "aiff raw stereo old");
    if (stt) sauti_decoder_aiff_ops.close(stt);
    free(x.b);
    x = aifc_float_file("RAW ", 8, 1, 1, mono, 1);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "RAW refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "RAW old refused");
    free(x.b);
    x = aifc_float_file("raw ", 16, 1, 1, mono, 1);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "raw sampleSize 16 refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "raw sampleSize 16 old refused");
    free(x.b);
    x = aifc_float_file("twos", 16, 1, 1, mono, 2);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "twos refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "twos old refused");
    free(x.b);
    x = aifc_float_file("in24", 24, 1, 1, mono, 3);
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1; d = NULL;
    CHECK(open_src(&s, &m, &d) != MAKTABASAUTI_OK && !d, "in24 refused");
    memset(&oi, 0, sizeof oi); CHECK(sauti_decoder_aiff_ops.open(x.b, x.n, &oi) == NULL, "in24 old refused");
    free(x.b);
    CHECK(m.live == 0, "aiff raw leak");
}
/* wzorzec = dawny adapter: oba przyjmuja albo oba odrzucaja; gdy oba przyjmuja i `compare`, PCM tez jest ten sam */
static void agree_on(const File *f, const char *what, int compare, long *agree) {
    const int o1 = old_accepts(f), n1 = new_accepts(f);
    CHECK(o1 == n1, "%s: old %d, module %d", what, o1, n1);
    if (o1 && n1 && compare) {
        Ref ref = reference(f); Src s; Mem m; maktabasauti_decoder_t *d = NULL; size_t got = 0; float *out = (float *)malloc((ref.frames + 64) * ref.ch * sizeof(float));
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f->b; s.n = f->n; s.seekable = 1; s.size_known = 1;
        if (open_src(&s, &m, &d) == MAKTABASAUTI_OK) { (void)drain(d, out, ref.ch, ref.frames + 64, 100, &got); CHECK(got == ref.frames && same(out, ref.pcm, got * ref.ch), "%s: PCM differs", what); maktabasauti_decoder_close(d); }
        free(out); free(ref.pcm);
    }
    if (o1) (*agree)++;
}
static void wav_fmt_chunk(Buf *x, unsigned size, unsigned format, unsigned ch, uint32_t rate, unsigned bits) {
    tag(x, "fmt "); l32(x, size); l16(x, format); l16(x, ch); l32(x, rate); l32(x, rate * ch * (bits / 8u)); l16(x, ch * (bits / 8u)); l16(x, bits);
}
static File wav_variant(unsigned v) {
    Buf x = { 0 }; File f; static const uint8_t g[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 }; const size_t data = 32; unsigned valid = 16, cb = 22, rsv = 0, fsz = 40;
    tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE");
    if (v == 0) wav_fmt_chunk(&x, 16, 1, 2, 44100, 16);                                          /* dwa fmt przed danymi */
    if (v == 1) { tag(&x, "fmt "); l32(&x, 15); l16(&x, 1); l16(&x, 2); l32(&x, 44100); l32(&x, 176400); l16(&x, 4); b8(&x, 16); b8(&x, 0); }
    else if (v >= 2 && v <= 7) {
        if (v == 4) valid = 0;
        else if (v == 5) valid = 17;
        else if (v == 7) cb = 21;
        else if (v == 6) fsz = 16;
        else rsv = v;
        wav_fmt_chunk(&x, fsz, 0xfffeu, 2, 44100, 16);
        if (fsz == 40) { l16(&x, cb); l16(&x, valid); l32(&x, 3); l16(&x, 1); b8(&x, rsv == 2 ? 7 : 0); b8(&x, rsv == 3 ? 7 : 0); bput(&x, g, 12); }
    } else if (v == 8) wav_fmt_chunk(&x, 16, 1, 2, 44100, 16);
    else if (v == 9) { /* data, data, fmt: pierwszy data wygrywa */ tag(&x, "data"); l32(&x, 32); rbytes(&x, 32); tag(&x, "data"); l32(&x, 32); rbytes(&x, 32); wav_fmt_chunk(&x, 16, 1, 2, 44100, 16); }
    else wav_fmt_chunk(&x, 16, 1, 2, 44100, 16);
    if (v != 9) { tag(&x, "data"); l32(&x, (uint32_t)data); rbytes(&x, data); }
    f.data_off = 0; f.b = x.b; f.n = x.n; f.ops = &sauti_decoder_wav_ops;
    patch32le(&x, 4, (uint32_t)(x.n - 8u)); f.b = x.b;
    return f;
}
static File aiff_variant(unsigned v, double rate, unsigned exp_override, uint64_t mant_override, int raw_rate) {
    Buf x = { 0 }; File f; const unsigned frames = v == 6 ? 0u : 10u, fb = 4u; size_t data = (size_t)frames * fb; int aifc = v == 2; size_t comm = aifc ? 24u : 18u, ssnd = 8u + data;
    const uint32_t off = 0;
    if (v == 1) comm = 17u;
    else if (v == 2) comm = 21u;
    else if (v == 3) ssnd = 7u;
    else if (v == 4) ssnd = 8u + data + 1000u;
    tag(&x, "FORM"); bb32(&x, 0); tag(&x, aifc ? "AIFC" : "AIFF");
    if (v == 7) { tag(&x, "APPL"); bb32(&x, 5); rbytes(&x, 5); b8(&x, 0); }
    if (v != 8 && v != 10) {
        const unsigned reps = v == 9 ? 2u : 1u; unsigned k;
        for (k = 0; k < reps; k++) {
            tag(&x, "COMM"); bb32(&x, (uint32_t)comm); bb16(&x, 2); bb32(&x, frames); bb16(&x, 16);
            if (raw_rate == 1) put_ext80_raw(&x, exp_override, mant_override); else put_ext80_double(&x, rate);
            if (comm == 17u) { x.n -= 1; }                                                                   /* ciało o 1 bajt krótsze */
            if (aifc && comm >= 22u) { tag(&x, "NONE"); b8(&x, 0); b8(&x, 0); }
            if (aifc && comm == 21u) bput(&x, "NON", 3);
            if (comm & 1u) b8(&x, 0);
        }
    }
    {   const unsigned reps = v == 10 ? 2u : 1u; unsigned k;
        for (k = 0; k < reps; k++) {
            const size_t actual = v == 4 ? 8u + data : ssnd; size_t written = 4;                           /* v4: rozmiar w naglowku wiekszy niz tresc */
            tag(&x, "SSND"); bb32(&x, (uint32_t)ssnd); bb32(&x, v == 5 ? (uint32_t)(ssnd + 8u) : off);
            if (actual >= 8u) { bb32(&x, 0); written = 8; }
            while (written < actual) { b8(&x, rnd()); written++; }
            if (actual & 1u) b8(&x, 0);
        }
    }
    if (v == 8 || v == 10) { tag(&x, "COMM"); bb32(&x, 18); bb16(&x, 2); bb32(&x, frames); bb16(&x, 16); if (raw_rate == 1) put_ext80_raw(&x, exp_override, mant_override); else put_ext80_double(&x, rate); }
    patch32be(&x, 4, (uint32_t)(x.n - 8u));
    f.b = x.b; f.n = x.n; f.data_off = 0; f.ops = &sauti_decoder_aiff_ops;
    return f;
}
static void test_header_matrix(void) {
    static const unsigned chs[] = { 0, 1, 2, 31, 32, 33 }, bitsv[] = { 0, 7, 8, 12, 16, 24, 32, 40 }; static const uint32_t rates[] = { 0, 1, 44100 };
    static const uint32_t arates[] = { 0, 500, 999, 1000, 1001, 44100, 383999, 384000, 384001, 1000000 }; static const unsigned achs[] = { 0, 1, 2, 3 }, abits[] = { 0, 8, 12, 16, 24, 32, 33 };
    size_t a, b, c, d, e; long agree = 0; unsigned v;
    static unsigned char two_ch[sizeof abits / sizeof *abits][sizeof arates / sizeof *arates][4][3];
    for (a = 0; a < sizeof chs / sizeof *chs; a++) for (b = 0; b < sizeof bitsv / sizeof *bitsv; b++) for (c = 0; c < 3; c++) for (d = 0; d < 2; d++) for (e = 0; e < 4; e++) {
        const unsigned ch = chs[a], bits = bitsv[b]; File f; Buf x = { 0 }; const unsigned good_align = ch * (bits / 8u), align = good_align + d; const size_t data = (good_align ? good_align : 8u) * 4u + (e == 1 ? 1u : 0u);
        char what[96];
        tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE"); tag(&x, "fmt "); l32(&x, 16); l16(&x, 1); l16(&x, ch); l32(&x, rates[c]); l32(&x, rates[c] * good_align); l16(&x, align); l16(&x, bits);
        tag(&x, "data"); l32(&x, (uint32_t)data); f.data_off = x.n; rbytes(&x, data); patch32le(&x, 4, e == 3 ? 2u : (uint32_t)(x.n - 8u - (e == 2 ? 4u : 0u)));
        f.b = x.b; f.n = x.n; f.ops = &sauti_decoder_wav_ops;
        snprintf(what, sizeof what, "WAV matrix ch=%u bits=%u rate=%u align=%u data=%zu variant=%zu", ch, bits, (unsigned)rates[c], align, data, e);
        agree_on(&f, what, 0, &agree);
        free(x.b);
    }
    for (v = 0; v <= 9; v++) { File f = wav_variant(v); char what[48]; snprintf(what, sizeof what, "WAV variant %u", v); agree_on(&f, what, v == 8 || v == 9, &agree); free(f.b); }
    for (a = 0; a < sizeof achs / sizeof *achs; a++) for (b = 0; b < sizeof abits / sizeof *abits; b++) for (c = 0; c < sizeof arates / sizeof *arates; c++) for (d = 0; d < 4; d++) for (e = 0; e < 3; e++) {
        const unsigned ch = achs[a], bits = abits[b]; File f; Buf x = { 0 }; const int aifc = d & 1; const unsigned fb = ch * (bits / 8u); const uint32_t frames = 10u; char what[96];
        const size_t base = (size_t)frames * fb, data = base - (e == 1 && base ? 1u : 0u) + (e == 2 ? (size_t)fb : 0u); uint32_t off = (d & 2) ? 1u : 0u;
        tag(&x, "FORM"); bb32(&x, 0); tag(&x, aifc ? "AIFC" : "AIFF");
        tag(&x, "COMM"); bb32(&x, aifc ? 24u : 18u); bb16(&x, ch); bb32(&x, frames); bb16(&x, bits);
        if (arates[c]) put_ext80_double(&x, (double)arates[c]); else { size_t z; for (z = 0; z < 10; z++) b8(&x, 0); }
        if (aifc) { tag(&x, (d & 2) ? "fl32" : "NONE"); b8(&x, 0); b8(&x, 0); }
        tag(&x, "SSND"); bb32(&x, (uint32_t)(8u + off + data)); bb32(&x, off); bb32(&x, 0); rbytes(&x, off + data); if ((8u + off + data) & 1u) b8(&x, 0);
        patch32be(&x, 4, (uint32_t)(x.n - 8u));
        f.b = x.b; f.n = x.n; f.ops = &sauti_decoder_aiff_ops;
        snprintf(what, sizeof what, "AIFF matrix ch=%u bits=%u rate=%u kind=%zu data-case=%zu", ch, bits, (unsigned)arates[c], d, e);
        if (ch <= 2u) {
            agree_on(&f, what, 0, &agree);
            if (ch == 2u) two_ch[b][c][d][e] = (unsigned char)new_accepts(&f);
        } else {
            /* wiecej niz 2 kanaly (od 3bef5b6f): dawny adapter odmawia zawsze (1-2 kanaly), modul przyjmuje dokladnie to, co przyjal dla tego samego naglowka z 2 kanalami */
            const int o1 = old_accepts(&f), n1 = new_accepts(&f);
            CHECK(!o1 && n1 == two_ch[b][c][d][e], "%s: old %d (expected 0), module %d (2-channel twin %d)", what, o1, n1, two_ch[b][c][d][e]);
        }
        free(x.b);
    }
    for (v = 0; v <= 10; v++) { File f = aiff_variant(v, 44100.0, 0, 0, 0); char what[48]; snprintf(what, sizeof what, "AIFF variant %u", v); agree_on(&f, what, v == 0 || v == 7 || v == 8, &agree); free(f.b); }
    {   static const double nonint[] = { 44100.5, 44100.005, 44100.02, 44099.996, 8000.25 }; size_t i;
        for (i = 0; i < sizeof nonint / sizeof *nonint; i++) { File f = aiff_variant(0, nonint[i], 0, 0, 0); char what[64]; snprintf(what, sizeof what, "AIFF rate %.3f", nonint[i]); agree_on(&f, what, 1, &agree); free(f.b); }
        {   static const struct { unsigned exp; uint64_t mant; } raw[] = { { 0x400e, UINT64_C(0xac44000000000000) }, { 0xc00e, UINT64_C(0xac44000000000000) }, { 0x400e, UINT64_C(0x2c44000000000000) }, { 0, UINT64_C(0xac44000000000000) }, { 0x7fff, UINT64_C(0xac44000000000000) }, { 0x7ffe, UINT64_C(0xac44000000000000) }, { 0x400e, UINT64_C(0xac44000000000001) } };
            for (i = 0; i < sizeof raw / sizeof *raw; i++) { File f = aiff_variant(0, 0.0, raw[i].exp, raw[i].mant, 1); char what[64]; snprintf(what, sizeof what, "AIFF raw rate %zu", i); agree_on(&f, what, 1, &agree); free(f.b); }
        }
    }
    printf("header matrix: old and new agree everywhere (%ld accepted files)\n", agree);
}

/* wejscia o dlugosci 0..11 bajtow z kodekiem wymuszonym po nazwie (sonda jest pomijana, wiec open dostaje krotki prefiks): czysty blad, bez czytania niezainicjowanych bajtow */
static void test_tiny_and_probe(void) {
    static const char *const codecs[] = { "wav", "aiff" }; size_t c, n; uint8_t b[16];
    extern const maktabasauti_codec_t maktabasauti_pcm_wav_desc, maktabasauti_pcm_aiff_desc;
    for (c = 0; c < 2; c++) for (n = 0; n <= 14; n++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; size_t i;
        for (i = 0; i < sizeof b; i++) b[i] = (uint8_t)rnd();
        if (n >= 4) memcpy(b, c == 0 ? "RIFF" : "FORM", 4);
        if (n >= 12) memcpy(b + 8, c == 0 ? "WAVE" : "AIFF", 4);
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = n; s.seekable = (int)(n & 1); s.size_known = s.seekable;
        g_force_codec = codecs[c]; r = open_src(&s, &m, &d); g_force_codec = NULL;
        CHECK(r != MAKTABASAUTI_OK && !d && s.closed == 0 && m.live == 0, "%s with %zu bytes: must fail cleanly (%d)", codecs[c], n, (int)r);
    }
    {   const maktabasauti_codec_t *w = &maktabasauti_pcm_wav_desc, *a = &maktabasauti_pcm_aiff_desc; static const uint8_t riff_avi[13] = "RIFF\0\0\0\0AVI ", riff_wave[13] = "RIFF\0\0\0\0WAVE", form_8svx[13] = "FORM\0\0\0\0" "8SVX", form_aiff[13] = "FORM\0\0\0\0" "AIFF", form_aifc[13] = "FORM\0\0\0\0" "AIFC";
        CHECK(w->probe(w, riff_wave, 12, NULL) > 0 && w->probe(w, riff_wave, 11, NULL) == 0 && w->probe(w, riff_avi, 12, NULL) == 0 && w->probe(w, form_aiff, 12, NULL) == 0 && w->probe(w, NULL, 12, NULL) == 0, "WAV probe");
        {   static const uint8_t rf64[12] = { 'R','F','6','4', 0xff,0xff,0xff,0xff, 'W','A','V','E' }, bw64[12] = { 'B','W','6','4', 0xff,0xff,0xff,0xff, 'W','A','V','E' }, rf_avi[12] = { 'R','F','6','4', 0xff,0xff,0xff,0xff, 'A','V','I',' ' };
            CHECK(w->probe(w, rf64, 12, NULL) > 0 && w->probe(w, bw64, 12, NULL) > 0 && w->probe(w, rf64, 11, NULL) == 0 && w->probe(w, rf_avi, 12, NULL) == 0, "RF64/BW64 probe"); }
        CHECK(a->probe(a, form_aiff, 12, NULL) > 0 && a->probe(a, form_aifc, 12, NULL) > 0 && a->probe(a, form_aiff, 11, NULL) == 0 && a->probe(a, form_8svx, 12, NULL) == 0 && a->probe(a, riff_wave, 12, NULL) == 0, "AIFF probe");
    }
}
/* blad seek w czasie otwarcia: czysty blad, wejscie zostaje u wywolujacego */
static void test_open_seek_failure(const File *f, const char *name) {
    long at;
    for (at = 1; at <= 4; at++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f->b; s.n = f->n; s.seekable = 1; s.size_known = 1; s.fail_seek_at = at;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) { maktabasauti_decoder_close(d); CHECK(s.seeks < at, "%s: seek #%ld failed but the open succeeded", name, at); }
        else CHECK(!d && s.closed == 0 && m.live == 0, "%s: seek failure #%ld must leave the input with the caller", name, at);
    }
}

/* ---- mutacje i wrogie naglowki ---- */
static void try_open(const File *f, const uint8_t *bytes, size_t n, int seekable, long *acc_both, long *acc_new_only, long *rej) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; SautiPcmInfo info; void *st; static float out[8192], oldf[8192]; size_t got = 0;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = bytes; s.n = n; s.seekable = seekable; s.size_known = seekable; s.max_chunk = seekable ? 0 : 9;
    r = open_src(&s, &m, &d);
    memset(&info, 0, sizeof info); st = f->ops->open(bytes, n, &info);
    if (seekable && st) {                                                                          /* wszystko, co przyjmuje dawny adapter, przyjmuje modul z tym samym PCM */
        CHECK(r == MAKTABASAUTI_OK, "mutation: the old adapter accepts, the module rejects (%d)", (int)r);
        if (r == MAKTABASAUTI_OK) {
            const size_t want = info.channels && info.total_frames ? (size_t)(8192 / info.channels) : 0; size_t g2;
            maktabasauti_stream_info_t si; si.struct_size = sizeof si; (void)maktabasauti_decoder_get_info(d, &si);
            CHECK(si.sample_rate == info.sample_rate && si.channels == info.channels, "mutation: parameters differ");
            if (want) { (void)drain(d, out, info.channels, want, 300, &got); g2 = f->ops->read(st, oldf, want); CHECK(got >= g2 && same(out, oldf, g2 * info.channels), "mutation: PCM differs"); }
            (*acc_both)++;
        }
    } else if (r == MAKTABASAUTI_OK) (*acc_new_only)++; else (*rej)++;
    if (st) f->ops->close(st);
    if (r == MAKTABASAUTI_OK) {
        uint64_t act; (void)drain(d, out, 1, 4096, 123, &got); (void)maktabasauti_decoder_seek(d, 3, MAKTABASAUTI_SEEK_EXACT, &act); (void)drain(d, out, 1, 1000, 77, &got); maktabasauti_decoder_close(d);
    } else CHECK(!d && s.closed == 0, "mutation: failed open must leave the input with the caller");
    CHECK(m.live == 0 && m.bad == 0, "mutation: leak");
}
static void test_mutations(const File *base, size_t hdr_len, const char *name, int rounds) {
    long both = 0, only_new = 0, rej = 0; int i; uint8_t *b = (uint8_t *)malloc(base->n);
    for (i = 0; i < rounds; i++) {
        size_t k, n = base->n;
        memcpy(b, base->b, base->n);
        for (k = 0; k < 1u + rnd() % 3u; k++) {
            const size_t at = rnd() % hdr_len; const unsigned how = rnd() % 4u;
            if (how == 0) b[at] = (uint8_t)rnd(); else if (how == 1) b[at] ^= (uint8_t)(1u << (rnd() & 7u)); else if (how == 2) b[at] = (rnd() & 1) ? 0xff : 0x00; else b[at]++;
        }
        if (i % 7 == 0) n = rnd() % (base->n + 1);
        try_open(base, b, n, (i & 1), &both, &only_new, &rej);
    }
    printf("%s mutations: %d rounds, both accept %ld, only the module accepts %ld, rejected %ld\n", name, rounds, both, only_new, rej);
    free(b);
}
static void test_hostile_random(void) {
    size_t k; uint8_t b[300];
    for (k = 0; k < 4000; k++) {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; size_t i;
        for (i = 0; i < sizeof b; i++) b[i] = (uint8_t)rnd();
        if (k & 1) { memcpy(b, "RIFF", 4); memcpy(b + 8, "WAVEfmt ", 8); b[16] = 16 + (uint8_t)(rnd() % 30) * (rnd() & 1); b[17] = b[18] = b[19] = 0; b[20] = (uint8_t)(rnd() % 4); b[21] = 0; b[22] = (uint8_t)(rnd() % 10); b[23] = 0; if (rnd() & 1) memcpy(b + 36, "data", 4); }
        else { memcpy(b, "FORM", 4); memcpy(b + 8, (rnd() & 1) ? "AIFF" : "AIFC", 4); memcpy(b + 12, "COMM", 4); b[16] = b[17] = b[18] = 0; b[19] = (uint8_t)(18 + rnd() % 8); b[20] = 0; b[21] = (uint8_t)(rnd() % 4); }
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = b; s.n = (k % 5 == 0) ? rnd() % sizeof b : sizeof b; s.seekable = (int)(k & 2) != 0; s.size_known = s.seekable;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) { static float out[4096]; size_t got; uint64_t act; (void)maktabasauti_decoder_read(d, out, 500, MAKTABASAUTI_FORMAT_F32, &got); (void)maktabasauti_decoder_seek(d, 7, MAKTABASAUTI_SEEK_EXACT, &act); (void)maktabasauti_decoder_read(d, out, 500, MAKTABASAUTI_FORMAT_F32, &got); maktabasauti_decoder_close(d); }
        else CHECK(!d && s.closed == 0, "hostile %zu: failed open must leave the input with the caller", k);
        CHECK(m.live == 0 && m.bad == 0, "hostile %zu: leak", k);
    }
}

/* WAVEFORMATEXTENSIBLE: dwChannelMask idzie do info.channel_mask, gdy popcount == channels. Maska 0 i zla liczba bitow zostawiaja 0 (nie uklad domyslny). Probki bez zmian. */
static void pcm_bytes(uint8_t *p, unsigned format, unsigned ch, unsigned bits, unsigned frames) {
    unsigned f, c, w = bits / 8u;
    for (f = 0; f < frames; f++) for (c = 0; c < ch; c++) {
        if (format == 3u && bits == 32u) {
            const uint32_t u = (f == 0u && c == 0u) ? 0x7fc00000u : 0x3f800000u;   /* NaN, potem 1.0 */
            memcpy(p, &u, 4); p += 4;
        } else if (bits == 16u) {
            const uint16_t u = (uint16_t)((c + 1u) * 1000u + f);
            p[0] = (uint8_t)u; p[1] = (uint8_t)(u >> 8); p += 2;
        } else {
            unsigned k; for (k = 0; k < w; k++) *p++ = (uint8_t)(3u * f + 5u * c + k + 1u);
        }
    }
}
static Buf wav_with_mask(unsigned format, unsigned ch, unsigned bits, int ext, uint32_t mask, unsigned extra, int force18, unsigned valid, const uint8_t *pcm, size_t pcm_n) {
    static const uint8_t guid[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 };
    Buf x = { 0 }; const unsigned fb = ch * (bits / 8u); unsigned i;
    const uint32_t fmt_sz = ext ? 40u + extra : (force18 || (format != 1u && format != 3u) ? 18u : 16u);
    tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE");
    tag(&x, "fmt "); l32(&x, fmt_sz);
    l16(&x, ext ? 0xfffeu : format); l16(&x, ch); l32(&x, 48000); l32(&x, 48000u * fb); l16(&x, fb); l16(&x, bits);
    if (ext) { l16(&x, 22u + extra); l16(&x, valid ? valid : bits); l32(&x, mask); l16(&x, format); l16(&x, 0); bput(&x, guid, 12); for (i = 0; i < extra; i++) b8(&x, 0); }
    else if (fmt_sz == 18u) l16(&x, 0);
    tag(&x, "data"); l32(&x, (uint32_t)pcm_n); bput(&x, pcm, pcm_n);
    if (pcm_n & 1u) b8(&x, 0);
    patch32le(&x, 4, (uint32_t)(x.n - 8u));
    return x;
}
static int pull_wav(const Buf *file, int seekable, maktabasauti_stream_info_t *info, float *out, size_t frames, size_t *got) {
    Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r, rr;
    memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); memset(info, 0, sizeof *info);
    s.data = file->b; s.n = file->n; s.seekable = seekable; s.size_known = 1;
    r = open_src(&s, &m, &d);
    if (r != MAKTABASAUTI_OK) { CHECK(0, "wav mask: open failed (%d)", (int)r); CHECK(!d && s.closed == 0 && m.live == 0, "wav mask: failed open leak"); return -1; }
    info->struct_size = sizeof *info;
    if (maktabasauti_decoder_get_info(d, info) != MAKTABASAUTI_OK) { maktabasauti_decoder_close(d); CHECK(0, "wav mask: get_info"); return -1; }
    rr = drain(d, out, info->channels ? info->channels : 1u, frames + 1u, frames + 1u, got);   /* jedna ramka zapasu, zeby dojsc do EOF */
    maktabasauti_decoder_close(d);
    CHECK(rr == MAKTABASAUTI_EOF && *got == frames, "wav mask: end %d, %zu frames", (int)rr, *got);
    CHECK(s.closed == 1 && m.live == 0 && m.bad == 0, "wav mask: cleanup");
    return rr == MAKTABASAUTI_EOF && *got == frames ? 0 : -1;
}
static void test_wav_channel_mask(void) {
    const uint32_t side = (uint32_t)(MAKTABASAUTI_CH_FL | MAKTABASAUTI_CH_FR | MAKTABASAUTI_CH_FC | MAKTABASAUTI_CH_LFE | MAKTABASAUTI_CH_SL | MAKTABASAUTI_CH_SR);
    const struct { const char *name; unsigned format, ch, bits; int ext; uint32_t mask; uint64_t expect; const char *codec; } row[] = {
        { "classic stereo", 1, 2, 16, 0, 0, MAKTABASAUTI_LAYOUT_STEREO, "pcm" },
        { "classic mono", 1, 1, 16, 0, 0, MAKTABASAUTI_LAYOUT_MONO, "pcm" },
        { "classic 5.1", 1, 6, 16, 0, 0, MAKTABASAUTI_LAYOUT_5_1, "pcm" },
        { "classic 7.1", 1, 8, 16, 0, 0, MAKTABASAUTI_LAYOUT_7_1, "pcm" },
        { "classic 3ch", 1, 3, 16, 0, 0, 0, "pcm" },
        { "classic 4ch", 1, 4, 16, 0, 0, 0, "pcm" },
        { "ext stereo", 1, 2, 16, 1, (uint32_t)MAKTABASAUTI_LAYOUT_STEREO, MAKTABASAUTI_LAYOUT_STEREO, "pcm" },
        { "ext stereo mask 0", 1, 2, 16, 1, 0, 0, "pcm" },
        { "ext mono FC", 1, 1, 16, 1, (uint32_t)MAKTABASAUTI_CH_FC, MAKTABASAUTI_LAYOUT_MONO, "pcm" },
        { "ext mono FL", 1, 1, 16, 1, (uint32_t)MAKTABASAUTI_CH_FL, MAKTABASAUTI_CH_FL, "pcm" },
        { "ext 5.1", 1, 6, 16, 1, (uint32_t)MAKTABASAUTI_LAYOUT_5_1, MAKTABASAUTI_LAYOUT_5_1, "pcm" },
        { "ext sides", 1, 6, 16, 1, side, side, "pcm" },
        { "ext 6 mask 0", 1, 6, 16, 1, 0, 0, "pcm" },
        { "ext LCR", 1, 3, 16, 1, 7u, 7u, "pcm" },
        { "ext FR BL BR", 1, 3, 16, 1, 0x32u, 0x32u, "pcm" },
        { "ext mismatch", 1, 2, 16, 1, 7u, 0, "pcm" },
        { "ext mono bogus", 1, 1, 16, 1, 3u, 0, "pcm" },
        { "ext 18 speakers", 1, 18, 16, 1, 0x3ffffu, 0x3ffffu, "pcm" },
        { "ext 32 bits", 1, 32, 16, 1, 0xffffffffu, 0xffffffffu, "pcm" },
        { "classic ulaw", 7, 1, 8, 0, 0, MAKTABASAUTI_LAYOUT_MONO, "g711-ulaw" },
        { "ext ulaw mask 0", 7, 1, 8, 1, 0, 0, "g711-ulaw" },
        { "ext ulaw FC", 7, 1, 8, 1, (uint32_t)MAKTABASAUTI_CH_FC, MAKTABASAUTI_LAYOUT_MONO, "g711-ulaw" },
        { "classic alaw", 6, 2, 8, 0, 0, MAKTABASAUTI_LAYOUT_STEREO, "g711-alaw" },
        { "ext alaw stereo", 6, 2, 8, 1, (uint32_t)MAKTABASAUTI_LAYOUT_STEREO, MAKTABASAUTI_LAYOUT_STEREO, "g711-alaw" },
        { "classic float", 3, 2, 32, 0, 0, MAKTABASAUTI_LAYOUT_STEREO, "pcm" },
        { "ext float mask 0", 3, 2, 32, 1, 0, 0, "pcm" },
    };
    size_t i;
    for (i = 0; i < sizeof row / sizeof row[0]; i++) {
        const unsigned frames = 2, nbytes = frames * row[i].ch * (row[i].bits / 8u);
        uint8_t raw[256]; Buf file = { 0 }, twin = { 0 }; maktabasauti_stream_info_t info, info2; float out[128], out2[128]; size_t got = 0, got2 = 0;
        CHECK(nbytes <= sizeof raw && row[i].ch * (frames + 1u) <= 128, "%s: fixture too big", row[i].name);
        if (nbytes > sizeof raw) continue;
        pcm_bytes(raw, row[i].format, row[i].ch, row[i].bits, frames);
        file = wav_with_mask(row[i].format, row[i].ch, row[i].bits, row[i].ext, row[i].mask, 0, 0, 0, raw, nbytes);
        if (pull_wav(&file, 1, &info, out, frames, &got) == 0) {
            CHECK(info.channel_mask == row[i].expect && info.channels == row[i].ch && info.sample_rate == 48000u && info.total_frames == frames, "%s: mask 0x%llx ch %u", row[i].name, (unsigned long long)info.channel_mask, info.channels);
            CHECK(info.bits_per_sample == row[i].bits, "%s: precision %u", row[i].name, info.bits_per_sample);
            CHECK(strcmp(info.codec_name, row[i].codec) == 0 && strcmp(info.container_name, "wav") == 0, "%s: codec %s container %s", row[i].name, info.codec_name, info.container_name);
            CHECK((info.flags & MAKTABASAUTI_STREAM_LOSSLESS) ? strcmp(row[i].codec, "pcm") == 0 : strcmp(row[i].codec, "pcm") != 0, "%s: lossless flag", row[i].name);
            if (row[i].ext) {
                twin = wav_with_mask(row[i].format, row[i].ch, row[i].bits, 0, 0, 0, 0, 0, raw, nbytes);
                if (pull_wav(&twin, 1, &info2, out2, frames, &got2) == 0)
                    CHECK(got2 == got && same(out, out2, got * row[i].ch), "%s: extensible PCM differs from the classic fmt", row[i].name);
                free(twin.b);
            }
        }
        free(file.b);
    }
    {
        const unsigned ch = 6, frames = 2, nbytes = frames * ch * 2u; uint8_t raw[64]; Buf file, twin; maktabasauti_stream_info_t info, info2; float out[32], out2[32]; size_t got = 0, got2 = 0;
        pcm_bytes(raw, 1, ch, 16, frames);
        file = wav_with_mask(1, ch, 16, 1, side, 8, 0, 0, raw, nbytes);          /* cbSize 30, osiem bajtow za GUID */
        if (pull_wav(&file, 0, &info, out, frames, &got) == 0) {
            CHECK(info.channel_mask == side && !(info.flags & MAKTABASAUTI_STREAM_SEEKABLE), "ext fmt longer than 40, non-seekable: mask 0x%llx", (unsigned long long)info.channel_mask);
            twin = wav_with_mask(1, ch, 16, 0, 0, 0, 0, 0, raw, nbytes);
            if (pull_wav(&twin, 1, &info2, out2, frames, &got2) == 0) CHECK(got2 == got && same(out, out2, got * ch), "long fmt PCM differs");
            free(twin.b);
        }
        free(file.b);
        pcm_bytes(raw, 1, 2, 16, frames);                                     /* fmt 18 bajtow, cbSize 0, bez maski */
        file = wav_with_mask(1, 2, 16, 0, 0, 0, 1, 0, raw, 8);
        twin = wav_with_mask(1, 2, 16, 0, 0, 0, 0, 0, raw, 8);
        if (pull_wav(&file, 1, &info, out, frames, &got) == 0 && pull_wav(&twin, 1, &info2, out2, frames, &got2) == 0)
            CHECK(info.channel_mask == MAKTABASAUTI_LAYOUT_STEREO && info.bits_per_sample == 16u && got == got2 && same(out, out2, got * 2), "18-byte fmt: mask 0x%llx prec %u or PCM differs", (unsigned long long)info.channel_mask, info.bits_per_sample);
        free(file.b); free(twin.b);
    }
    {
        static const uint8_t guid[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 };
        uint8_t raw[16]; Buf x = { 0 }; Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r; maktabasauti_stream_info_t info; float out[16]; size_t got = 0;
        pcm_bytes(raw, 1, 3, 16, 2);
        tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE");
        tag(&x, "data"); l32(&x, 12); bput(&x, raw, 12);                                          /* 2 ramki x 3 kanaly x 16 bit; align 6 */
        tag(&x, "fmt "); l32(&x, 40); l16(&x, 0xfffeu); l16(&x, 3); l32(&x, 48000); l32(&x, 48000u * 6u); l16(&x, 6); l16(&x, 16);
        l16(&x, 22); l16(&x, 16); l32(&x, 0x32u); l16(&x, 1); l16(&x, 0); bput(&x, guid, 12);
        patch32le(&x, 4, (uint32_t)(x.n - 8u));
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 0; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_NOT_SEEKABLE && !d && s.closed == 0 && m.live == 0, "fmt after data, non-seekable: %d", (int)r);
        if (pull_wav(&x, 1, &info, out, 2, &got) == 0) CHECK(info.channel_mask == 0x32u && got == 2, "fmt after data: mask 0x%llx", (unsigned long long)info.channel_mask);
        free(x.b);
        x = (Buf){ 0 };
        tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE"); tag(&x, "fmt "); l32(&x, 40); l16(&x, 0xfffeu); l16(&x, 1); l32(&x, 48000); l32(&x, 96000); l16(&x, 2); l16(&x, 16);
        l16(&x, 22); l16(&x, 16); l32(&x, 4u); l16(&x, 1); l16(&x, 0); bput(&x, guid, 12); tag(&x, "data"); l32(&x, 2); b8(&x, 0); b8(&x, 0); patch32le(&x, 4, (uint32_t)(x.n - 8u));
        x.b[20 + 28] ^= 1u;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "bad extensible GUID: %d", (int)r);
        x.b[20 + 28] ^= 1u;
        x.b[20 + 16] = 23; /* fmt has room for only 22 extension bytes */
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && !s.closed && !m.live, "oversized cbSize: %d", (int)r);
        SautiPcmInfo legacy_info = {0};
        void *legacy = sauti_decoder_wav_ops.open(x.b, x.n, &legacy_info);
        CHECK(!legacy, "legacy WAV accepted oversized cbSize");
        if (legacy) sauti_decoder_wav_ops.close(legacy);
        free(x.b);
    }
    {
        const AiffOpt mono = { 1, 16, 44100, 2, 0, 0, 0, 0, 0 }, stereo = { 2, 16, 44100, 2, 0, 0, 0, 0, 0 }; const AiffOpt *o[2] = { &mono, &stereo }; unsigned k;
        for (k = 0; k < 2; k++) {
            File f = make_aiff(o[k]); Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_stream_info_t info; maktabasauti_result_t r;
            memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = f.b; s.n = f.n; s.seekable = 1; s.size_known = 1;
            r = open_src(&s, &m, &d);
            CHECK(r == MAKTABASAUTI_OK, "aiff mask open %d", (int)r);
            if (r == MAKTABASAUTI_OK) {
                memset(&info, 0, sizeof info); info.struct_size = sizeof info;
                CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.channel_mask == (k ? MAKTABASAUTI_LAYOUT_STEREO : MAKTABASAUTI_LAYOUT_MONO) && info.bits_per_sample == 0u && strcmp(info.container_name, "aiff") == 0, "aiff %u ch mask 0x%llx prec %u", o[k]->ch, (unsigned long long)info.channel_mask, info.bits_per_sample);
                maktabasauti_decoder_close(d);
            }
            CHECK(m.live == 0, "aiff mask leak");
            free(f.b);
        }
    }
}

static float wav_pcm_ref(uint32_t raw, unsigned bits, unsigned valid) {
    if (valid < bits) raw &= ~((1u << (bits - valid)) - 1u);
    if (bits == 8u) return ((float)(raw & 255u) - 128.0f) / 128.0f;
    return (float)(int32_t)(raw << (32u - bits)) / 2147483648.0f;
}
static void put_le(uint8_t *p, uint32_t raw, unsigned width) { unsigned i; for (i = 0; i < width; i++) p[i] = (uint8_t)(raw >> (8u * i)); }
static void test_wav_valid_bits(void) {
    const uint32_t s32[3] = { 0x01020304u, 0x800000ffu, 0x7fffffffu };
    uint8_t raw[16], narrow[16]; float expect[4], out[8], out2[8]; unsigned i;
    maktabasauti_stream_info_t info, info2; size_t got = 0, got2 = 0; Buf file, other;
    for (i = 0; i < 3; i++) { put_le(raw + i * 4u, s32[i], 4); expect[i] = wav_pcm_ref(s32[i], 32, 24); }
    file = wav_with_mask(1, 1, 32, 1, (uint32_t)MAKTABASAUTI_CH_FC, 0, 0, 24, raw, 12);
    if (pull_wav(&file, 0, &info, out, 3, &got) == 0)
        CHECK(info.bits_per_sample == 24u && info.channel_mask == MAKTABASAUTI_LAYOUT_MONO && got == 3 && same(out, expect, 3), "s32 valid 24: prec %u", info.bits_per_sample);
    other = wav_with_mask(1, 1, 32, 0, 0, 0, 0, 0, raw, 12);
    if (pull_wav(&file, 1, &info, out, 3, &got) == 0 && pull_wav(&other, 1, &info2, out2, 3, &got2) == 0)
        CHECK(got == 3 && got2 == 3 && info2.bits_per_sample == 32u && !same(out, out2, 3), "s32 valid 24 must ignore the low byte");
    free(other.b);
    for (i = 0; i < 3; i++) put_le(narrow + i * 3u, s32[i] >> 8, 3);
    other = wav_with_mask(1, 1, 24, 0, 0, 0, 0, 0, narrow, 9);
    if (pull_wav(&other, 1, &info2, out2, 3, &got2) == 0)
        CHECK(got2 == 3 && info2.bits_per_sample == 24u && same(out2, expect, 3), "s24 of the high 24 bits");
    free(file.b); free(other.b);
    put_le(raw, 0x1234u, 2); put_le(raw + 2, 0x123fu, 2);
    expect[0] = wav_pcm_ref(0x1234u, 16, 12); expect[1] = wav_pcm_ref(0x123fu, 16, 12);
    file = wav_with_mask(1, 1, 16, 1, (uint32_t)MAKTABASAUTI_CH_FC, 0, 0, 12, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.bits_per_sample == 12u && got == 2 && out[0] == expect[0] && out[0] == out[1] && out[0] != wav_pcm_ref(0x1234u, 16, 16), "s16 valid 12 keeps 0x%x", 0x1230u);
    free(file.b);
    raw[0] = 0xf7; raw[1] = 0x80; raw[2] = 0x0f;
    file = wav_with_mask(1, 1, 8, 1, (uint32_t)MAKTABASAUTI_CH_FC, 0, 0, 4, raw, 3);
    if (pull_wav(&file, 1, &info, out, 3, &got) == 0)
        CHECK(info.bits_per_sample == 4u && got == 3 && out[0] == wav_pcm_ref(0xf7u, 8, 4) && out[1] == 0.0f && out[2] == wav_pcm_ref(0x0fu, 8, 4), "s8 valid 4");
    free(file.b);
    put_le(raw, 0x3f800001u, 4);
    file = wav_with_mask(3, 1, 32, 1, (uint32_t)MAKTABASAUTI_CH_FC, 0, 0, 24, raw, 4);
    other = wav_with_mask(3, 1, 32, 0, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0 && pull_wav(&other, 1, &info2, out2, 1, &got2) == 0) {
        float kept; memcpy(&kept, raw, 4);
        CHECK(info.bits_per_sample == 24u && got == 1 && out[0] == kept && out[0] != 1.0f && same(out, out2, 1), "float valid 24 does not mask the mantissa");
    }
    free(file.b); free(other.b);
    put_le(raw, 0x80000000u, 4); put_le(raw + 4, 0x3ff00000u, 4);
    file = wav_with_mask(3, 1, 64, 1, (uint32_t)MAKTABASAUTI_CH_FC, 0, 0, 32, raw, 8);
    other = wav_with_mask(3, 1, 64, 0, 0, 0, 0, 0, raw, 8);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0 && pull_wav(&other, 1, &info2, out2, 1, &got2) == 0)
        CHECK(info.bits_per_sample == 32u && got == 1 && out[0] != 1.0f && same(out, out2, 1), "float64 valid 32 keeps bits the cast can see");
    free(file.b); free(other.b);
    raw[0] = 0xff; raw[1] = 0x00;
    file = wav_with_mask(7, 1, 8, 1, (uint32_t)MAKTABASAUTI_CH_FC, 0, 0, 7, raw, 2);
    other = wav_with_mask(7, 1, 8, 0, 0, 0, 0, 0, raw, 2);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0 && pull_wav(&other, 1, &info2, out2, 2, &got2) == 0)
        CHECK(info.bits_per_sample == 7u && info2.bits_per_sample == 8u && got == 2 && same(out, out2, 2) && strcmp(info.codec_name, "g711-ulaw") == 0, "mu-law valid 7 is not a PCM mask");
    free(file.b); free(other.b);
}

static void put_fact(Buf *x, uint32_t samples, unsigned sz) {
    unsigned i;
    tag(x, "fact"); l32(x, sz);
    if (sz >= 4u) l32(x, samples);
    for (i = sz >= 4u ? 4u : 0u; i < sz; i++) b8(x, 0xff);   /* bajty za liczba ramek nie sa dlugoscia */
    if (sz & 1u) b8(x, 0);
}
/* where: 0 = fact przed data, 1 = fact za data, 2 = fact przed fmt. second dopisuje drugi fact o innej liczbie. */
static Buf wav_with_fact(unsigned format, unsigned ch, unsigned bits, int ext, uint32_t mask, int where, uint32_t fact, unsigned fact_sz, int second, int stream, uint32_t data_decl, const uint8_t *pcm, size_t pcm_n) {
    static const uint8_t guid[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 };
    Buf x = { 0 }; const unsigned fb = ch * (bits / 8u);
    const uint32_t fmt_sz = ext ? 40u : (format != 1u && format != 3u ? 18u : 16u);
    tag(&x, "RIFF"); l32(&x, 0); tag(&x, "WAVE");
    if (where == 2) { put_fact(&x, fact, fact_sz); if (second) put_fact(&x, fact == 1u ? 9u : 1u, 4u); }
    tag(&x, "fmt "); l32(&x, fmt_sz);
    l16(&x, ext ? 0xfffeu : format); l16(&x, ch); l32(&x, 48000); l32(&x, 48000u * fb); l16(&x, fb); l16(&x, bits);
    if (ext) { l16(&x, 22); l16(&x, bits); l32(&x, mask); l16(&x, format); l16(&x, 0); bput(&x, guid, 12); }
    else if (fmt_sz == 18u) l16(&x, 0);
    if (where == 0) { put_fact(&x, fact, fact_sz); if (second) put_fact(&x, fact == 1u ? 9u : 1u, 4u); }
    tag(&x, "data"); l32(&x, data_decl); bput(&x, pcm, pcm_n);
    if (pcm_n & 1u) b8(&x, 0);
    if (where == 1) put_fact(&x, fact, fact_sz);
    patch32le(&x, 4, stream ? 0xffffffffu : (uint32_t)(x.n - 8u));
    return x;
}
static void test_wav_fact(void) {
    uint8_t raw[32]; float expect[8], out[16], full[16]; unsigned i;
    maktabasauti_stream_info_t info, info2; size_t got = 0, got2 = 0; Buf file, other;
    for (i = 0; i < 4; i++) put_le(raw + i * 2u, 0x1000u * (i + 1u), 2);
    for (i = 0; i < 4; i++) expect[i] = wav_pcm_ref(0x1000u * (i + 1u), 16, 16);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 4u, 0, 0, 8u, raw, 8);
    other = wav_with_mask(1, 1, 16, 0, 0, 0, 0, 0, raw, 8);
    if (pull_wav(&file, 0, &info, out, 2, &got) == 0 && pull_wav(&other, 1, &info2, full, 4, &got2) == 0)
        CHECK(info.total_frames == 2 && info.bits_per_sample == 16u && info.channel_mask == MAKTABASAUTI_LAYOUT_MONO && got == 2 && same(out, expect, 2) && same(out, full, 2) && full[2] != out[0], "fact 2 of 4 s16");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 4u, 4u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0 && pull_wav(&other, 1, &info2, full, 4, &got2) == 0)
        CHECK(info.total_frames == 4 && got == 4 && same(out, full, 4), "fact equal to data stays the whole file");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 0u, 4u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0)
        CHECK(info.total_frames == 4 && got == 4 && same(out, expect, 4), "fact 0 is not a mute");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 9u, 4u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0)
        CHECK(info.total_frames == 4 && got == 4 && same(out, expect, 4), "fact longer than data does not extend");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 8u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "fact payload longer than 4 bytes still uses the first dword");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 5u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "odd fact chunk");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 2u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0)
        CHECK(info.total_frames == 4 && got == 4 && same(out, expect, 4), "fact shorter than 4 bytes is ignored");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 4u, 1, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "the first fact wins");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 0u, 4u, 1, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0)
        CHECK(info.total_frames == 4 && got == 4, "a zero fact does not let a later fact shorten the file");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 1, 2u, 4u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0)
        CHECK(info.total_frames == 4 && got == 4 && same(out, expect, 4), "fact after data is not applied");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 2, 2u, 4u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "fact before fmt");
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 5u, 4u, 0, 0, 0u, raw, 0);
    if (pull_wav(&file, 1, &info, out, 0, &got) == 0)
        CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH && got == 0, "fact does not invent frames for an empty data chunk");
    free(file.b); free(other.b);
    {
        uint8_t st[16]; float sex[8];
        pcm_bytes(st, 1, 2, 16, 4);
        for (i = 0; i < 4; i++) { sex[i * 2u] = wav_pcm_ref(1000u + i, 16, 16); sex[i * 2u + 1u] = wav_pcm_ref(2000u + i, 16, 16); }
        file = wav_with_fact(1, 2, 16, 0, 0, 0, 3u, 4u, 0, 0, 16u, st, 16);
        if (pull_wav(&file, 1, &info, out, 3, &got) == 0)
            CHECK(info.total_frames == 3 && info.channels == 2 && got == 3 && same(out, sex, 6) && info.channel_mask == MAKTABASAUTI_LAYOUT_STEREO, "fact counts frames, not interleaved samples");
        free(file.b);
    }
    file = wav_with_fact(1, 1, 16, 1, (uint32_t)MAKTABASAUTI_CH_FL, 0, 1u, 4u, 0, 0, 4u, raw, 4);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0)
        CHECK(info.total_frames == 1 && info.channel_mask == MAKTABASAUTI_CH_FL && info.bits_per_sample == 16u && got == 1 && out[0] == expect[0], "fact keeps the extensible mask");
    free(file.b);
    put_le(raw, 0x3f800001u, 4); put_le(raw + 4, 0x3f800000u, 4);
    file = wav_with_fact(3, 1, 32, 0, 0, 0, 1u, 4u, 0, 0, 8u, raw, 8);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0) {
        float kept; memcpy(&kept, raw, 4);
        CHECK(info.total_frames == 1 && info.bits_per_sample == 32u && got == 1 && out[0] == kept && out[0] != 1.0f, "fact on float does not mask the sample");
    }
    free(file.b);
    raw[0] = 0xff; raw[1] = 0x00; raw[2] = 0x7f; raw[3] = 0x80;
    file = wav_with_fact(7, 1, 8, 0, 0, 0, 2u, 4u, 0, 0, 4u, raw, 4);
    other = wav_with_mask(7, 1, 8, 0, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0 && pull_wav(&other, 1, &info2, full, 4, &got2) == 0)
        CHECK(info.total_frames == 2 && info.bits_per_sample == 8u && got == 2 && same(out, full, 2) && strcmp(info.codec_name, "g711-ulaw") == 0, "mu-law fact shortens frames, not codes");
    free(file.b); free(other.b);
    for (i = 0; i < 4; i++) put_le(raw + i * 2u, 0x1000u * (i + 1u), 2);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 4u, 0, 1, 0xffffffffu, raw, 8);
    {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r, rr; uint64_t act;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 0; s.size_known = 0;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_OK, "stream fact open %d", (int)r);
        if (r == MAKTABASAUTI_OK) {
            memset(&info, 0, sizeof info); info.struct_size = sizeof info;
            CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.total_frames == 2, "unknown data length uses fact (%llu)", (unsigned long long)info.total_frames);
            rr = drain(d, out, 1, 8, 8, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == 2 && same(out, expect, 2), "stream fact end %d, %zu frames", (int)rr, got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0 && (r != MAKTABASAUTI_OK || s.closed == 1), "stream fact cleanup");
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 0;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) {
            CHECK(maktabasauti_decoder_seek(d, 3, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_OUT_OF_RANGE, "seek past fact");
            rr = maktabasauti_decoder_read(d, out, 1, MAKTABASAUTI_FORMAT_F32, &got);
            CHECK(rr == MAKTABASAUTI_OK && got == 1 && out[0] == expect[0], "failed seek leaves the first frame");
            CHECK(maktabasauti_decoder_seek(d, 2, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_OK && act == 2, "seek at the fact length");
            rr = maktabasauti_decoder_read(d, out, 1, MAKTABASAUTI_FORMAT_F32, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == 0, "read at the fact end %d", (int)rr);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "fact seek leak");
    }
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 0u, 4u, 0, 1, 0xffffffffu, raw, 8);
    {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r, rr;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 0; s.size_known = 0;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) {
            memset(&info, 0, sizeof info); info.struct_size = sizeof info;
            CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH, "fact 0 leaves a stream unbounded");
            rr = drain(d, out, 1, 8, 8, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == 4, "unbounded fact 0 reads the bytes that are there (%d, %zu)", (int)rr, got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "fact 0 stream leak");
    }
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 9u, 4u, 0, 1, 0xffffffffu, raw, 8);
    {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r, rr;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 0; s.size_known = 0;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) {
            memset(&info, 0, sizeof info); info.struct_size = sizeof info;
            CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.total_frames == 9, "unknown length trusts a longer fact (%llu)", (unsigned long long)info.total_frames);
            rr = drain(d, out, 1, 16, 16, &got);
            CHECK(rr == MAKTABASAUTI_E_TRUNCATED && got == 4 && same(out, expect, 4), "stream shorter than fact: %d, %zu frames", (int)rr, got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "long fact stream leak");
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) {
            memset(&info, 0, sizeof info); info.struct_size = sizeof info;
            CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.total_frames == 4, "a known file size beats a longer fact (%llu)", (unsigned long long)info.total_frames);
            rr = drain(d, out, 1, 8, 8, &got);
            CHECK(rr == MAKTABASAUTI_EOF && got == 4, "known size end %d, %zu", (int)rr, got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "known size fact leak");
    }
    free(file.b);
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 3u, 4u, 0, 0, 8u, raw, 8);
    {
        size_t at = 0, n; Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r, rr;
        for (n = 0; n + 4 <= file.n; n++) if (memcmp(file.b + n, "data", 4) == 0) at = n + 8u;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = at + 2u; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(at > 8u && r == MAKTABASAUTI_OK, "cut fact file open %d", (int)r);
        if (r == MAKTABASAUTI_OK) {
            memset(&info, 0, sizeof info); info.struct_size = sizeof info;
            CHECK(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK && info.total_frames == 3, "cut file keeps the fact length");
            rr = drain(d, out, 1, 8, 8, &got);
            CHECK(rr == MAKTABASAUTI_E_TRUNCATED && got == 1 && out[0] == expect[0], "cut inside fact: %d, %zu", (int)rr, got);
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "cut fact leak");
    }
    free(file.b);
    raw[0] = 1; raw[1] = 2; raw[2] = 3; raw[3] = 4; raw[4] = 5;
    file = wav_with_fact(1, 1, 16, 0, 0, 0, 2u, 4u, 0, 0, 5u, raw, 5);
    {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "fact does not rescue a data size that is not a whole number of frames (%d)", (int)r);
    }
    free(file.b);
}

/* data_field 0xFFFFFFFF bierze dlugosc z ds64. junk: liczba nieparzystych sekcji przed fmt (5, 7, ... B + wyrownanie), z rozmiarami w ds64. */
static Buf wav_rf64(const char *form, unsigned format, unsigned ch, unsigned bits, int ext, uint32_t mask, uint64_t data_size, uint64_t sample_count, uint32_t data_field, int with_fact, uint32_t fact_value, unsigned junk, unsigned tail, const uint8_t *pcm, size_t pcm_n) {
    static const uint8_t guid[12] = { 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 };
    Buf x = { 0 }; const unsigned fb = ch * (bits / 8u); size_t riff_at; unsigned i;
    const uint32_t fmt_sz = ext ? 40u : (format != 1u && format != 3u ? 18u : 16u);
    tag(&x, form); l32(&x, 0xffffffffu); tag(&x, "WAVE");
    tag(&x, "ds64"); l32(&x, 28u + junk * 12u);
    riff_at = x.n; l64(&x, 0); l64(&x, data_size); l64(&x, sample_count); l32(&x, junk);
    for (i = 0; i < junk; ++i) { tag(&x, "junk"); l64(&x, 5 + 2*i); }
    if (with_fact) put_fact(&x, fact_value, 4u);
    for (i = 0; i < junk; ++i) { tag(&x, "junk"); l32(&x, 0xffffffffu); rbytes(&x, 5 + 2*i); b8(&x, 0); }
    tag(&x, "fmt "); l32(&x, fmt_sz);
    l16(&x, ext ? 0xfffeu : format); l16(&x, ch); l32(&x, 48000); l32(&x, 48000u * fb); l16(&x, fb); l16(&x, bits);
    if (ext) { l16(&x, 22); l16(&x, bits); l32(&x, mask); l16(&x, format); l16(&x, 0); bput(&x, guid, 12); }
    else if (fmt_sz == 18u) l16(&x, 0);
    tag(&x, "data"); l32(&x, data_field); bput(&x, pcm, pcm_n);
    if (pcm_n & 1u) b8(&x, 0);
    for (i = 0; i < tail; i++) b8(&x, 0x11);
    patch64le(&x, riff_at, x.n - 8u);
    return x;
}
static void test_wav_rf64(void) {
    uint8_t raw[16]; float expect[4], out[8], full[8]; unsigned i;
    maktabasauti_stream_info_t info, info2; size_t got = 0, got2 = 0; Buf file, other; SautiPcmInfo oldi; void *st;
    for (i = 0; i < 2; i++) put_le(raw + i * 2u, 0x1000u * (i + 1u), 2);
    for (i = 0; i < 2; i++) expect[i] = wav_pcm_ref(0x1000u * (i + 1u), 16, 16);
    for (unsigned mode = 0; mode < 2; ++mode) {
        const char *form = mode ? "BW64" : "RF64";
        /* Interleaved identifiers beyond the old eight-entry cutoff. */
        file = wav_rf64(form, 1, 1, 16, 0, 0, 4, 0, UINT32_MAX, 0, 0, 37, 0, raw, 4);
        size_t chunk = 48 + 37*12;
        for (unsigned j = 0; j < 37; ++j) {
            const char *id = j % 3 == 0 ? "LIST" : j % 3 == 1 ? "JUNK" : "junk";
            memcpy(file.b + 48 + 12*j, id, 4);
            memcpy(file.b + chunk, id, 4);
            chunk += 8 + 6 + 2*j;
        }
        for (int seek = 0; seek <= 1; ++seek) {
            CHECK(pull_wav(&file, seek, &info, out, 2, &got) == 0 && same(out, expect, 2),
                  "%s interleaved ds64 IDs seek=%d", form, seek);
        }
        free(file.b);
        /* A full table with the only required entry in the final row. */
        Buf big = {0};
        file = wav_rf64(form, 1, 1, 16, 0, 0, 4, 0, UINT32_MAX, 0, 0, 1, 0, raw, 4);
        bput(&big, file.b, 48);
        for (unsigned j = 1; j < 65536; ++j) { l32(&big, j); l64(&big, j); }
        bput(&big, file.b + 48, file.n - 48);
        free(file.b);
        patch32le(&big, 16, 28 + 12*65536);
        patch64le(&big, 20, big.n - 8);
        patch32le(&big, 44, 65536);
        CHECK(pull_wav(&big, mode, &info, out, 2, &got) == 0 && same(out, expect, 2),
              "%s last ds64 row", form);
        for (unsigned failure = 0; failure < 3; ++failure) {
            Src input = {0}; Mem mem = {0}; maktabasauti_decoder_t *decoder = NULL;
            input.data = big.b; input.n = big.n; input.seekable = input.size_known = 1;
            if (failure == 0) mem.fail_size = 2u << 20;
            if (failure == 1) input.n = big.n / 2;
            if (failure == 2) {
                patch32le(&big, 16, 28 + 12*65537);
                patch32le(&big, 44, 65537);
            }
            maktabasauti_result_t status = open_src(&input, &mem, &decoder);
            CHECK(status < 0 && !decoder && !input.closed && !mem.live && !mem.bad,
                  "%s ds64 failure %u cleanup status %d", form, failure, (int)status);
            if (decoder) maktabasauti_decoder_close(decoder);
            if (!failure) CHECK(status == MAKTABASAUTI_E_NO_MEMORY, "%s table allocation %d", form, (int)status);
            if (failure == 2) CHECK(status == MAKTABASAUTI_E_UNSUPPORTED_FEATURE, "%s table limit %d", form, (int)status);
        }
        free(big.b);
        file = wav_rf64(form, 1, 1, 16, 0, 0, 4, 0, UINT32_MAX, 0, 0, 2, 0, raw, 4);
        for (int seek = 0; seek <= 1; ++seek) {
            CHECK(pull_wav(&file, seek, &info, out, 2, &got) == 0 &&
                  got == 2 && same(out, expect, 2), "%s repeated ds64 IDs seek=%d", form, seek);
        }
        /* Both chunks now require the same size, but only one row matches. */
        const size_t second_row = 48 + 12;
        const size_t fmt_start = second_row + 12 + (8 + 6) + (8 + 8);
        memcpy(file.b + second_row, "LIST", 4);
        memmove(file.b + fmt_start - 2, file.b + fmt_start, file.n - fmt_start);
        file.n -= 2;
        patch64le(&file, 20, file.n - 8);
        Src s = {0}; Mem m = {0}; maktabasauti_decoder_t *d = NULL;
        s.data = file.b; s.n = file.n; s.seekable = s.size_known = 1;
        maktabasauti_result_t r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && !s.closed && !m.live,
              "%s reused ds64 entry: %d", form, (int)r);
        free(file.b);
    }
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    other = wav_with_mask(1, 1, 16, 0, 0, 0, 0, 0, raw, 4);
    st = sauti_decoder_wav_ops.open(file.b, file.n, &oldi);
    CHECK(st == NULL, "the old adapter rejects RF64");
    if (st) sauti_decoder_wav_ops.close(st);
    if (pull_wav(&file, 0, &info, out, 2, &got) == 0 && pull_wav(&other, 1, &info2, full, 2, &got2) == 0)
        CHECK(info.total_frames == 2 && info.bits_per_sample == 16u && info.channel_mask == MAKTABASAUTI_LAYOUT_MONO && strcmp(info.container_name, "wav") == 0 && strcmp(info.codec_name, "pcm") == 0 && got == 2 && same(out, expect, 2) && same(out, full, 2), "RF64 PCM matches classic RIFF");
    free(file.b); free(other.b);
    file = wav_rf64("BW64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2) && strcmp(info.container_name, "wav") == 0, "BW64 uses the same ds64");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 4u, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "a 32-bit data size in RF64 is the length");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 6, 0, 4u, 0, 0, 0, 2, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "32-bit data size wins over a longer ds64 dataSize");
    free(file.b);
    file = wav_rf64("RIFF", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 2, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "RIFF with ds64 does not treat 0xFFFFFFFF as the rest of the file");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 1, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0)
        CHECK(info.total_frames == 1 && got == 1 && out[0] == expect[0], "ds64 sampleCount shortens");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 9, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "sampleCount longer than data does not extend");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2, "sampleCount 0 is not a mute");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 4, 0xffffffffu, 1, 1u, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0)
        CHECK(info.total_frames == 1 && got == 1 && out[0] == expect[0], "the shorter of fact and sampleCount wins");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 1, 0xffffffffu, 1, 4u, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0)
        CHECK(info.total_frames == 1 && got == 1 && out[0] == expect[0], "sampleCount shorter than fact wins");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 1, (uint32_t)MAKTABASAUTI_CH_FL, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && info.channel_mask == MAKTABASAUTI_CH_FL && info.bits_per_sample == 16u && got == 2 && same(out, expect, 2), "RF64 keeps the extensible mask");
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 1, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 2, &got) == 0)
        CHECK(info.total_frames == 2 && got == 2 && same(out, expect, 2), "ds64 table skips a chunk whose 32-bit size is 0xFFFFFFFF");
    free(file.b);
    put_le(raw, 0x3f800001u, 4);
    file = wav_rf64("RF64", 3, 1, 32, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 1, &got) == 0) {
        float kept; memcpy(&kept, raw, 4);
        CHECK(info.total_frames == 1 && info.bits_per_sample == 32u && got == 1 && out[0] == kept && out[0] != 1.0f, "RF64 float is not masked");
    }
    free(file.b);
    raw[0] = 0xff; raw[1] = 0x00; raw[2] = 0x7f; raw[3] = 0x80;
    file = wav_rf64("RF64", 7, 1, 8, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    other = wav_with_mask(7, 1, 8, 0, 0, 0, 0, 0, raw, 4);
    if (pull_wav(&file, 1, &info, out, 4, &got) == 0 && pull_wav(&other, 1, &info2, full, 4, &got2) == 0)
        CHECK(info.total_frames == 4 && info.bits_per_sample == 8u && got == 4 && same(out, full, 4) && strcmp(info.codec_name, "g711-ulaw") == 0, "RF64 mu-law matches classic RIFF");
    free(file.b); free(other.b);
    for (i = 0; i < 2; i++) put_le(raw + i * 2u, 0x1000u * (i + 1u), 2);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
    {
        Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r, rr; uint64_t act;
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        if (r == MAKTABASAUTI_OK) {
            CHECK(maktabasauti_decoder_seek(d, 1, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_OK && act == 1, "RF64 seek");
            rr = maktabasauti_decoder_read(d, out, 1, MAKTABASAUTI_FORMAT_F32, &got);
            CHECK(rr == MAKTABASAUTI_OK && got == 1 && out[0] == expect[1], "RF64 PCM after seek");
            CHECK(maktabasauti_decoder_seek(d, 3, MAKTABASAUTI_SEEK_EXACT, &act) == MAKTABASAUTI_E_OUT_OF_RANGE, "RF64 seek past the end");
            maktabasauti_decoder_close(d);
        }
        CHECK(m.live == 0, "RF64 seek leak");
    }
    free(file.b);
    file = wav_rf64("RF64", 1, 1, 16, 0, 0, 0, 5, 0u, 0, 0, 0, 0, raw, 0);
    if (pull_wav(&file, 1, &info, out, 0, &got) == 0)
        CHECK(info.total_frames == MAKTABASAUTI_UNKNOWN_LENGTH && got == 0, "sampleCount does not invent frames for empty data");
    free(file.b);
    {
        Buf x = { 0 }; Src s; Mem m; maktabasauti_decoder_t *d = NULL; maktabasauti_result_t r;
        tag(&x, "RF64"); l32(&x, 0xffffffffu); tag(&x, "WAVE");
        tag(&x, "fmt "); l32(&x, 16); l16(&x, 1); l16(&x, 1); l32(&x, 48000); l32(&x, 96000); l16(&x, 2); l16(&x, 16);
        tag(&x, "data"); l32(&x, 0xffffffffu); l16(&x, 0x1000);
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = x.b; s.n = x.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "RF64 without ds64: %d", (int)r);
        free(x.b);
        file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
        patch32le(&file, 16, 20u);                                                                          /* ds64 krotszy niz 28 bajtow */
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "short ds64: %d", (int)r);
        free(file.b);
        file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 0, 0, raw, 4);
        patch32le(&file, 44, 1u);                                                                           /* tableLength 1, a w chunku nie ma wpisu */
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "ds64 table longer than the chunk: %d", (int)r);
        free(file.b);
        file = wav_rf64("RF64", 1, 1, 16, 0, 0, 4, 0, 0xffffffffu, 0, 0, 1, 0, raw, 4);
        patch32le(&file, 44, 0u);                                                                           /* chunk junk ma 0xFFFFFFFF, tabeli brak */
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "unlisted 0xFFFFFFFF chunk: %d", (int)r);
        free(file.b);
        raw[0] = 1; raw[1] = 2; raw[2] = 3;
        file = wav_rf64("RF64", 1, 1, 16, 0, 0, 3, 0, 0xffffffffu, 0, 0, 0, 0, raw, 3);
        memset(&s, 0, sizeof s); memset(&m, 0, sizeof m); s.data = file.b; s.n = file.n; s.seekable = 1; s.size_known = 1;
        r = open_src(&s, &m, &d);
        CHECK(r == MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !d && s.closed == 0 && m.live == 0, "ds64 dataSize must be a whole number of frames: %d", (int)r);
        free(file.b);
    }
}

typedef struct { char name[64]; File f; size_t hdr; } Case;
int main(void) {
    static Case cases[128]; size_t nc = 0, i; unsigned bits, ch, k;
    for (bits = 8; bits <= 32; bits += 8) for (ch = 1; ch <= 8; ch += (ch < 2 ? 1 : (ch < 6 ? 4 : 2))) for (k = 0; k < 4; k++) {
        WavOpt o; Case *c = &cases[nc];
        o.ch = ch; o.bits = bits; o.rate = 8000 + rnd() % 80000; o.frames = 300 + rnd() % 1200; o.list_bytes = (k == 1) ? 33 : (k == 2 ? 200 + rnd() % 500 : 0); o.odd_chunk = k >= 1; o.fmt_after = k == 3;
        o.ext = (rnd() % 3 == 0) && ch <= 2; o.trailing = rnd() & 1;
        c->f = make_wav(&o); c->hdr = c->f.data_off;
        snprintf(c->name, sizeof c->name, "wav %ubit %uch%s%s%s%s", bits, ch, o.ext ? " ext" : "", o.list_bytes ? " LIST" : "", o.fmt_after ? " fmt-after-data" : "", o.trailing ? " trailing" : "");
        nc++;
    }
    for (bits = 8; bits <= 32; bits += 8) for (ch = 1; ch <= 2; ch++) for (k = 0; k < 4; k++) {
        AiffOpt o; Case *c = &cases[nc];
        o.ch = ch; o.bits = bits; o.rate = 8000 + rnd() % 80000; o.frames = 300 + rnd() % 1200; o.aifc = k & 1; o.sowt = o.aifc && (rnd() & 1); o.comm_after = k == 3; o.offset = (k == 2) ? (int)(rnd() % 17) : 0; o.trailing = rnd() & 1;
        c->f = make_aiff(&o); c->hdr = c->f.data_off;
        snprintf(c->name, sizeof c->name, "aiff%s%s %ubit %uch%s%s%s", o.aifc ? "-c" : "", o.sowt ? " sowt" : "", bits, ch, o.comm_after ? " COMM-after-SSND" : "", o.offset ? " ssnd-offset" : "", o.trailing ? " trailing" : "");
        nc++;
    }
    {   const WavOpt wz = { 2, 16, 8000, 0, 0, 0, 0, 0, 1 }; Case *c = &cases[nc]; c->f = make_wav(&wz); c->hdr = c->f.data_off; snprintf(c->name, sizeof c->name, "wav zero frames"); nc++; }
    {   const AiffOpt ab = { 2, 16, 44100, 40000, 0, 0, 1, 0, 0 }; Case *c = &cases[nc]; c->f = make_aiff(&ab); c->hdr = c->f.data_off; snprintf(c->name, sizeof c->name, "aiff big COMM-after-SSND"); nc++; }
    for (i = 0; i < nc; i++) {
        Case *c = &cases[i]; Ref ref = reference(&c->f);
        printf("%s: %zu bytes, %zu frames x %zu ch @ %u Hz\n", c->name, c->f.n, ref.frames, ref.ch, ref.rate);
        test_inputs(&c->f, &ref, c->name);
        test_block_sweep(&c->f, &ref, c->name);
        test_open_block(&c->f, &ref, c->name);
        test_seek(&c->f, &ref, c->name);
        test_truncation(&c->f, &ref, c->name);
        test_open_seek_failure(&c->f, c->name);
        test_mutations(&c->f, c->hdr < 80 ? c->hdr : 80, c->name, 60);
        free(ref.pcm);
    }
    test_header_matrix(); test_tiny_and_probe(); test_placeholder(); test_float(); test_aiff_float(); test_aiff_raw(); test_big_chunk(); test_memory(); test_hostile_random(); test_wav_channel_mask(); test_wav_valid_bits(); test_wav_fact(); test_wav_rf64();
    for (i = 0; i < nc; i++) free(cases[i].f.b);
    printf("PCM streaming (WAV, AIFF): %s (%d failures)\n", g_failures ? "FAIL" : "PASS", g_failures);
    return g_failures ? 1 : 0;
}
