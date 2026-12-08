/* libFuzzer: Atari Falcon DVSM -- otwarcie (przewijalne i nie), tagi, odczyt (z limitem), przewijanie, reset.  Pierwszy bajt wejscia wybiera tryb hosta.  `make fuzz-dvs`. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_dvs_dvsm_desc;
typedef struct { const uint8_t *p; size_t n, pos, live, chunk; int seekable; } M;
static void *a_(void *u, size_t n) { M *m = u; void *p; if (n > (64u << 20)) return NULL; p = malloc(n ? n : 1); if (p) m->live++; return p; }
static void f_(void *u, void *p) { M *m = u; if (p) { m->live--; free(p); } }
static void *r_(void *u, void *p, size_t n) { (void)u; return realloc(p, n ? n : 1); }
static int64_t rd_(void *u, maktabasauti_reader_t *rd, void *b, size_t n) { M *m = u; size_t k = m->pos < m->n ? m->n - m->pos : 0; (void)rd; if (k > n) k = n; if (m->chunk && k > m->chunk) k = m->chunk; if (k) memcpy(b, m->p + m->pos, k); m->pos += k; return (int64_t)k; }
static int64_t pk_(void *u, maktabasauti_reader_t *rd, void *b, size_t n) { M *m = u; const size_t at = m->pos, chunk = m->chunk; int64_t k; m->chunk = 0; k = rd_(u, rd, b, n); m->pos = at; m->chunk = chunk; return k; }
static int64_t sk_(void *u, maktabasauti_reader_t *rd, int64_t off, int wh) { M *m = u; (void)rd; (void)wh; if (!m->seekable) return MAKTABASAUTI_E_NOT_SEEKABLE; if (off < 0) return MAKTABASAUTI_E_OUT_OF_RANGE; m->pos = (size_t)off; return off; }
static int64_t sz_(void *u, maktabasauti_reader_t *rd) { M *m = u; (void)rd; return m->seekable ? (int64_t)m->n : -1; }
static uint32_t fl_(void *u, maktabasauti_reader_t *rd) { M *m = u; (void)rd; return m->seekable ? MAKTABASAUTI_INPUT_SEEKABLE : 0u; }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static float pcm[2048 * 2];
    M m; maktabasauti_host_t h; maktabasauti_stream_info_t info; void *st = NULL; char tag[64]; size_t need, got; uint64_t actual; unsigned i;
    if (size < 1) return 0;
    memset(&m, 0, sizeof m); m.p = data + 1; m.n = size - 1; m.seekable = data[0] & 1; m.chunk = (data[0] >> 1) & 15u;
    memset(&h, 0, sizeof h); h.struct_size = sizeof h; h.user = &m; h.alloc = a_; h.free = f_; h.realloc = r_; h.read = rd_; h.peek = pk_; h.seek = sk_; h.size = sz_; h.input_flags = fl_;
    (void)maktabasauti_dvs_dvsm_desc.probe(&maktabasauti_dvs_dvsm_desc, m.p, m.n, NULL);
    if (maktabasauti_dvs_dvsm_desc.open(&maktabasauti_dvs_dvsm_desc, &h, NULL, &info, &st) != MAKTABASAUTI_OK) { if (m.live) abort(); return 0; }
    (void)maktabasauti_dvs_dvsm_desc.get_tag(st, "title", tag, sizeof tag, &need);
    (void)maktabasauti_dvs_dvsm_desc.get_tag(st, "artist", tag, 3, &need);
    for (i = 0; i < 48; i++) { got = 0; if (maktabasauti_dvs_dvsm_desc.read(st, pcm, 2048, &got) != MAKTABASAUTI_OK) break; if (got > 2048) abort(); }
    if (size > 8) {
        const uint64_t target = ((uint64_t)data[size - 1] | ((uint64_t)data[size - 2] << 8) | ((uint64_t)data[size - 3] << 16)) % 100000u;
        if (maktabasauti_dvs_dvsm_desc.seek(st, target, 0, &actual) == MAKTABASAUTI_OK) { got = 0; (void)maktabasauti_dvs_dvsm_desc.read(st, pcm, 2048, &got); }
    }
    (void)maktabasauti_dvs_dvsm_desc.reset(st);
    got = 0; (void)maktabasauti_dvs_dvsm_desc.read(st, pcm, 64, &got);
    maktabasauti_dvs_dvsm_desc.close(st);
    if (m.live) abort();
    return 0;
}
