#ifndef SAUTI_AAC_ER_H
#define SAUTI_AAC_ER_H
#include "sauti_aac_cpe.h"
#include "sauti_aac_syntax.h"
#include "sauti_aac_layout.h"
#include <stddef.h>
#include <stdint.h>

/* Error-resilient AAC family without the resilience tools: AAC-LD (audio object type 23) and AAC-ELD (39) with epConfig 0 and no section/scalefactor/spectral resilience
 * (what fdkaac and FFmpeg produce and decode).  An access unit is one raw frame with NO ADTS header and NO element ids: the elements come in the order of the
 * channel_configuration (1 = one SCE, 2 = one CPE), each starting with a 4-bit element_instance_tag (AAC-LD only).  The frame holds 512 or 480 samples per channel.
 *   AAC-LD : ics_info as AAC-LC but only ONLY_LONG windows; window_shape 0 = sine window with full overlap, 1 = low-overlap sine window; pulse and gain-control bits present,
 *            TNS data after the gain-control bit.
 *   AAC-ELD: ics_info is only max_sfb; a CPE is always common_window; no pulse, no gain control; the filterbank is the low-delay MDCT with the ELD window (N = 512 or 480). */
#define SAUTI_AAC_AOT_ER_LD 23u
#define SAUTI_AAC_AOT_ER_ELD 39u

typedef struct {
    unsigned aot;              /* 23 or 39 */
    unsigned rate_index;       /* MPEG-4 sampling_frequency_index of the core: 3..7 (48 .. 22.05 kHz) */
    unsigned frame480;         /* 0 = 512 lines per frame, 1 = 480 */
    unsigned channel_config;   /* 1 or 2 */
} SautiAacErConfig;

typedef struct {
    unsigned prev_shape;       /* AAC-LD: the window shape of the previous frame (the left half of a window comes from it, the right half from the current frame) */
    float overlap[1536];       /* AAC-LD: n floats; AAC-ELD: 3n floats (the window spans four frames) */
    unsigned initialized;
} SautiAacErChannel;

typedef struct {
    SautiAacErChannel channel[2];
    uint32_t pns_seed;
} SautiAacErState;

/* AudioSpecificConfig of AAC-LD (23) and AAC-ELD (39): the part of ISO/IEC 14496-3 1.6 that matters here.  1 parsed, 0 malformed, -1 a feature this decoder does not have:
 * a program_config_element instead of a channel_configuration, error protection (epConfig != 0), the error-resilience flags (section / scalefactor / spectral data resilience),
 * an explicit sampling frequency, dependsOnCoreCoder.  `ld_sbr` is set for AAC-ELD with the low-delay SBR tool (not decoded yet: the caller must refuse such streams). */
typedef struct {
    unsigned aot;              /* 23 or 39 */
    unsigned rate_index;       /* 0..12 */
    unsigned channel_config;   /* 0..7 as transmitted */
    unsigned frame480;
    unsigned ld_sbr;           /* ELD only: ldSbrPresentFlag */
    unsigned ld_sbr_downsampled; /* ELD only: ldSbrSamplingRate (1 = the SBR output has twice the core rate) */
    unsigned ld_sbr_crc;
    SautiAacSbrHeader ld_header; /* ELD with SBR: the (first) ld_sbr_header() of the configuration (valid when ld_sbr) */
    unsigned ld_sac_len;       /* ELD only: ELDEXT_LDSAC (ELD v2, MPEG Surround 212): the bytes of its SpatialSpecificConfig, 0 = none */
    uint8_t ld_sac[64];
    unsigned bits;             /* number of bits the configuration occupies (a LATM StreamMuxConfig continues right after it) */
} SautiAacErAsc;
int sauti_aac_er_asc_parse(const uint8_t *asc,size_t length,SautiAacErAsc *out);

/* AAC-LD / ELD access units cannot be written in ADTS (the profile field has 2 bits), and the engine passes frames in ADTS form, so containers wrap them in a 7-byte INTERNAL header that
 * is not valid ADTS: the `layer` field is 01 (always 00 in real ADTS), the profile field is 0 for AAC-LD (23), 1 for AAC-ELD (39), 2 for AAC-LC with 960-line frames (aot 2, sauti_aac_lcn.h) and 3 for AAC Main (aot 1, same decoder; with the private bit set: AAC LTP, aot 4), the private bit is the 480-line (LD / ELD) frame flag; sampling
 * frequency index, channel configuration and frame length are as in ADTS.  The header never leaves the engine.  Returns the frame length (7 + au_length). */
static inline size_t sauti_aac_er_wrap_header(uint8_t out[7],unsigned aot,unsigned rate_index,unsigned channel_config,unsigned frame480,uint32_t au_length){
    const size_t l=7u+au_length;
    const size_t lf=l>8191u?8191u:l;                                                     /* the length field is 13 bits; the caller uses the returned length (wide layouts have longer access units) */
    out[0]=0xff;out[1]=0xf3;
    out[2]=(uint8_t)(((aot==2u?2u:((aot==1u||aot==3u||aot==4u||aot==17u||aot==19u)?3u:(aot==SAUTI_AAC_AOT_ER_ELD?1u:0u)))<<6)|(rate_index<<2)|((((aot==4u)?1u:((aot==1u||aot==17u||aot==19u)?0u:frame480))&1u)<<1)|((channel_config>>2)&1u));
    out[3]=(uint8_t)(((channel_config&3u)<<6)|(((aot==1u||aot==17u||aot==100u||aot==101u||aot==103u||aot==104u||aot==22u)?(frame480&1u):0u)<<4)|((lf>>11)&3u));        /* Main with 960 lines: the `home` bit */
    out[4]=(uint8_t)(lf>>3);
    out[5]=(uint8_t)(((lf&7u)<<5)|0x1fu);
    out[6]=(uint8_t)(aot==17u?0x40u:(aot==19u?0x44u:(aot==42u?0x48u:(aot==3u?0x4cu:(aot==100u?0x50u:(aot==101u?0x54u:(aot==102u?0x58u:(aot==103u?0x5cu:0xfcu))))))));                                          /* the buffer-fullness field carries the ER LC / ER LTP code (real values are 0x3f in the top six bits) */
    if(aot==20u)out[6]=0x6cu; /* ER Scalable, same frameLengthFlag as AOT 6 */
    if(aot==6u)out[6]=0x68u; /* Scalable: frameLengthFlag in byte 2, bit 1 */
    if(aot==22u)out[6]=0x60u; /* BSAC, internal tag 0x18; home bit = 960 lines */
    if(aot==104u)out[6]=0x64u; /* ER TwinVQ, internal tag 0x19; home bit = 960 lines */
    return l;
}

/* Number of samples per channel in one frame of this configuration (512 or 480); 0 for an unsupported configuration. */
unsigned sauti_aac_er_frame_samples(const SautiAacErConfig *config);
void sauti_aac_er_state_init(SautiAacErState *state);

/* Decode one access unit to interleaved float PCM (channels x frame_samples).  Atomic: on failure the state and `pcm` are unchanged.
 * 1 decoded, 0 malformed / truncated, -1 valid but unsupported tool (gain control, LTP, ...). */
/* The same, and *end_bit (when not NULL) receives the bit position after the channel element(s): what follows is the SBR payload of AAC-ELD with the low-delay SBR tool (sauti_aac_sbr_payload_ld_parse). */
int sauti_aac_er_decode_ex(const SautiAacErConfig *config,SautiAacErState *state,const uint8_t *au,size_t length,float *pcm,SautiAacReason *reason,size_t *end_bit);
int sauti_aac_er_decode(const SautiAacErConfig *config,SautiAacErState *state,
                        const uint8_t *au,size_t length,float *pcm,SautiAacReason *reason);
#endif
