/* Public registry and exact seeks, including jumps over checkpoint boundaries. */
#include "maktabasauti/maktabasauti.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void compare(maktabasauti_decoder_t *d, const float *ref, unsigned ch, size_t start, size_t n) {
    float out[513 * 8];
    size_t done = 0;
    while (done < n) {
        size_t got = 0, want = 1 + done % 513;
        if (want > n - done) want = n - done;
        assert(maktabasauti_decoder_read(d, out, want, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_OK);
        assert(got && got <= want);
        for (size_t i = 0; i < got * ch; ++i) {
            size_t k = (start + done) * ch + i;
            if (out[i] != ref[k]) {
                fprintf(stderr, "sample %zu channel %zu: %.9g != %.9g\n", k/ch, k%ch, out[i], ref[k]);
                abort();
            }
        }
        done += got;
    }
}

int main(int argc, char **argv) {
    assert(argc == 2 || argc == 5 || argc == 6);
    maktabasauti_open_params_t p = {0};
    maktabasauti_decoder_t *d = NULL;
    p.struct_size = sizeof p;
    p.abi_version = MAKTABASAUTI_ABI_VERSION;
    assert(maktabasauti_io_from_file(argv[1], NULL, &p.io) == MAKTABASAUTI_OK);
    maktabasauti_result_t r = maktabasauti_decoder_open(&p, &d);
    if (argc == 2) {
        assert(r < 0 && !d);
        p.io.close(p.io.user);
        return 0;
    }
    if (r != MAKTABASAUTI_OK) fprintf(stderr, "open %s: %d\n", argv[1], r);
    assert(r == MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info = {0};
    info.struct_size = sizeof info;
    assert(maktabasauti_decoder_get_info(d, &info) == MAKTABASAUTI_OK);
    unsigned ch = (unsigned)atoi(argv[3]);
    assert(ch && ch <= 8 && info.channels == ch && info.sample_rate == (unsigned)atoi(argv[4]));
    if (argc == 6) assert(info.channel_mask == strtoul(argv[5], NULL, 0));
    assert(info.bits_per_sample == 16);
    if (strstr(argv[1], ".aifc")) {
        assert(!strcmp(info.codec_name, "ima4") && !strcmp(info.container_name, "aiff"));
        assert(info.flags & MAKTABASAUTI_STREAM_SEEKABLE);
    }
    if (strstr(argv[1], ".wav")) {
        assert(!strcmp(info.container_name, "wav"));
        assert(!strcmp(info.codec_name, strstr(argv[1], "adpcm_ms") ? "adpcm-ms" : "adpcm-ima"));
    }
    FILE *f = fopen(argv[2], "rb");
    assert(f && !fseek(f, 0, SEEK_END));
    long len = ftell(f);
    assert(len > 0 && (size_t)len == info.total_frames * ch * sizeof(float));
    rewind(f);
    float *ref = malloc((size_t)len);
    assert(ref && fread(ref, 1, (size_t)len, f) == (size_t)len);
    fclose(f);
    size_t n = info.total_frames;
    maktabasauti_decoder_t *other = NULL;
    assert(maktabasauti_io_from_file(argv[1], NULL, &p.io) == MAKTABASAUTI_OK);
    assert(maktabasauti_decoder_open(&p, &other) == MAKTABASAUTI_OK);
    compare(other, ref, ch, 0, 1);
    size_t targets[] = {n-1, 0, 499, 500, 501, 504, 505, 506, 1011, 1012, 1013, 1016, 1017, 1018, 2035, 2036, 2040, 2041, 63, 64, 65, 16383, 16384, 16385, 32768, 127, 16384, n};
    uint64_t actual;
    for (size_t i = 0; i < sizeof targets / sizeof *targets; i++) {
        size_t t = targets[i];
        if (t > n) continue;
        assert(maktabasauti_decoder_seek(d, t, MAKTABASAUTI_SEEK_EXACT, &actual) == MAKTABASAUTI_OK && actual == t);
        compare(d, ref, ch, t, n-t > 193 ? 193 : n-t);
    }
    assert(maktabasauti_decoder_seek(d, n+1, MAKTABASAUTI_SEEK_EXACT, &actual) == MAKTABASAUTI_E_OUT_OF_RANGE);
    float end[8]; size_t got;
    assert(maktabasauti_decoder_read(d, end, 1, MAKTABASAUTI_FORMAT_F32, &got) == MAKTABASAUTI_EOF && got == 0);
    assert(maktabasauti_decoder_reset(d) == MAKTABASAUTI_OK);
    compare(d, ref, ch, 0, n);
    compare(other, ref, ch, 1, n-1);
    maktabasauti_decoder_close(other);
    maktabasauti_decoder_close(d);
    free(ref);
    return 0;
}
