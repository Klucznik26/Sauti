# Opus in Sauti

MaktabaSauti has an in-house Ogg Opus decoder (`src/decoders/modern/opus/`,
RFC 6716 / 7845). The range decoder is NASM (`sauti_opus_range.asm`); CELT
inverse MDCT / window / OLA and de-emphasis are NASM (`sauti_opus_celt_imdct.asm`);
the CELT comb / pitch post-filter is NASM (`sauti_opus_celt_comb.asm`); Haar,
renormalise, denormalise-bands and stereo merge are NASM (`sauti_opus_celt_bands.asm`).
Remaining CELT, SILK, hybrid, and the Ogg container stay in C beside them. Output is 48 kHz
interleaved float PCM.

The old player path `src/decoders/modern/sauti_decoder_opus.c` is still an
optional `opusfile` adapter (`SAUTI_HAVE_OPUSFILE`) for the SDL window. The
native module does not link libopus, libogg, or opusfile.

- Linux: `pkg-config opusfile` is checked by the Makefile. If found, Opus
  decoding is compiled into the regular Sauti window with
  `-DSAUTI_HAVE_OPUSFILE`. If absent, the application still builds and the
  pre-existing SDL2_mixer path remains the fallback.
- AyoOS / Windows: port or vendor `libogg`, `libopus`, and `opusfile` and
  enable `SAUTI_HAVE_OPUSFILE`. The decoder code itself uses no POSIX, SDL,
  PipeWire, or OS file I/O.
- The `OpusHead` signature is checked before the Vorbis probe, to avoid
  mistaking an Ogg Opus stream for Vorbis.

Test the decoder with a real Ogg Opus file:
```sh
make build/test_decoder_opus
./build/test_decoder_opus path/to/song.opus
```
A real-file test requires `opusfile` development headers/libs available at
build time. With that optional library missing, the no-argument test checks
only decoder API validity and rejection of malformed input. It does **not**
demonstrate that Opus decoding works.

Outstanding work: bundle the portable library stack for OS-independent
builds, validate real-world Opus files, improve streaming file reads, and test
seeking, chained streams, and multichannel downmix.
