#ifndef SAUTI_AAC_SCALABLE_H
#define SAUTI_AAC_SCALABLE_H
#include "sauti_aac_lc_synth.h"
#include "sauti_aac_ltp.h"
#include <stddef.h>
#include <stdint.h>

/* AAC Scalable, audio object type 6 (ISO/IEC 14496-3:2001, 4.4.2.2 and 4.5.2.2).
 * One layer may be mono or stereo. Stereo uses the owned LC mid/side path:
 * mask 0, 1 or 2, applied after dequantization and before inverse TNS.
 * Mask 3 is reserved.
 * Two to eight layers are either AAC-only mono or AAC-only stereo. Stereo
 * layers add the inverse-quantized spectra, then one mid/side runs on the
 * sum. A layer's mask covers bands from the previous stereo max_sfb upward.
 * A mono prefix followed by stereo is sauti_aac_scalable_decode_fss.
 * Serial TNS on that transition follows table 4.104.
 * LTP (4.6.7) runs on the lowest GA layer, long windows and eight short
 * windows. Mono covers one layer, a mono stack, and the mono main of the
 * FSS transition. Stereo covers one layer and an AAC-only stereo stack:
 * mid/side of that layer, then LTP. The predictor state is that layer's
 * own time output. PNS and intensity on more than one layer, a core and
 * TwinVQ stay refused.
 * ER AAC Scalable (AOT 20) is a different object. Frames are 1024 lines,
 * or 960 when frameLengthFlag is set. Long-window LTP on 960 uses its own
 * history in the same buffer. A 960-line short window reads the same 2001
 * short ltp_data and predicts with a 240-point MDCT.
 * PCM is planar, one channel after another, scaled by 2^-16 like the public
 * LC ADTS path. A frame holds channels*1024 or channels*960 floats. */

typedef enum {
    SAUTI_AAC_SCALABLE_OK = 0,
    SAUTI_AAC_SCALABLE_TRUNCATED = 1,
    SAUTI_AAC_SCALABLE_BAD = 2,
    SAUTI_AAC_SCALABLE_UNSUPPORTED = 3
} SautiAacScalableReason;

typedef struct {
    unsigned rate_index; /* 0..12, the 13 MPEG-4 rates */
    unsigned channels;   /* 1 or 2 */
    unsigned frame960;   /* 0: 1024 lines. 1: frameLengthFlag, 960 lines and eight windows of 120 */
    unsigned bits;       /* AudioSpecificConfig bits consumed */
} SautiAacScalableConfig;

typedef struct {
    SautiAacLcSynthesis channel[2];
    SautiAacLcSynthesis base[2]; /* first GA layer, for the LTP time update */
    SautiAacLtpState ltp[2];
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
 * On 0 and -1, *state and pcm are left unchanged. pcm holds channels*1024
 * floats, or channels*960 when cfg->frame960 is set. */
int sauti_aac_scalable_decode(SautiAacScalableState *state,
                              const uint8_t *au, size_t length,
                              const SautiAacScalableConfig *cfg,
                              float *pcm, SautiAacScalableReason *reason);

/* ER AAC Scalable (AOT 20), layer zero, epConfig=0, no VCB11, RVLC
 * or HCR. Use the ER decoder for this ASC, including stereo without TNS.
 * Same return convention, output layout and failure atomicity as AOT 6. */
int sauti_aac_scalable_er_asc_parse(const uint8_t *asc, size_t length,
                                    SautiAacScalableConfig *out, SautiAacScalableReason *reason);
int sauti_aac_scalable_er_decode(SautiAacScalableState *state,
                                 const uint8_t *au, size_t length,
                                 const SautiAacScalableConfig *cfg,
                                 float *pcm, SautiAacScalableReason *reason);

/* Explicit ER configuration for section, scale factor and spectral resilience. */
typedef struct {
    SautiAacScalableConfig base;
    unsigned vcb11, rvlc, hcr;
} SautiAacErScalableConfig;
int sauti_aac_scalable_er_config(const uint8_t *asc,size_t length,
    SautiAacErScalableConfig *out,SautiAacScalableReason *reason);
int sauti_aac_scalable_er_frame(SautiAacScalableState *state,const uint8_t *au,
    size_t length,const SautiAacErScalableConfig *cfg,float *pcm,SautiAacScalableReason *reason);

/* AOT 20 epConfig 0, one to eight AAC-only layers with a common layout.
 * Parse each ASC with its expected zero-based layer index. Pass parallel
 * arrays of AUs, sizes and configs, base first. No FSS, PNS or intensity
 * in a stack. Failure preserves state and PCM. */
int sauti_aac_scalable_er_layer_config(const uint8_t *asc,size_t length,unsigned layer,
    SautiAacErScalableConfig *out,SautiAacScalableReason *reason);
int sauti_aac_scalable_er_layers(SautiAacScalableState *state,const uint8_t *const *au,
    const size_t *length,unsigned layers,const SautiAacErScalableConfig *cfg,
    float *pcm,SautiAacScalableReason *reason);

/* AOT 20 layer zero, epConfig 1, no RVLC. Use only with a joined raw
 * AU in sensitivity order, without padding between classes. These functions
 * form a pair distinct from the epConfig 0 API. */
int sauti_aac_scalable_ep1_config(const uint8_t *asc,size_t length,
    SautiAacErScalableConfig *out,SautiAacScalableReason *reason);
int sauti_aac_scalable_ep1_frame(SautiAacScalableState *state,const uint8_t *au,
    size_t length,const SautiAacErScalableConfig *cfg,float *pcm,SautiAacScalableReason *reason);

/* Already demultiplexed epConfig 1 fields. MSB first, exactly ceil(bits/8)
 * bytes, unused low bits ignored. Each span covers all channels. Empty
 * filters or spectrum may use NULL. No RVLC, extension data or padding
 * included in the declared bit counts. Borrowed only for the call. */
typedef struct { const uint8_t *data; size_t bytes,bits; } SautiAacScalableSpan;
typedef struct {
    SautiAacScalableSpan window_ms, channel_side, filters, spectrum;
} SautiAacScalableClasses;
int sauti_aac_scalable_ep1_classes(SautiAacScalableState *state,
    const SautiAacScalableClasses *classes,const SautiAacErScalableConfig *cfg,
    float *pcm,SautiAacScalableReason *reason);

/* layers payloads for one frame, layer 0 first. 1 is the call above.
 * 2..8 is AAC-only mono or AAC-only stereo. Each payload after the first
 * is an extension element. On 0 and -1, *state and pcm are left unchanged. */
int sauti_aac_scalable_decode_layers(SautiAacScalableState *state,
                                     const uint8_t *const *au, const size_t *length,
                                     unsigned layers, const SautiAacScalableConfig *cfg,
                                     float *pcm, SautiAacScalableReason *reason);

/* AAC-only mono layers, then one or more AAC stereo layers (figure 4.4).
 * mono_layers is the length of the mono prefix and is at least 1 and
 * below layers. The state and cfg are stereo: the output is L and R.
 * diff_control_lr == 0 adds 2*M into that channel. An M/S band adds M
 * into the mid instead. Serial TNS runs after that inverse mid/side.
 * ltp_data on the mono main, long or short, is applied to that layer before
 * the add. The predictor state is that layer's time output.
 * On 0 and -1, *state and pcm are left unchanged. */
int sauti_aac_scalable_decode_fss(SautiAacScalableState *state,
                                  const uint8_t *const *au, const size_t *length,
                                  unsigned layers, unsigned mono_layers,
                                  const SautiAacScalableConfig *cfg,
                                  float *pcm, SautiAacScalableReason *reason);
#endif
