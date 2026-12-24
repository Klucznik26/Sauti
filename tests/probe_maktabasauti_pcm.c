/* Plays FILE through the public SDK: one byte with the channel count, then
 * s16 samples on standard output. Used by the reference comparisons.
 * usage: probe_maktabasauti_pcm FILE SECONDS RATE */
#include "maktabasauti/maktabasauti.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    static int16_t pcm[2 * 4410];
    if (argc != 4) return 1;
    maktabasauti_io_t io;
    if (maktabasauti_io_from_file(argv[1], NULL, &io)) return 2;
    maktabasauti_option_t rate = {"sample_rate", argv[3]};
    maktabasauti_open_params_t params = {0};
    params.struct_size = sizeof params; params.abi_version = MAKTABASAUTI_ABI_VERSION;
    params.io = io; params.name_hint = argv[1]; params.options = &rate; params.option_count = 1;
    maktabasauti_decoder_t *decoder = NULL;
    if (maktabasauti_decoder_open(&params, &decoder)) return 3;
    maktabasauti_stream_info_t info = {0};
    info.struct_size = sizeof info;
    if (maktabasauti_decoder_get_info(decoder, &info) || info.channels < 1 || info.channels > 2) return 4;
    putchar((int)info.channels);
    size_t want = (size_t)atoi(argv[2]) * (size_t)atoi(argv[3]), got = 0;
    for (size_t done = 0; done < want; done += got) {
        size_t ask = want - done < 4410 ? want - done : 4410;
        if (maktabasauti_decoder_read(decoder, pcm, ask, MAKTABASAUTI_FORMAT_S16, &got) || !got) break;
        if (fwrite(pcm, 2u * info.channels, got, stdout) != got) return 5;
    }
    maktabasauti_decoder_close(decoder);
    return 0;
}
