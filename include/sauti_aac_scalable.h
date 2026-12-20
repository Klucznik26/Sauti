#ifndef SAUTI_AAC_SCALABLE_H
#define SAUTI_AAC_SCALABLE_H
#include "sauti_aac_lc_synth.h"
#include <stddef.h>
#include <stdint.h>

/* AAC Scalable, audio object type 6 (ISO/IEC 14496-3:2001, 4.4.2.2 and 4.5.2.2).
 * One layer may be mono or stereo. Stereo uses the owned LC mid/side path:
 * mask 0, 1 or 2, applied after dequantization and before inverse TNS.
 * Mask 3 is reserved.
 * Two to eight layers are AAC-only mono (AAC-Only-M): one main element and
 * extension elements. Their reconstructed spectra are added. A stereo
 * extension, PNS, intensity, LTP, a core and TwinVQ are refused.
 * ER AAC Scalable (AOT 20) is a different object. 1024-sample frames only.
 * PCM is planar, one channel after another, scaled by 2^-16 like the public LC ADTS path. */

typedef enum {
    SAUTI_AAC_SCALABLE_OK = 0,
    SAUTI_AAC_SCALABLE_TRUNCATED = 1,
    SAUTI_AAC_SCALABLE_BAD = 2,
    SAUTI_AAC_SCALABLE_UNSUPPORTED = 3
} SautiAacScalableReason;

typedef struct {
    unsigned rate_index; /* 0..12, the 13 MPEG-4 rates; 1024-line tables */
    unsigned channels;   /* 1 or 2 */
    unsigned bits;       /* AudioSpecificConfig bits consumed */
} SautiAacScalableConfig;

typedef struct {
    SautiAacLcSynthesis channel[2];
    unsigned channels;
    unsigned rate_index;
    unsigned ready;
} SautiAacScalableState;

/* 1: this slice can decode the config. 0: not AOT 6, or the buffer ends early.
 * -1: AOT 6 with a tool this slice does not decode. *out changes only on 1. */
int sauti_aac_scalable_asc_parse(const uint8_t *asc, size_t length,
                                 SautiAacScalableConfig *out,
                                 SautiAacScalableReason *reason);

int sauti_aac_scalable_init(SautiAacScalableState *state, unsigned channels,
                            unsigned rate_index, unsigned previous_shape);

/* One access unit: aac_scalable_main_element(). 1 ok, 0 malformed, -1 unsupported.
 * On 0 and -1, *state and pcm are left unchanged. pcm holds channels*1024 floats. */
int sauti_aac_scalable_decode(SautiAacScalableState *state,
                              const uint8_t *au, size_t length,
                              const SautiAacScalableConfig *cfg,
                              float *pcm, SautiAacScalableReason *reason);

/* layers payloads for one frame, layer 0 first. 1 is the call above.
 * 2..8 is AAC-only mono: each payload after the first is an extension element.
 * On 0 and -1, *state and pcm are left unchanged. */
int sauti_aac_scalable_decode_layers(SautiAacScalableState *state,
                                     const uint8_t *const *au, const size_t *length,
                                     unsigned layers, const SautiAacScalableConfig *cfg,
                                     float *pcm, SautiAacScalableReason *reason);
#endif
