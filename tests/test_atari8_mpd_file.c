/* Plays one file through the public SDK and writes interleaved S16 PCM to stdout; a one-line summary goes to stderr.
 * Used by tests/run_atari8_mpd_file_test.sh, which compares both with recorded results. */
#include <stdio.h>
#include <string.h>
#include "maktabasauti/maktabasauti.h"
int main(int argc, char **argv)
{
    static short pcm[8192];
    maktabasauti_open_params_t params;
    maktabasauti_stream_info_t info;
    maktabasauti_decoder_t *decoder;
    maktabasauti_result_t result;
    unsigned long long frames = 0;
    int peak = 0;
    if (argc != 2) return 2;
    memset(&params, 0, sizeof params);
    params.struct_size = sizeof params;
    params.abi_version = MAKTABASAUTI_ABI_VERSION;
    params.name_hint = argv[1];
    if ((result = maktabasauti_io_from_file(argv[1], NULL, &params.io)) != MAKTABASAUTI_OK ||
        (result = maktabasauti_decoder_open(&params, &decoder)) != MAKTABASAUTI_OK) {
        fprintf(stderr, "open: %s\n", maktabasauti_result_name(result));
        return 1;
    }
    memset(&info, 0, sizeof info);
    info.struct_size = sizeof info;
    if (maktabasauti_decoder_get_info(decoder, &info) != MAKTABASAUTI_OK || !info.channels) return 1;
    for (;;) {
        size_t got = 0, i;
        result = maktabasauti_decoder_read(decoder, pcm, 8192 / info.channels, MAKTABASAUTI_FORMAT_S16, &got);
        if (got && fwrite(pcm, sizeof *pcm * info.channels, got, stdout) != got) return 1;
        for (i = 0; i < got * info.channels; i++) { int v = pcm[i] < 0 ? -pcm[i] : pcm[i]; if (v > peak) peak = v; }
        frames += got;
        if (result != MAKTABASAUTI_OK || !got || frames > 48000ULL * 900) break;
    }
    fprintf(stderr, "codec=%s rate=%u channels=%u frames=%llu peak=%d end=%s\n", info.codec_name,
            (unsigned)info.sample_rate, (unsigned)info.channels, frames, peak, maktabasauti_result_name(result));
    maktabasauti_decoder_close(decoder);
    return 0;
}
