# Opus in Sauti

MaktabaSauti has an in-house Ogg Opus decoder (`src/decoders/modern/opus/`,
RFC 6716 / 7845). The range decoder is NASM (`sauti_opus_range.asm`); CELT
inverse MDCT / window / OLA and de-emphasis are NASM (`sauti_opus_celt_imdct.asm`);
the CELT comb / pitch post-filter is NASM (`sauti_opus_celt_comb.asm`); Haar,
renormalise, denormalise-bands and stereo merge are NASM (`sauti_opus_celt_bands.asm`).
Spreading (exp-rotation, Hadamard) is NASM (`sauti_opus_celt_spread.asm`); PLC LPC/autocorr/FIR/IIR
is NASM (`sauti_opus_celt_plc.asm`); PVQ is NASM (`sauti_opus_celt_pvq.asm`); band-energy
unquant is NASM (`sauti_opus_celt_energy.asm`); bit allocation and TF are NASM
(`sauti_opus_celt_alloc.asm`); theta / band-split helpers are NASM
(`sauti_opus_celt_theta.asm`); band-shape decode is NASM
(`sauti_opus_celt_qband.asm`); anti-collapse is NASM
(`sauti_opus_celt_collapse.asm`); pitch search is NASM
(`sauti_opus_celt_pitch.asm`). SILK NLSF/LPC (nlsf_decode, nlsf2a, bwexpander,
analysis filter, inverse prediction gain, sum_sqr_shift) is NASM
(`sauti_opus_silk_nlsf.asm`). SILK pulse shell coding (decode_pulses, shell
decoder, signs) is NASM (`sauti_opus_silk_pulses.asm`). SILK resampler to
48 kHz (up2 HQ IIR + 12-phase FIR) is NASM (`sauti_opus_silk_resample.asm`).
SILK stereo M/S (predictor decode, mid/side to L/R) is NASM
(`sauti_opus_silk_stereo.asm`). SILK decode_core (excitation, LTP, LPC
synthesis) is NASM (`sauti_opus_silk_core.asm`). SILK PLC and CNG
(reset, conceal, glue, comfort noise) are NASM (`sauti_opus_silk_plc.asm`).
SILK indices and parameters (gains, pitch, NLSF interp, LTP VQ) are NASM
(`sauti_opus_silk_params.asm`). SILK decode_frame, set_fs and dec_reset are NASM
(`sauti_opus_silk_frame.asm`). SILK packet decode and reset are NASM
(`sauti_opus_silk_decode.asm`). CELT `quant_all_bands` is NASM
(`sauti_opus_celt_allbands.asm`); CELT synthesis (denormalise + IMDCT loop + sat)
and the PLC prefilter fold are NASM (`sauti_opus_celt_synth.asm`). CELT packet-loss
concealment glue is NASM (`sauti_opus_celt_lost.asm`); CELT packet decode is NASM
(`sauti_opus_celt_decode.asm`). CELT state (`new` / `free` / `reset` / window /
conceal / MDCT tables) is NASM (`sauti_opus_celt_state.asm`). SILK `new` / `free`
are NASM (`sauti_opus_silk_decode.asm`). Opus packet parse, hybrid glue, fade
and decoder `new` / `free` / `reset` / `decode` / `conceal` are NASM
(`sauti_opus_decoder.asm`). Ogg CRC, ident, probe, header gain, page demux,
OpusTags, link parse, load, produce, fill_info, read and seek are NASM
(`sauti_opus_ogg.asm`), including RFC 7845 mapping family 1 and 255
(multistream, RFC 6716 App B self-delimited packets, channel map, 255 =
silence). Packet duration walks every stream so a fat concatenated packet
does not look like one 1275-byte frame. A skipped Ogg page (`L->holes`)
inserts `Pkt.hole` from the granule gap; `produce` plays SILK LBRR of the
next packet once (`decode_fec`), then PLC, then the packet. Hole fixtures
cover NB mono, WB stereo SILK, and hybrid (mono and stereo). Chained Ogg
(RFC 7845) is a sequence of complete links: after the last frame of a link
the next `read` returns 0 frames and `E_FORMAT_CHANGED`, `get_info` describes
the new link, and `reset` returns to the first. RFC 7845 `R128_TRACK_GAIN`
and `R128_ALBUM_GAIN` (signed Q7.8 decimal comments) are added to the
OpusHead output gain; track wins when both are present. Remaining C is
the MaktabaSauti callback table (probe remaps arguments; the rest are thin
wrappers).
Output is 48 kHz interleaved float PCM. Surround files keep
`channel_mask = 0` because the buffer order is the Opus/Vorbis map, not WAVE.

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

A host without `input_flags`, or with `MAKTABASAUTI_INPUT_SEEKABLE`, still
slurps the file at open. A live host (flags present and not seekable) pulls
Ogg pages on demand: `total_frames` is `UNKNOWN_LENGTH`, `STREAM_LIVE` is set,
`seek`/`reset` return `E_NOT_SEEKABLE`, and `E_WOULD_BLOCK` is retryable.
Demuxed Ogg bytes, consumed packet payloads and consumed Pkt rows are dropped,
so `file`, `blob` and the packet table stay O(page) on a long stream
(`live_long` is 16 s). Granule accounting continues from the remaining
packets' `start` (or `dur_total` when the finished prefix is empty).

Host option `opus.downmix` (`stereo` / `on` / `1` / `2`) folds family 1
surround (Vorbis 3–8 channel order, ITU-R BS.775 coefficients: center and
surround × 1/√2, LFE × 1/2) to stereo after mix and header/R128 gain.
Family 255 uses an even/odd equal-power fold of non-silent map entries.
Default is off, so `surr_*` tests stay full-channel. `fill_info` then
reports 2 channels and `LAYOUT_STEREO`.

`make PORTABLE=1 OBJDIR=build_portable test-opus` (also `make test-opus-portable`)
builds the same suite from the C twins in `src/portable/` with no NASM.
`real_st` is a 0.5 s stereo mix encoded with default `opusenc --bitrate 96`
(CELT FB); `real_speech` is 0.5 s mono `opusenc --speech --bitrate 24` (hybrid).
References are `opusdec --float --rate 48000`.

RFC 8251 decoder vectors live in `tests/data/opus/rfc8251/` (the 12 `.bit`
opus_demo dumps; PCM `.dec` is not vendored). `make test-opus` decodes all of
them and, when `libopus.so.0` is present, compares float output to libopus.

WebM / Matroska Opus (`A_OPUS`) is a separate module (`maktabasauti_opus_webm_desc`,
`sauti_opus_webm.asm`). CodecPrivate is OpusHead, CodecDelay is pre-skip in
nanoseconds, DiscardPadding trims the end. SimpleBlock / Block packets (with
Xiph, EBML and fixed lacing) feed the same decoder core. Fixtures are ffmpeg
`-c:a copy` remuxes of the Ogg files (`celt_*`, `silk_*`, `hybrid_fb_st_10`,
`real_st`, `surr_3`/`4`/`51`/`71`/`255`/`3_sil`); PCM is compared to the
matching Ogg `.f32`. `check_webm_lacing` builds Xiph / EBML / fixed SimpleBlocks
in memory from `celt_mo_20.opus` (last BlockGroup + DiscardPadding) and checks
the same `.f32`. `check_webm_reject` covers ContentEncodings, missing `A_OPUS`,
empty CodecPrivate, and a truncated prefix. Probe score 90 when the prefix has EBML and `A_OPUS`
(above AAC Matroska's 55). Seekable hosts slurp at open. A host without
`INPUT_SEEKABLE` pulls clusters incrementally (`UNKNOWN_LENGTH`, `STREAM_LIVE`,
seek/reset `E_NOT_SEEKABLE`, retryable `E_WOULD_BLOCK`); demuxed EBML,
consumed payloads and consumed WPkt rows are dropped so `file`/`blob` and
the packet table stay O(cluster).
Matroska SimpleTags (`TagName` + `TagString`) plus Segment Info `Title`
(ffmpeg writes `-metadata title=` there, not as a TITLE SimpleTag) are
`get_tag` comments, case-insensitive like Ogg. Missing key is
`E_UNSUPPORTED_FEATURE`. Fixture `celt_mo_20_tags.webm`.
