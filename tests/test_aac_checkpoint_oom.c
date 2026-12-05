/* Exercise real heap-backed codec states with deterministic allocation failures.
 * Private engine access lets us verify failure atomicity independently of the
 * public API's sticky-error policy. No production fault-injection hooks. */
#include "../src/decoders/modern/aac/maktabasauti_aac_engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

extern const maktabasauti_codec_t maktabasauti_aac_mp4_desc;
void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t size);
static unsigned fail_at, allocations;
static int deny(void) { return fail_at && ++allocations == fail_at; }
void *__wrap_malloc(size_t n) { return deny() ? NULL : __real_malloc(n); }
void *__wrap_calloc(size_t n, size_t size) { return deny() ? NULL : __real_calloc(n, size); }
static dec_t *engine;
static int fail_initial_copy;
static unsigned usac_allocations;
static const maktabasauti_host_t *original_host;
static unsigned host_fail_at;
static void *MAKTABASAUTI_CALL checkpoint_alloc(void *user, size_t n) {
    if (++allocations == host_fail_at) return NULL;
    return original_host->alloc(user, n);
}
static void *MAKTABASAUTI_CALL initial_alloc(void *user, size_t n) {
    /* Classification constructs USAC twice (trial decode, then clean state).
     * The third instance is the initial seek checkpoint. */
    if (n == sizeof(SautiUsacState) && ++usac_allocations == 3u) return NULL;
    return original_host->alloc(user, n);
}
static maktabasauti_result_t MAKTABASAUTI_CALL capture_open(const maktabasauti_codec_t *self,
    const maktabasauti_host_t *host, maktabasauti_reader_t *rd,
    maktabasauti_stream_info_t *info, void **state) {
    maktabasauti_result_t r;
    maktabasauti_host_t fault_host = *host;
    if (fail_initial_copy) {
        original_host = host; fault_host.alloc = initial_alloc;
    }
    r = maktabasauti_aac_mp4_desc.open(self, fail_initial_copy ? &fault_host : host, rd, info, state);
    if (r == MAKTABASAUTI_OK) {
        engine = (dec_t *)*state;
        engine->host = host;
    }
    return r;
}
static void read_exact(dec_t *d, float *out, size_t n) {
    size_t done = 0;
    while (done < n) {
        size_t got = 0;
        assert(aac_eng_read(d, out + done * d->out_channels, n - done, &got) == MAKTABASAUTI_OK);
        assert(got); done += got;
    }
}
static maktabasauti_result_t reject_seek(dec_t *d, int64_t offset) {
    (void)d; (void)offset;
    return MAKTABASAUTI_E_NOT_SEEKABLE;
}
static void test(const char *path, unsigned clone_allocations) {
    maktabasauti_registry_t *registry = NULL;
    maktabasauti_codec_t codec = maktabasauti_aac_mp4_desc;
    maktabasauti_open_params_t params;
    maktabasauti_decoder_t *decoder = NULL;
    dec_t *saved;
    float *reference, *actual_pcm;
    uint64_t actual;
    size_t start, count, bytes;
    unsigned k;
    codec.open = capture_open;
    assert(maktabasauti_registry_create(NULL, &registry) == MAKTABASAUTI_OK);
    assert(maktabasauti_registry_add(registry, &codec) == MAKTABASAUTI_OK);
    memset(&params, 0, sizeof params);
    params.struct_size = sizeof params; params.abi_version = MAKTABASAUTI_ABI_VERSION;
    params.registry = registry; params.flags = MAKTABASAUTI_OPEN_NO_GAPLESS;
    if (strstr(path, "usac_x5")) {
        assert(maktabasauti_io_from_file(path, NULL, &params.io) == MAKTABASAUTI_OK);
        fail_initial_copy = 1; usac_allocations = 0;
        assert(maktabasauti_decoder_open(&params, &decoder) == MAKTABASAUTI_E_NO_MEMORY);
        assert(!decoder && usac_allocations == 3u);
        fail_initial_copy = 0;
        params.io.close(params.io.user);
    }
    assert(maktabasauti_io_from_file(path, NULL, &params.io) == MAKTABASAUTI_OK);
    assert(maktabasauti_decoder_open(&params, &decoder) == MAKTABASAUTI_OK);
    assert(engine && (engine->core.usac_hs || engine->core.lcm || engine->core.lcw || engine->core.hm || engine->core.tvq));
    start = engine->frame_pcm * 2u + 37u; count = start + 256u;
    bytes = count * engine->out_channels * sizeof(float);
    reference = (float *)malloc(bytes); actual_pcm = (float *)malloc(bytes);
    saved = (dec_t *)malloc(sizeof *saved);
    assert(reference && actual_pcm && saved);
    read_exact(engine, reference, count);
    {
        const aac_container_t *original = engine->cont;
        aac_container_t rejected = *original;
        rejected.seek_to = reject_seek;
        engine->cont = &rejected;
        memcpy(saved, engine, sizeof *saved);
        assert(aac_eng_seek(engine, 0, 0, &actual) == MAKTABASAUTI_E_NOT_SEEKABLE);
        assert(!memcmp(saved, engine, sizeof *saved));
        engine->cont = original;
    }
    for (k = 1; k <= clone_allocations; k++) {
        int64_t position;
        assert(aac_eng_seek(engine, 0, 0, &actual) == MAKTABASAUTI_OK);
        read_exact(engine, actual_pcm, start);
        assert(!memcmp(reference, actual_pcm, start * engine->out_channels * sizeof(float)));
        memcpy(saved, engine, sizeof *saved);
        position = engine->cont->position(engine);
        allocations = 0; fail_at = k; actual = UINT64_MAX;
        assert(aac_eng_seek(engine, 0, 0, &actual) == MAKTABASAUTI_E_NO_MEMORY);
        fail_at = 0;
        assert(actual == UINT64_MAX && !memcmp(saved, engine, sizeof *saved));
        assert(engine->cont->position(engine) == position);
        read_exact(engine, actual_pcm, 256);
        assert(!memcmp(reference + start * engine->out_channels, actual_pcm, 256u * engine->out_channels * sizeof(float)));
        /* Reset also preserves the live engine when its copy cannot be made. */
        memcpy(saved, engine, sizeof *saved);
        allocations = 0; fail_at = k;
        assert(aac_eng_reset(engine) == MAKTABASAUTI_E_NO_MEMORY);
        fail_at = 0;
        assert(!memcmp(saved, engine, sizeof *saved));
        /* Public errors are sticky; a successful retry must clear the error. */
        allocations = 0; fail_at = k;
        assert(maktabasauti_decoder_seek(decoder, 0, 0, &actual) == MAKTABASAUTI_E_NO_MEMORY);
        fail_at = 0;
        assert(maktabasauti_decoder_seek(decoder, 0, 0, &actual) == MAKTABASAUTI_OK && actual == 0);
        {
            size_t got = 0;
            assert(maktabasauti_decoder_read(decoder, actual_pcm, 256, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK);
            assert(got == 256 && !memcmp(reference, actual_pcm, got * engine->out_channels * sizeof(float)));
        }
    }
    if (engine->core.usac_hs) {
        /* Optional checkpoint allocation/copy failure must not stop audio. */
        for (k = 1; k <= 2; k++) {
            size_t checkpoints;
            engine->cp_stride = 64;
            assert(aac_eng_seek(engine, 0, 0, &actual) == MAKTABASAUTI_OK);
            checkpoints = engine->cp_count;
            engine->cp_stride = 1;
            {
                const maktabasauti_host_t *host = engine->host;
                maktabasauti_host_t fault_host = *host;
                original_host = host; fault_host.alloc = checkpoint_alloc;
                allocations = 0; host_fail_at = k;
                engine->host = &fault_host;
                read_exact(engine, actual_pcm, engine->frame_pcm + 1u);
                engine->host = host;
            }
            assert(allocations >= k && engine->cp_count == checkpoints);
            assert(!memcmp(reference, actual_pcm, (engine->frame_pcm + 1u) * engine->out_channels * sizeof(float)));
        }
    }
    maktabasauti_decoder_close(decoder);
    maktabasauti_registry_destroy(registry);
    free(saved); free(reference); free(actual_pcm);
    printf("checkpoint OOM: %s (%u allocation sites) OK\n", path, clone_allocations);
}
int main(void) {
    test("tests/data/usac_x5.m4a", 1);
    test("tests/data/ltp_c3.m4a", 1);
    test("tests/data/main_c3.m4a", 1);
    test("tests/data/aac_he_51.mp4", 5);
    test("tests/data/twinvq/twinvq_m22k.mp4", 2);
    return 0;
}
