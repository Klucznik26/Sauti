#ifndef SAUTI_OPUS_CELT_H
#define SAUTI_OPUS_CELT_H
/* CELT layer of Opus (RFC 6716 section 4.3), 48 kHz: MDCT frames of 2.5, 5, 10 and 20 ms, mono or stereo, band energies with prediction, PVQ shapes with folding, time-frequency
 * resolution switching, anti-collapse, pitch post-filter.  The state lives on the heap of the caller. */
#include "sauti_opus_range.h"
#include <stddef.h>

typedef struct SautiOpusCelt SautiOpusCelt;

/* channels: 1 or 2 channels of the output. */
SautiOpusCelt *sauti_opus_celt_new(unsigned channels,const SautiOpusMem *mem);
void sauti_opus_celt_free(SautiOpusCelt *st);
void sauti_opus_celt_reset(SautiOpusCelt *st);

/* Decodes one frame from the range decoder `rd` (positioned at the start of the CELT data; in hybrid mode after the SILK data).  `len` is the number of bytes of the whole frame (the
 * storage of rd), `start` the first coded band (0, or 17 in hybrid mode), `end` one past the last band (13, 17, 19 or 21 by bandwidth), `lm` the frame size (0..3: 2.5 << lm ms),
 * `stream_channels` 1 or 2.  `pcm` receives (120 << lm) interleaved float samples per output channel (full scale +-1).  1 on success, 0 when the frame is invalid.
 * With `accum`, nothing special: the output replaces the buffer. */
int sauti_opus_celt_decode(SautiOpusCelt *st,SautiOpusRange *rd,size_t len,int start,int end,int lm,unsigned stream_channels,float *pcm);

/* The packet was lost (`rd` absent) or empty (DTX): conceals one frame of `120 << lm` samples. */
int sauti_opus_celt_conceal(SautiOpusCelt *st,int lm,float *pcm);

/* The window of the MDCT overlap (120 samples), also used by the cross fades of the Opus layer. */
const float *sauti_opus_celt_window(const SautiOpusCelt *st);
#endif
