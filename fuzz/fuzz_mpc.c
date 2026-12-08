/* libFuzzer: Musepack SV7/SV8 -- otwarcie, odczyt (z limitem), przewijanie, reset i znaczniki na dowolnych bajtach.  `make fuzz-mpc`. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern const maktabasauti_codec_t maktabasauti_mpc_desc;
typedef struct { const uint8_t *p; size_t n, pos, live; } M;
static void *a_(void *u, size_t n) { M *m = u; void *p; if (n > (64u << 20)) return NULL; p = malloc(n ? n : 1); if (p) m->live++; return p; }
static void f_(void *u, void *p) { M *m = u; if (p) { m->live--; free(p); } }
static void *r_(void *u, void *p, size_t n) { (void)u; if (n > (64u << 20)) return NULL; return realloc(p, n ? n : 1); }
static int64_t rd_(void *u, maktabasauti_reader_t *rd, void *b, size_t n) { M *m = u; size_t k = m->n - m->pos; (void)rd; if (k > n) k = n; if (k) memcpy(b, m->p + m->pos, k); m->pos += k; return (int64_t)k; }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    M m = { data, size, 0, 0 };
    maktabasauti_host_t h; maktabasauti_stream_info_t info; void *st = NULL;
    static float pcm[1152 * 2];
    char tag[32]; size_t need, got; uint64_t actual; unsigned i;
    memset(&h, 0, sizeof h); h.struct_size = sizeof h; h.user = &m; h.alloc = a_; h.free = f_; h.realloc = r_; h.read = rd_;
    (void)maktabasauti_mpc_desc.probe(&maktabasauti_mpc_desc, data, size, NULL);
    if (maktabasauti_mpc_desc.open(&maktabasauti_mpc_desc, &h, NULL, &info, &st) != MAKTABASAUTI_OK) { if (m.live) abort(); return 0; }
    (void)maktabasauti_mpc_desc.get_tag(st, "title", tag, sizeof tag, &need);
    (void)maktabasauti_mpc_desc.get_tag(st, "replaygain_track_gain", tag, 4, &need);
    for (i = 0; i < 64; i++) { got = 0; if (maktabasauti_mpc_desc.read(st, pcm, 1152, &got) != MAKTABASAUTI_OK) break; if (got > 1152) abort(); }
    if (size > 8) {
        uint64_t target = ((uint64_t)data[size - 1] | ((uint64_t)data[size - 2] << 8) | ((uint64_t)data[size - 3] << 16)) % 200000u;
        if (target <= info.total_frames && maktabasauti_mpc_desc.seek(st, target, 0, &actual) == MAKTABASAUTI_OK) { got = 0; (void)maktabasauti_mpc_desc.read(st, pcm, 1152, &got); }
    }
    (void)maktabasauti_mpc_desc.reset(st);
    got = 0; (void)maktabasauti_mpc_desc.read(st, pcm, 64, &got);
    maktabasauti_mpc_desc.close(st);
    if (m.live) abort();
    return 0;
}
