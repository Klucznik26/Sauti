#ifndef SAUTI_OPUS_SILK_H
#define SAUTI_OPUS_SILK_H
/* SILK layer of Opus (RFC 6716 section 4.2): the linear-predictive speech decoder in integer arithmetic (bit exact with the reference), 8 / 12 / 16 kHz internal rates, 10..60 ms
 * packets of 1..3 frames, mono or mid/side stereo, in-band forward error correction (LBRR), packet loss concealment and comfort noise, and the resampler to 48 kHz. */
#include "sauti_opus_range.h"
#include <stdint.h>

typedef struct SautiOpusSilk SautiOpusSilk;

enum {SAUTI_SILK_DECODE_NORMAL=0,SAUTI_SILK_PACKET_LOST=1,SAUTI_SILK_DECODE_LBRR=2};

typedef struct {
    int channels_api;         /* 1 or 2 output channels */
    int channels_internal;    /* 1 or 2 channels in the stream */
    int internal_rate_hz;     /* 8000, 12000 or 16000 */
    int payload_ms;           /* 10, 20, 40 or 60 (0 for a lost packet: 10 ms is assumed) */
} SautiSilkControl;

SautiOpusSilk *sauti_opus_silk_new(const SautiOpusMem *mem);
void sauti_opus_silk_free(SautiOpusSilk *s);
void sauti_opus_silk_reset(SautiOpusSilk *s);

/* Decodes one SILK frame (at most 20 ms) of the packet in `rd` and resamples it to 48 kHz: `pcm` receives `*samples` 16-bit samples per channel, interleaved for two output channels
 * (room for 960 per channel).  `new_packet`: the first call for this packet.  1 on success, 0 on error (invalid control). */
int sauti_opus_silk_decode(SautiOpusSilk *s,const SautiSilkControl *ctl,int lost_flag,int new_packet,SautiOpusRange *rd,int16_t *pcm,int *samples);
#endif
