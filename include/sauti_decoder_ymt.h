#ifndef SAUTI_DECODER_YMT_H
#define SAUTI_DECODER_YMT_H
/* ST-Sound sample-based YM sub-formats: MIX1 (digital sample blocks), YMT1 and YMT2 (sample tracker).
 * Signatures "MIX1LeOnArD!", "YMT1LeOnArD!", "YMT2LeOnArD!" at offset 0 of the (already LHA-expanded) data.  Output: 44100 Hz mono float PCM.
 * Original implementation from the published format descriptions (docs/YM_MIX1_YMT.md); no code imported. */
#include "sauti_decoder.h"
extern const SautiDecoderOps sauti_decoder_ymt_ops;
/* Borrowed, NUL-terminated header text: 0 title, 1 author, 2 comment (valid until decoder close; points into the caller's bytes). */
const char *sauti_decoder_ymt_text(const SautiDecoder *decoder,unsigned index);
/* "MIX1", "YMT1" or "YMT2"; NULL when the decoder is not a YMT-family decoder. */
const char *sauti_decoder_ymt_variant(const SautiDecoder *decoder);
/* Interpolation between neighbouring 8-bit samples: 1 (default) = linear, as in the ST-Sound reference's quality mode; 0 = plain sample-and-hold.  Takes effect for samples read afterwards; seek first for a deterministic restart. Returns 1 on success. */
int sauti_decoder_ymt_set_interpolation(const SautiDecoder *decoder,int linear);
/* 1 = reproduce the ST-Sound reference exactly: truncated 12-bit (MIX1) / 16-bit (YMT) playback steps (about 0.1% flat pitch at 7.8 kHz) and an integer number of output samples per tracker frame.
 * 0 (default) = exact rational steps and frame lengths.  Restarts at frame 0 and updates decoder->info.total_frames.  Returns 1 on success. */
int sauti_decoder_ymt_set_stsound_compat(SautiDecoder *decoder,int on);
#endif
