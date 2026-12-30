/* AAC Scalable (ISO/IEC 14496-3:2001, 4.4.2.2 tables 4.13-4.16 and 4.5.2.2).
 * One layer is an aac_scalable_main_element: the window side information sits in the header,
 * and each channel is individual_channel_stream(common_window=1, scale_flag=1). Further
 * layers are extension elements, mono with mono and stereo with stereo. Stereo layers
 * add the inverse-quantized spectra, then one mid/side runs on that sum. Each layer's
 * mask covers only the bands from the previous stereo layer's max_sfb (table 4.54).
 * A mono prefix followed by stereo adds the mono spectrum through FSS (4.6.14.2):
 * 2*M where diff_control_lr is 0, and M into the mid where M/S is selected.
 * Serial TNS (4.6.9.5) then runs on L and R: the mono filter first, stopped at
 * the highest mono max_sfb, then the channel filter. The mono filter is skipped
 * on a channel whose own filter reaches below that band. The LC filterbank runs
 * once after that. Long-window LTP (4.6.7) is added on the lowest GA layer
 * before TNS. On mono that layer is the base of one layer, a mono stack, or
 * the FSS transition. On stereo it is one layer, or layer 0 of an AAC-only
 * stereo stack: that layer's own mid/side, then LTP. The buffer is that
 * layer's time output, not the sum, and LTP is not used together with a core.
 * Inverse TNS on an AAC-only mono or stereo stack uses the output layer's
 * max_sfb (4.6.9.3). The LTP history keeps the first layer's max_sfb.
 * Short-window LTP (4.6.7.3) uses the same layer and the same buffer. The
 * 4-bit relative lag is an unsigned value minus 8. frameLengthFlag selects
 * the owned 960-line filterbank (eight windows of 120). Long-window LTP on
 * that length keeps 2112 samples of history and a 960-sample overlap. A
 * short window on 960 still refuses a set ltp bit without reading it. The
 * 1024-line helpers stay as they are. No FAAD2, FDK, FFmpeg or OxideAV source. */
#include "sauti_aac_scalable.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_cpe.h"
#include "sauti_aac_dequant.h"
#include "sauti_aac_headers.h"
#include "sauti_aac_layout.h"
#include "sauti_aac_lc_sections.h"
#include "sauti_aac_pns.h"
#include "sauti_aac_scalefactors.h"
#include "sauti_aac_spectral_data.h"
#include <math.h>
#include <string.h>

static int take(const uint8_t *p, size_t n, size_t *pos, unsigned width, uint32_t *v) {
    return sauti_aac_bits_read_asm(p, n, pos, width, v);
}
#include "sauti_aac_scalable_hcr.h"
static int fail(SautiAacScalableReason *reason, SautiAacScalableReason why, int code) {
    if (reason) *reason = why;
    return code;
}
static unsigned tool_rate(const SautiAacScalableConfig *cfg) {
    return SAUTI_AAC_IDX(cfg->rate_index, cfg->frame960 ? SAUTI_AAC_LAYOUT_960 : SAUTI_AAC_LAYOUT_1024);
}
static unsigned frame_n(unsigned rate) {
    return SAUTI_AAC_IDX_LAYOUT(rate) == SAUTI_AAC_LAYOUT_960 ? 960u : 1024u;
}
static void slide_ltp(SautiAacLtpState *state, unsigned n, const float *pcm, const float *overlap) {
    if (n == 1024u) sauti_aac_ltp_update(state, pcm, overlap);
    else if (n == 960u) sauti_aac_ltp_update_960(state, pcm, overlap);
}
static int skip_bits(const uint8_t *p, size_t n, size_t *pos, uint64_t count) {
    while (count) {
        unsigned width = count > 16u ? 16u : (unsigned)count;
        uint32_t v = 0;
        if (!take(p, n, pos, width, &v)) return 0;
        count -= width;
    }
    return 1;
}

static int parse_asc(unsigned expected,unsigned expected_ep,unsigned expected_layer, SautiAacErScalableConfig *er_cfg, const uint8_t *asc, size_t length,
                                 SautiAacScalableConfig *out,
                                 SautiAacScalableReason *reason) {
    size_t pos = 0;
    uint32_t aot = 0, v = 0, sfi = 0, chan = 0, frame = 0, core = 0, ext = 0, layer = 0;
    if (!asc || !out || length == 0u || length > SIZE_MAX / 8u) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (!take(asc, length, &pos, 5, &aot)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (aot == 31u) {
        if (!take(asc, length, &pos, 6, &v)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        aot = 32u + v;
    }
    if (aot != expected) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (!take(asc, length, &pos, 4, &sfi)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (sfi == 15u) {
        /* Only exact matches can use our indexed band tables and timing. */
        static const unsigned hz[] = {
            96000, 88200, 64000, 48000, 44100, 32000, 24000,
            22050, 16000, 12000, 11025, 8000, 7350
        };
        if (!take(asc, length, &pos, 24, &v)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        for (sfi = 0; sfi < sizeof hz / sizeof hz[0]; ++sfi)
            if (hz[sfi] == v) break;
    }
    if (sfi > 12u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 4, &chan)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    /* A CELP/other core and program_config_element stay out of this slice.
     * frameLengthFlag is kept: 1 selects the 960-line filterbank. */
    if (chan != 1u && chan != 2u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 1, &frame)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (!take(asc, length, &pos, 1, &core)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (core) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 1, &ext)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (!take(asc, length, &pos, 3, &layer)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (layer != expected_layer) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    unsigned sections=0,rvlc=0,hcr=0;
    if (aot == 20u && !ext) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (ext) {
        uint32_t flag3 = 0;
        if (aot == 20u) {
            uint32_t tools;
            if (!take(asc, length, &pos, 3, &tools)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            sections=tools>>2;
            rvlc=(tools>>1)&1u;
            hcr=tools&1u;
            if (tools && !er_cfg) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        }
        if (!take(asc, length, &pos, 1, &flag3)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (flag3) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    }
    if (aot == 20u) {
        uint32_t ep;
        if (!take(asc, length, &pos, 2, &ep)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (ep!=expected_ep || (ep && rvlc)) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    }
    if(er_cfg){er_cfg->vcb11=sections;er_cfg->rvlc=rvlc;er_cfg->hcr=hcr;}
    out->rate_index = sfi;
    out->channels = chan;
    out->frame960 = frame;
    out->bits = (unsigned)pos;
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

int sauti_aac_scalable_asc_parse(const uint8_t *asc, size_t length,
                                 SautiAacScalableConfig *out, SautiAacScalableReason *reason) {
    return parse_asc(6u,0,0, NULL, asc, length, out, reason);
}

int sauti_aac_scalable_er_asc_parse(const uint8_t *asc, size_t length,
                                    SautiAacScalableConfig *out, SautiAacScalableReason *reason) {
    return parse_asc(20u,0,0, NULL, asc, length, out, reason);
}

int sauti_aac_scalable_init(SautiAacScalableState *state, unsigned channels,
                            unsigned rate_index, unsigned previous_shape) {
    if (!state || (channels != 1u && channels != 2u) || rate_index > 12u || previous_shape > 1u) return 0;
    memset(state, 0, sizeof(*state));
    for (unsigned ch = 0; ch < channels; ch++) {
        if (!sauti_aac_lc_synthesis_init(&state->channel[ch], previous_shape)) return 0;
        if (!sauti_aac_lc_synthesis_init(&state->base[ch], previous_shape)) return 0;
    }
    state->channels = channels;
    state->rate_index = rate_index;
    state->ready = 1u;
    return 1;
}

/* 1 ok, 0 truncated, -1 reserved bit set. */
static int fill_window(const uint8_t *au, size_t length, size_t *pos, SautiAacIcsInfo *ics) {
    uint32_t reserved = 1, seq = 0, shape = 0, max_sfb = 0, bit = 0;
    memset(ics, 0, sizeof(*ics));
    if (!take(au, length, pos, 1, &reserved)) return 0;
    if (reserved != 0u) return -1;
    if (!take(au, length, pos, 2, &seq) || !take(au, length, pos, 1, &shape)) return 0;
    ics->window_sequence = seq;
    ics->window_shape = shape;
    if (seq == 2u) {
        ics->window_count = 8u;
        if (!take(au, length, pos, 4, &max_sfb)) return 0;
        ics->max_sfb = max_sfb;
        ics->group_count = 1u;
        ics->group_length[0] = 1u;
        for (unsigned i = 1; i < 8u; i++) {
            if (!take(au, length, pos, 1, &bit)) return 0;
            if (bit) ics->group_length[ics->group_count - 1u]++;
            else ics->group_length[ics->group_count++] = 1u;
        }
    } else {
        ics->window_count = 1u;
        ics->group_count = 1u;
        ics->group_length[0] = 1u;
        if (!take(au, length, pos, 6, &max_sfb)) return 0;
        ics->max_sfb = max_sfb;
    }
    return 1;
}

/* ltp_short_used and the relative lag. The relative lag is 0 when the
 * 4-bit field is absent. Object type 4 never carries these fields. */
typedef struct {
    uint8_t used[8];
    int8_t rel[8];
} AacLtpShort;

/* 1: absent, or a parsed ltp_data(). 0: the buffer ends in the bit or the
 * payload. -1: a long window with max_sfb above the 40 used flags. A short
 * window, 1024 or 960 lines, reads ltp_lag, ltp_coef and the eight
 * ltp_short_used fields here. The shared parser stays long-only and also
 * parses a 960-line long window. */
static int read_ltp(const uint8_t *au, size_t length, size_t *pos, SautiAacIcsInfo *ics,
                    AacLtpShort *sh) {
    uint32_t present = 0;
    memset(sh, 0, sizeof *sh);
    if (!take(au, length, pos, 1, &present)) return 0;
    if (!present) return 1;
    if (ics->window_sequence == 2u) {
        uint32_t lag = 0, coef = 0;
        AacLtpShort parsed;
        memset(&parsed, 0, sizeof parsed);
        if (!take(au, length, pos, 11, &lag) || !take(au, length, pos, 3, &coef)) return 0;
        for (unsigned w = 0; w < 8u; w++) {
            uint32_t used = 0, flag = 0, raw = 0;
            if (!take(au, length, pos, 1, &used)) return 0;
            parsed.used[w] = (uint8_t)used;
            if (!used) continue;
            if (!take(au, length, pos, 1, &flag)) return 0;
            if (!flag) continue;
            if (!take(au, length, pos, 4, &raw)) return 0;
            parsed.rel[w] = (int8_t)((int)raw - 8);
        }
        ics->ltp_present = 1u;
        ics->ltp_lag = (uint16_t)lag;
        ics->ltp_coef = (uint8_t)coef;
        *sh = parsed;
        return 1;
    }
    if (ics->max_sfb > 40u) return -1;
    if (!sauti_aac_ltp_data_parse(au, length, pos, ics)) return 0;
    return 1;
}

/* A 1024-line long window stays on the object-type-4 helper. A short window
 * uses the 2001 fields, with a 240-point MDCT when the frame has 960 lines.
 * A 960-line long window uses the length-specific helper. A missing ltp_data
 * bit is a no-op. */
static int apply_ltp(const SautiAacLtpState *state, const SautiAacIcsInfo *ics, const AacLtpShort *sh,
                     unsigned rate, unsigned previous_shape, const SautiAacTnsData *tns, float spectral[1024]) {
    if (ics->window_sequence == 2u && ics->ltp_present) {
        if (SAUTI_AAC_IDX_LAYOUT(rate) == SAUTI_AAC_LAYOUT_960)
            return sauti_aac_ltp_apply_short_960(state, ics, sh->used, sh->rel, rate, previous_shape, tns, spectral);
        return sauti_aac_ltp_apply_short(state, ics, sh->used, sh->rel, rate, previous_shape, tns, spectral);
    }
    if (SAUTI_AAC_IDX_LAYOUT(rate) == SAUTI_AAC_LAYOUT_960 && ics->ltp_present)
        return sauti_aac_ltp_apply_960(state, ics, rate, previous_shape, tns, spectral);
    return sauti_aac_ltp_apply(state, ics, rate, previous_shape, tns, spectral);
}

/* extension_payload() after the channels. DRC would change the samples and is refused.
 * Types 13 and 14 are SBR in the later text; skipping them would drop the high band. */
static int take_extensions(const uint8_t *au, size_t length, size_t *pos) {
    if (*pos > length * 8u) return 0;
    while (length * 8u - *pos >= 8u) {
        uint32_t cnt = (uint32_t)((length * 8u - *pos) / 8u);
        uint32_t type = 0, nibble = 0, byte = 0;
        if (cnt == 0u) break;
        if (!take(au, length, pos, 4, &type)) return 0;
        if (type == 11u || type == 13u || type == 14u) return -1;
        if (type == 1u) {
            if (!take(au, length, pos, 4, &nibble) || nibble != 0u) return 0;
            for (uint32_t i = 0; i + 1u < cnt; i++) {
                if (!take(au, length, pos, 8, &byte) || byte != 0xa5u) return 0;
            }
        } else if (!skip_bits(au, length, pos, (uint64_t)(cnt - 1u) * 8u + 4u)) return 0;
    }
    return 1;
}

/* ISO 14496-3 RVLC. Keep independent bit budgets for the reversible
 * differences and the escape magnitudes. Only complete frames are accepted. */
typedef struct { size_t pos,end; } RvlSpan;
static int rvl_symbol(const uint8_t *au,size_t length,RvlSpan *span,int escape,int *value){
    /* Packed prefix codes: leading one marks the length. */
    static const unsigned delta[]={193,769,385,97,49,25,13,2,15,59,115,235,451,939,227};
    static const unsigned extra[]={6,4,14,10,30,63,47,45,125,93,89,88,248,184,498,370,
                                   998,742,1998,1487,3998,3999,2973,5944,23783,11890,47565};
    unsigned code=1;
    const unsigned *table=escape?extra:delta;
    for(unsigned width=1;width<=(escape?20u:9u);width++){
        uint32_t bit;
        if(span->pos==span->end || !take(au,length,&span->pos,1,&bit))return 0;
        code=2*code+bit;
        for(unsigned i=0;i<(escape?27u:15u);i++){
            if(code==table[i]){
                *value=escape?(int)i:(int)i-7;
                return 1;
            }
        }
        if(escape && width==19 && code>=524288+236736 && code<=524288+236740){
            *value=49+(int)(code-524288-236736);
            return 1;
        }
        if(escape && width==20 && code>=1048576+473482 && code<=1048576+473503){
            *value=27+(int)(code-1048576-473482);
            return 1;
        }
    }
    return 0;
}
static int rvl_difference(const uint8_t *au,size_t size,RvlSpan *sf,RvlSpan *esc,int *d){
    if(!rvl_symbol(au,size,sf,0,d))return 0;
    if(*d==7 || *d==-7){
        int extra;
        if(!rvl_symbol(au,size,esc,1,&extra))return 0;
        *d+=*d>0?extra:-extra;
    }
    return 1;
}
static int rvl_factors(HcrHeader *hcr,const uint8_t *au,size_t length,size_t *pos,unsigned gain,
                       unsigned short_win,const SautiAacSections *sections,SautiAacScaleFactors *out){
    uint32_t conceal,reverse,bits,has_esc,extra=0,first=0,last=0;
    int noise=0,intensity=0,spectral=0;
    for(unsigned i=0;i<sections->section_count;i++){
        unsigned cb=sections->sections[i].codebook;
        noise|=cb==13;
        intensity|=cb>=14;
        spectral|=cb>0 && cb<=11;
    }
    if(!take(au,length,pos,1,&conceal) || !take(au,length,pos,8,&reverse) ||
       !take(au,length,pos,short_win?11:9,&bits))return 0;
    if(noise){
        if(bits<9 || !take(au,length,pos,9,&first))return 0;
        bits-=9;
    }
    if(!take(au,length,pos,1,&has_esc) ||
       (has_esc && !take(au,length,pos,8,&extra)) ||
       (noise && !take(au,length,pos,9,&last)))return 0;
    if(!hcr_header(au,length,pos,hcr))return 0;
    if(bits+extra>length*8-*pos)return 0;
    RvlSpan sf={*pos,*pos+bits},esc={sf.end,sf.end+extra};
    int scale=(int)gain,energy=scale-90+(int)first-256,pan=0,initial=1;
    memset(out,0,sizeof *out);
    for(unsigned k=0;k<sections->section_count;k++){
        const SautiAacSection *s=&sections->sections[k];
        unsigned cb=s->codebook;
        for(unsigned b=s->first_sfb;b<s->end_sfb;b++){
            out->codebook[s->group][b]=(uint8_t)cb;
            if(!cb)continue;
            int d=0;
            if(cb==13 && initial)initial=0;
            else if(!rvl_difference(au,length,&sf,&esc,&d))return 0;
            int *v=cb==13?&energy:cb>=14?&pan:&scale;
            *v+=d;
            if(scale<0 || scale>255)return 0;
            out->value[s->group][b]=*v;
        }
    }
    if(intensity){
        int endpoint;
        if(!rvl_difference(au,length,&sf,&esc,&endpoint) || endpoint!=pan)return 0;
    }
    if(sf.pos!=sf.end || esc.pos!=esc.end || (spectral && scale!=(int)reverse) ||
       (noise && energy!=(int)reverse-90+(int)last-256))return 0;
    *pos=esc.end;
    return 1;
}

typedef struct {
    HcrHeader header;
    uint16_t limits[SAUTI_AAC_MAX_SECTIONS];
} ScSide;
static int channel_side(unsigned tools,const uint8_t *au,size_t length,size_t *pos,unsigned rate,
                        const SautiAacIcsInfo *ics,SautiAacSections *sections,
                        SautiAacScaleFactors *factors,ScSide *side){
    uint32_t gain = 0;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    if (!sauti_aac_band_offsets(rate, ics->window_sequence == 2u, &offsets, &bands) || ics->max_sfb > bands) return 0;
    if (!take(au, length, pos, 8, &gain)) return 0;
    unsigned vcb11=tools&1u;
    uint16_t *limits=side->limits;
    if(vcb11){
        if(!sauti_aac_vcb11_sections_parse(au,length,pos,ics,sections,limits))return 0;
    }else if (!sauti_aac_lc_sections_parse(au, length, pos, ics, sections)) return 0;
    HcrHeader header={0};
    HcrHeader *hcr=tools&4u?&header:NULL;
    if(tools&2u){
        if(!rvl_factors(hcr,au,length,pos,gain,ics->window_sequence==2,sections,factors))return 0;
    }else if (!sauti_aac_lc_scalefactors_parse(au, length, pos, gain, sections, factors)) return 0;
    if(!(tools&2u) && !hcr_header(au,length,pos,hcr))return 0;
    if(hcr && !(tools&8u) && header.bits>6144)return 0;
    side->header=header;
    return 1;
}
static int channel_spectrum(unsigned tools,const uint8_t *au,size_t length,size_t *pos,unsigned rate,
                            const SautiAacIcsInfo *ics,const SautiAacSections *sections,
                            const ScSide *side,int32_t quant[1024]){
    const uint16_t *offsets=NULL;
    unsigned bands=0,vcb11=tools&1u;
    if(!sauti_aac_band_offsets(rate,ics->window_sequence==2u,&offsets,&bands) || ics->max_sfb>bands)return 0;
    const uint16_t *limits=side->limits;
    if(tools&4u){
        unsigned stride=sauti_aac_layout_window_len(rate,ics->window_sequence==2u);
        if(!hcr_spectrum(au,length,pos,side->header,ics,sections,vcb11?limits:NULL,offsets,stride,quant))return 0;
    }else if (!sauti_aac_lc_spectral_data_parse(au, length, pos, rate, ics, sections, quant)) return 0;
    if(vcb11){
        unsigned stride=sauti_aac_layout_window_len(rate,ics->window_sequence==2u);
        unsigned first=0,group=0;
        for(unsigned i=0;i<sections->section_count;i++){
            const SautiAacSection *sec=&sections->sections[i];
            if(!limits[i])continue;
            while(group<sec->group)first+=ics->group_length[group++];
            for(unsigned w=first;w<first+ics->group_length[group];w++)
                for(unsigned j=offsets[sec->first_sfb];j<offsets[sec->end_sfb];j++){
                    int32_t x=quant[stride*w+j];
                    if(x>limits[i] || x<-(int32_t)limits[i])return 0;
                }
        }
    }
    return 1;
}

static int parse_channel(unsigned tools,const uint8_t *au, size_t length, size_t *pos, unsigned rate,
                         const SautiAacIcsInfo *ics, SautiAacSections *sections,
                         SautiAacScaleFactors *factors, int32_t quant[1024], SautiAacTnsData *deferred_tns) {
    ScSide side;
    if(!channel_side(tools,au,length,pos,rate,ics,sections,factors,&side))return 0;
    if (deferred_tns && !sauti_aac_tns_parse(au, length, pos, ics, deferred_tns)) return 0;
    return channel_spectrum(tools,au,length,pos,rate,ics,sections,&side,quant);
}

static int spectral_tool(const SautiAacSections *sections) {
    for (uint32_t i = 0; i < sections->section_count; i++)
        if (sections->sections[i].codebook >= 13u) return 1;
    return 0;
}

/* Table 4.54: a layer writes ms_used only for sfb in [last, max_sfb).
 * Mask 0 clears that range, mask 2 sets it, mask 1 stores the bits.
 * An empty range reads no further bits. 1 ok, 0 truncated, -1 reserved. */
static int merge_ms(const uint8_t *au, size_t length, size_t *pos, unsigned groups,
                    unsigned last, unsigned max_sfb, uint32_t *ms, uint8_t ms_used[8][64]) {
    if (groups > 8u || max_sfb > 64u || last > 64u) return -1;
    if (!take(au, length, pos, 2, ms)) return 0;
    if (*ms == 3u) return -1;
    if (max_sfb <= last) return 1;
    for (unsigned g = 0; g < groups; g++) {
        for (unsigned sfb = last; sfb < max_sfb; sfb++) {
            uint32_t used = *ms == 2u ? 1u : 0u;
            if (*ms == 1u && !take(au, length, pos, 1, &used)) return 0;
            ms_used[g][sfb] = (uint8_t)used;
        }
    }
    return 1;
}

/* One layer: last_max_sfb_ms is 0, so the mask covers every band of this max_sfb. */
static int read_ms(const uint8_t *au, size_t length, size_t *pos, const SautiAacIcsInfo *ics,
                   uint32_t *ms, uint8_t ms_used[8][64]) {
    memset(ms_used, 0, 8u * 64u);
    return merge_ms(au, length, pos, ics->group_count, 0u, ics->max_sfb, ms, ms_used);
}

/* Figure 4.4: one inverse M/S after the spectra have been added. L = M+S, R = M-S. */
static int apply_sum_ms(const SautiAacIcsInfo *ics, unsigned rate, uint8_t ms_used[8][64],
                        float left[1024], float right[1024]) {
    const unsigned shortwin = ics->window_sequence == 2u;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    unsigned first = 0;
    if (!sauti_aac_band_offsets(rate, shortwin, &offsets, &bands) || ics->max_sfb > bands) return 0;
    if (ics->group_count > 8u) return 0;
    for (unsigned g = 0; g < ics->group_count; g++) {
        for (unsigned band = 0; band < ics->max_sfb; band++) {
            unsigned start, end;
            if (!ms_used[g][band]) continue;
            start = offsets[band];
            end = offsets[band + 1u];
            if (end <= start || end > sauti_aac_layout_window_len(rate, shortwin)) return 0;
            for (unsigned w = first; w < first + ics->group_length[g]; w++) {
                unsigned base = w * sauti_aac_layout_window_len(rate, shortwin);
                for (unsigned i = base + start; i < base + end; i++) {
                    float mid = left[i], side = right[i];
                    float l = mid + side, r = mid - side;
                    if (!isfinite(l) || !isfinite(r)) return 0;
                    left[i] = l;
                    right[i] = r;
                }
            }
        }
        first += ics->group_length[g];
    }
    return first == ics->window_count;
}

/* PNS replaces the same band after LTP (4.6.7.4.2). The snapshot is the
 * spectrum after dequantization, noise and mid/side, before the prediction. */
static int restore_pns(const SautiAacIcsInfo *ics, unsigned rate, const SautiAacScaleFactors *factors,
                       const float saved[1024], float spectral[1024]) {
    const unsigned shortwin = ics->window_sequence == 2u;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    unsigned first = 0;
    if (!sauti_aac_band_offsets(rate, shortwin, &offsets, &bands) || ics->max_sfb > bands) return 0;
    if (ics->group_count > 8u) return 0;
    for (unsigned g = 0; g < ics->group_count; g++) {
        for (unsigned band = 0; band < ics->max_sfb; band++) {
            unsigned start, end;
            if (factors->codebook[g][band] != 13u) continue;
            start = offsets[band];
            end = offsets[band + 1u];
            if (end <= start || end > sauti_aac_layout_window_len(rate, shortwin)) return 0;
            for (unsigned w = first; w < first + ics->group_length[g]; w++) {
                unsigned base = w * sauti_aac_layout_window_len(rate, shortwin);
                memcpy(spectral + base + start, saved + base + start, (end - start) * sizeof(float));
            }
        }
        first += ics->group_length[g];
    }
    return first == ics->window_count;
}

/* Intensity runs after LTP (4.6.7.5, 4.6.8.2). Right is left times the sign
 * and 2^(-position/4). An M/S mark inverts the sign and is not a butterfly. */
static int intensity_after_ltp(const SautiAacIcsInfo *ics, unsigned rate, uint8_t ms_used[8][64],
                               const SautiAacScaleFactors *left_f, const SautiAacScaleFactors *right_f,
                               const float left[1024], float right[1024]) {
    const unsigned shortwin = ics->window_sequence == 2u;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    unsigned first = 0;
    if (!sauti_aac_band_offsets(rate, shortwin, &offsets, &bands) || ics->max_sfb > bands) return 0;
    if (ics->group_count > 8u) return 0;
    for (unsigned g = 0; g < ics->group_count; g++) {
        for (unsigned band = 0; band < ics->max_sfb; band++) {
            unsigned cb = right_f->codebook[g][band];
            unsigned start, end;
            double sign, scale;
            int32_t position;
            if (cb != 14u && cb != 15u) continue;
            if (left_f->codebook[g][band] > 13u) return 0;
            position = right_f->value[g][band];
            if (position < -512 || position > 512) return 0;
            sign = cb == 15u ? 1.0 : -1.0;
            if (ms_used[g][band]) sign = -sign;
            scale = sign * exp2(-(double)position / 4.0);
            if (!isfinite(scale)) return 0;
            start = offsets[band];
            end = offsets[band + 1u];
            if (end <= start || end > sauti_aac_layout_window_len(rate, shortwin)) return 0;
            for (unsigned w = first; w < first + ics->group_length[g]; w++) {
                unsigned base = w * sauti_aac_layout_window_len(rate, shortwin);
                for (unsigned i = start; i < end; i++) {
                    double value = (double)left[base + i] * scale;
                    if (!isfinite(value) || fabs(value) > 3.402823466e38) return 0;
                    right[base + i] = (float)value;
                }
            }
        }
        first += ics->group_length[g];
    }
    return first == ics->window_count;
}

/* 1 ok, 0 truncated, -1 max_sfb past the band table. Window and grouping stay with the main layer. */
static int fill_extension(const uint8_t *au, size_t length, size_t *pos, unsigned rate,
                          const SautiAacIcsInfo *base, SautiAacIcsInfo *ics) {
    uint32_t max_sfb = 0;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    unsigned width = base->window_sequence == 2u ? 4u : 6u;
    *ics = *base;
    if (!take(au, length, pos, width, &max_sfb)) return 0;
    if (!sauti_aac_band_offsets(rate, base->window_sequence == 2u, &offsets, &bands) || max_sfb > bands)
        return -1;
    ics->max_sfb = max_sfb;
    return 1;
}

/* Output is the sum. The LTP buffer is the first layer alone (4.6.7.5).
 * played carries the output layer's max_sfb so inverse TNS covers that
 * spectrum (4.6.9.3). base keeps the first layer's max_sfb for the history.
 * Both filterbanks commit together, after each scaled sample is finite. */
static int commit_mono(SautiAacScalableState *state, const SautiAacIcsInfo *base,
                       const SautiAacIcsInfo *played, const SautiAacTnsData *tns, unsigned rate,
                       const float sum[1024], const float layer0[1024],
                       float *pcm, SautiAacScalableReason *reason) {
    SautiAacLcSynthesis out = state->channel[0];
    SautiAacLcSynthesis hist = state->base[0];
    float raw[1024];
    float hist_pcm[1024];
    float scaled[1024];
    const unsigned n = frame_n(rate);
    if (!sauti_aac_lc_synthesis_spectral(&out, played, tns, rate, sum, raw) ||
        !sauti_aac_lc_synthesis_spectral(&hist, base, tns, rate, layer0, hist_pcm))
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    for (unsigned i = 0; i < n; i++) {
        float sample = ldexpf(raw[i], -16);
        if (!isfinite(sample) || !isfinite(ldexpf(hist_pcm[i], -16)))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        scaled[i] = sample;
    }
    slide_ltp(&state->ltp[0], n, hist_pcm, hist.overlap);
    state->base[0] = hist;
    state->channel[0] = out;
    memcpy(pcm, scaled, n * sizeof(float));
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

/* AAC-Only-M. Each payload after the first is table 4.16 plus one channel. PNS and intensity are not added. */
static int decode_mono_layers(SautiAacScalableState *state, const uint8_t *const *au,
                              const size_t *length, unsigned layers, const unsigned *er_tools,
                              const SautiAacScalableConfig *cfg, float *pcm,
                              SautiAacScalableReason *reason) {
    const unsigned rate = tool_rate(cfg);
    SautiAacIcsInfo base;
    SautiAacTnsData tns;
    unsigned tns_on = 0;
    float sum[1024];
    float layer0[1024];
    AacLtpShort ltp_short;
    unsigned output_sfb = 0;
    size_t pos = 0;
    memset(&tns, 0, sizeof tns);
    memset(&ltp_short, 0, sizeof ltp_short);
    memset(sum, 0, sizeof sum);
    memset(layer0, 0, sizeof layer0);
    for (unsigned layer = 0; layer < layers; layer++) {
        SautiAacIcsInfo ics;
        SautiAacSections sections;
        SautiAacScaleFactors factors;
        int32_t quant[1024];
        float spec[1024];
        int window;
        if (!au[layer] || length[layer] == 0u || length[layer] > SIZE_MAX / 8u)
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        pos = 0;
        memset(quant, 0, sizeof quant);
        memset(&sections, 0, sizeof sections);
        memset(&factors, 0, sizeof factors);
        if (layer == 0u) {
            uint32_t present = 0;
            int ltp;
            window = fill_window(au[0], length[0], &pos, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            base = ics;
            if (!take(au[0], length[0], &pos, 1, &present)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (present) {
                if (!er_tools && !sauti_aac_tns_parse(au[0], length[0], &pos, &ics, &tns))
                    return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                tns_on = 1u;
            }
            ltp = read_ltp(au[0], length[0], &pos, &ics, &ltp_short);
            if (ltp == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (ltp < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        } else {
            window = fill_extension(au[layer], length[layer], &pos, rate, &base, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        if (!parse_channel(er_tools ? er_tools[layer] : 0, au[layer], length[layer], &pos,
                           rate, &ics, &sections, &factors, quant,
                           er_tools && !layer && tns_on ? &tns : NULL))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (spectral_tool(&sections)) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        {
            int ext = take_extensions(au[layer], length[layer], &pos);
            if (ext == 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (ext < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        }
        if (!sauti_aac_lc_dequantize(quant, rate, &ics, &sections, &factors, spec))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (layer == 0u) {
            if (!apply_ltp(&state->ltp[0], &ics, &ltp_short, rate, state->base[0].previous_shape,
                           tns_on ? &tns : NULL, spec))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            memcpy(layer0, spec, sizeof layer0);
        }
        output_sfb = ics.max_sfb;
        for (unsigned i = 0; i < 1024u; i++) sum[i] += spec[i];
    }
    {
        SautiAacIcsInfo played = base;
        played.max_sfb = output_sfb;
        return commit_mono(state, &base, &played, tns_on ? &tns : NULL, rate, sum, layer0, pcm, reason);
    }
}

static int commit_pair(SautiAacScalableState *state, const SautiAacIcsInfo *base,
                       const SautiAacTnsData tns[2], const unsigned tns_on[2], unsigned rate,
                       float spectral[2][1024], float *pcm, SautiAacScalableReason *reason) {
    SautiAacLcSynthesis next[2];
    float raw[2][1024];
    float scaled[2][1024];
    const unsigned n = frame_n(rate);
    memcpy(next, state->channel, sizeof next);
    for (unsigned ch = 0; ch < 2u; ch++) {
        if (!sauti_aac_lc_synthesis_spectral(&next[ch], base, tns_on[ch] ? &tns[ch] : NULL,
                                            rate, spectral[ch], raw[ch]))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        for (unsigned i = 0; i < n; i++) {
            float sample = ldexpf(raw[ch][i], -16);
            if (!isfinite(sample)) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            scaled[ch][i] = sample;
        }
    }
    memcpy(state->channel, next, sizeof next);
    for (unsigned ch = 0; ch < 2u; ch++)
        memcpy(pcm + (size_t)ch * n, scaled[ch], n * sizeof(float));
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

/* AAC-Only-S. An extension carries max_sfb and a mask for the new bands only
 * (table 4.54), then two channel bodies. mono_stereo_flag is 0, so there is
 * no TNS and no diff_control_lr on the extension. Without LTP the spectra add
 * first and one inverse M/S uses the cumulative mask (figure 4.4). With
 * LTP, layer 0 is reconstructed as a non-scalable layer (its own mask, then
 * LTP) and the extensions are butterflied on their own, so the prediction
 * is not added to the sum (4.6.7.5). */
static int decode_stereo_layers(SautiAacScalableState *state, const uint8_t *const *au,
                                const size_t *length, unsigned layers, const unsigned *er_tools,
                                const SautiAacScalableConfig *cfg, float *pcm,
                                SautiAacScalableReason *reason) {
    const unsigned rate = tool_rate(cfg);
    SautiAacIcsInfo base, ms_ics, ltp_ics[2];
    SautiAacTnsData tns[2];
    AacLtpShort ltp_short[2];
    unsigned tns_on[2] = {0, 0};
    unsigned ltp_on = 0;
    uint8_t ms_used[8][64];
    unsigned last_ms = 0;
    unsigned max_sfb = 0;
    float sum[2][1024];
    float layer0[2][1024];
    float ext_sum[2][1024];
    memset(tns, 0, sizeof tns);
    memset(ltp_ics, 0, sizeof ltp_ics);
    memset(ltp_short, 0, sizeof ltp_short);
    memset(sum, 0, sizeof sum);
    memset(layer0, 0, sizeof layer0);
    memset(ext_sum, 0, sizeof ext_sum);
    memset(ms_used, 0, sizeof ms_used);
    memset(&ms_ics, 0, sizeof ms_ics);
    for (unsigned layer = 0; layer < layers; layer++) {
        SautiAacIcsInfo ics;
        SautiAacSections sections[2];
        SautiAacScaleFactors factors[2];
        int32_t quant[2][1024];
        float spec[1024];
        size_t pos = 0;
        int window;
        uint32_t ms = 0;
        if (!au[layer] || length[layer] == 0u || length[layer] > SIZE_MAX / 8u)
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        memset(quant, 0, sizeof quant);
        if (layer == 0u) {
            window = fill_window(au[0], length[0], &pos, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            base = ics;
            ms_ics = ics;
            window = merge_ms(au[0], length[0], &pos, ics.group_count, 0u, ics.max_sfb, &ms, ms_used);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            for (unsigned ch = 0; ch < 2u; ch++) {
                uint32_t present = 0;
                int ltp;
                if (!take(au[0], length[0], &pos, 1, &present)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                if (present) {
                    if (!er_tools && !sauti_aac_tns_parse(au[0], length[0], &pos, &ics, &tns[ch]))
                        return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                    tns_on[ch] = 1u;
                }
                ltp_ics[ch] = ics;
                ltp = read_ltp(au[0], length[0], &pos, &ltp_ics[ch], &ltp_short[ch]);
                if (ltp == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                if (ltp < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
                if (ltp_ics[ch].ltp_present) ltp_on = 1u;
                /* epConfig 0 carries the body of each channel immediately
                 * after its flags. TNS follows the scale factors. */
                if (er_tools) {
                    memset(&sections[ch], 0, sizeof sections[ch]);
                    memset(&factors[ch], 0, sizeof factors[ch]);
                    if (!parse_channel(er_tools[0], au[0], length[0], &pos, rate, &ics,
                                       &sections[ch], &factors[ch], quant[ch], present ? &tns[ch] : NULL))
                        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                }
            }
        } else {
            window = fill_extension(au[layer], length[layer], &pos, rate, &base, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            window = merge_ms(au[layer], length[layer], &pos, base.group_count, last_ms, ics.max_sfb,
                              &ms, ms_used);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        if (ics.max_sfb > max_sfb) max_sfb = ics.max_sfb;
        last_ms = ics.max_sfb;
        for (unsigned ch = 0; ch < 2u; ch++) {
            if (layer || !er_tools) {
                memset(&sections[ch], 0, sizeof sections[ch]);
                memset(&factors[ch], 0, sizeof factors[ch]);
                if (!parse_channel(er_tools ? er_tools[layer] : 0, au[layer], length[layer], &pos,
                                   rate, &ics, &sections[ch], &factors[ch], quant[ch], NULL))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            }
            if (spectral_tool(&sections[ch])) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        }
        {
            int ext = take_extensions(au[layer], length[layer], &pos);
            if (ext == 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (ext < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        }
        for (unsigned ch = 0; ch < 2u; ch++) {
            if (!sauti_aac_lc_dequantize(quant[ch], rate, &ics, &sections[ch], &factors[ch], spec))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            for (unsigned i = 0; i < 1024u; i++) sum[ch][i] += spec[i];
            if (layer == 0u) memcpy(layer0[ch], spec, sizeof spec);
            else for (unsigned i = 0; i < 1024u; i++) ext_sum[ch][i] += spec[i];
        }
    }
    ms_ics.max_sfb = max_sfb;
    {
        float history[2][1024];
        float output[2][1024];
        SautiAacLcSynthesis hist_state[2];
        float hist_pcm[2][1024];
        int rc;
        memcpy(history, layer0, sizeof history);
        /* Bands below the base max_sfb still hold layer 0's mask. */
        if (!apply_sum_ms(&base, rate, ms_used, history[0], history[1]))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        for (unsigned ch = 0; ch < 2u; ch++) {
            if (!apply_ltp(&state->ltp[ch], &ltp_ics[ch], &ltp_short[ch], rate,
                           state->base[ch].previous_shape,
                           tns_on[ch] ? &tns[ch] : NULL, history[ch]))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        if (ltp_on) {
            if (!apply_sum_ms(&ms_ics, rate, ms_used, ext_sum[0], ext_sum[1]))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            for (unsigned ch = 0; ch < 2u; ch++) {
                for (unsigned i = 0; i < 1024u; i++) {
                    float sample = history[ch][i] + ext_sum[ch][i];
                    if (!isfinite(sample)) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                    output[ch][i] = sample;
                }
            }
        } else if (!apply_sum_ms(&ms_ics, rate, ms_used, sum[0], sum[1])) {
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        memcpy(hist_state, state->base, sizeof hist_state);
        for (unsigned ch = 0; ch < 2u; ch++) {
            if (!sauti_aac_lc_synthesis_spectral(&hist_state[ch], &base, tns_on[ch] ? &tns[ch] : NULL,
                                                rate, history[ch], hist_pcm[ch]))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            for (unsigned i = 0; i < frame_n(rate); i++)
                if (!isfinite(ldexpf(hist_pcm[ch][i], -16)))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        {
            SautiAacIcsInfo played = base;
            played.max_sfb = last_ms;
            rc = commit_pair(state, &played, tns, tns_on, rate, ltp_on ? output : sum, pcm, reason);
        }
        if (rc != 1) return rc;
        for (unsigned ch = 0; ch < 2u; ch++) {
            slide_ltp(&state->ltp[ch], frame_n(rate), hist_pcm[ch], hist_state[ch].overlap);
            state->base[ch] = hist_state[ch];
        }
        return rc;
    }
}

static int valid_span(const SautiAacScalableSpan *s){
    return s->bytes<=SIZE_MAX/8 && s->bytes==s->bits/8+(s->bits%8!=0) &&
           (!s->bits || s->data);
}
static void select_span(const SautiAacScalableSpan *span,const uint8_t **au,size_t *len,size_t *pos){
    static const uint8_t empty=0;
    *au=span->bytes?span->data:&empty;
    *len=span->bytes;
    *pos=0;
}

static int decode_one(unsigned er,unsigned ep1,const SautiAacScalableClasses *parts,
                      SautiAacScalableState *state,
                              const uint8_t *au, size_t length,
                              const SautiAacScalableConfig *cfg,
                              float *pcm, SautiAacScalableReason *reason) {
    SautiAacIcsInfo ics, ltp_ics[2];
    SautiAacSections sections[2];
    SautiAacScaleFactors factors[2];
    SautiAacTnsData tns[2];
    AacLtpShort ltp_short[2];
    unsigned tns_on[2] = {0, 0};
    int32_t quant[2][1024];
    size_t pos = 0;
    unsigned channels;
    if (!state || !au || !cfg || !pcm || !state->ready || length == 0u || length > SIZE_MAX / 8u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (cfg->frame960 > 1u || cfg->channels != state->channels || cfg->rate_index != state->rate_index ||
        (cfg->channels != 1u && cfg->channels != 2u) || cfg->rate_index > 12u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    const unsigned rate = tool_rate(cfg);
    channels = cfg->channels;
    memset(sections, 0, sizeof sections);
    memset(factors, 0, sizeof factors);
    memset(quant, 0, sizeof quant);
    memset(tns, 0, sizeof tns);
    memset(ltp_ics, 0, sizeof ltp_ics);
    memset(ltp_short, 0, sizeof ltp_short);
    {
        int window = fill_window(au, length, &pos, &ics);
        if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    }
    uint32_t ms = 0;
    uint8_t ms_used[8][64];
    if (channels == 2u) {
        /* Table 4.15. Mask 2 means every transmitted band, same as channel_pair_element(). */
        int mask = read_ms(au, length, &pos, &ics, &ms, ms_used);
        if (mask == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (mask < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    }
    if(parts){
        if(pos!=parts->window_ms.bits)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
        select_span(&parts->channel_side,&au,&length,&pos);
    }
    ScSide side[2];
    unsigned tools=er?((er-1u)|(channels==2?8u:0u)):0;
    for (unsigned ch = 0; ch < channels; ch++) {
        uint32_t present = 0;
        int ltp;
        if (!take(au, length, &pos, 1, &present)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (present) {
            if (!er && !sauti_aac_tns_parse(au, length, &pos, &ics, &tns[ch]))
                return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            tns_on[ch] = 1u;
        }
        /* One ics holds one channel's ltp_data. The window stays shared. */
        ltp_ics[ch] = ics;
        ltp = read_ltp(au, length, &pos, channels == 1u ? &ics : &ltp_ics[ch], &ltp_short[ch]);
        if (ltp == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (ltp < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        if(ep1){
            if(!channel_side(tools,au,length,&pos,rate,&ics,&sections[ch],&factors[ch],&side[ch]))
                return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
        }else if(er && !parse_channel(tools,au,length,&pos,rate,&ics,&sections[ch],
                                     &factors[ch],quant[ch],present?&tns[ch]:NULL))
            return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    }
    if(ep1){
        if(parts){
            if(pos!=parts->channel_side.bits)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
            select_span(&parts->filters,&au,&length,&pos);
        }
        /* Joined sensitivity classes: all side information precedes all
         * filters, then the channel spectra. No inter-class byte padding. */
        for(unsigned ch=0;ch<channels;ch++)
            if(tns_on[ch] && !sauti_aac_tns_parse(au,length,&pos,&ics,&tns[ch]))
                return fail(reason,SAUTI_AAC_SCALABLE_TRUNCATED,0);
        if(parts){
            if(pos!=parts->filters.bits)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
            select_span(&parts->spectrum,&au,&length,&pos);
        }
        for(unsigned ch=0;ch<channels;ch++)
            if(!channel_spectrum(tools,au,length,&pos,rate,&ics,&sections[ch],&side[ch],quant[ch]))
                return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    }
    if (!er) for (unsigned ch = 0; ch < channels; ch++) {
        if (!parse_channel(0, au, length, &pos, rate, &ics, &sections[ch], &factors[ch], quant[ch], NULL))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    }
    if(parts){
        if(pos!=parts->spectrum.bits)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    }else{
        int ext = take_extensions(au, length, &pos);
        if (ext == 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (ext < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    }
    {
        SautiAacLcSynthesis next[2];
        float raw[2][1024];
        float scaled[2][1024];
        memcpy(next, state->channel, sizeof next);
        if (channels == 2u) {
            /* Dequantize both channels, then M/S, then inverse TNS. The butterfly is the LC one. */
            SautiAacCpeData cpe;
            float spectral[2][1024];
            uint32_t seed = next[0].pns_seed;
            SautiAacReason tool = SAUTI_AAC_REASON_OK;
            int status;
            memset(&cpe, 0, sizeof cpe);
            cpe.common_window = 1u;
            cpe.ms_mask_present = ms;
            /* ER Scalable follows FDK: only explicit M/S bits invert intensity
             * polarity. Retain the implicit mask on spectral and PNS bands. */
            if (er && ms==2u) {
                for (unsigned g=0;g<ics.group_count;g++)
                    for (unsigned b=0;b<ics.max_sfb;b++)
                        if (factors[1].codebook[g][b]>=14u) ms_used[g][b]=0;
            }
            memcpy(cpe.ms_used, ms_used, sizeof cpe.ms_used);
            for (unsigned ch = 0; ch < 2u; ch++) {
                cpe.channel[ch].ics = ics;
                cpe.channel[ch].sections = sections[ch];
                cpe.channel[ch].factors = factors[ch];
                memcpy(cpe.channel[ch].quant, quant[ch], sizeof quant[ch]);
                cpe.channel[ch].tns_present = tns_on[ch];
                if (tns_on[ch]) cpe.channel[ch].tns = tns[ch];
            }
            status = sauti_aac_cpe_spectra(&cpe, rate, &seed, spectral, &tool);
            if (status < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
            if (status != 1) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            next[0].pns_seed = seed;
            next[1].pns_seed = seed;
            /* 4.6.7.5: the same point as a non-scalable GA decoder, which is
             * mid/side and then LTP. PNS and intensity are put back afterwards. */
            if (ltp_ics[0].ltp_present || ltp_ics[1].ltp_present) {
                float saved[2][1024];
                memcpy(saved, spectral, sizeof saved);
                for (unsigned ch = 0; ch < 2u; ch++) {
                    if (!apply_ltp(&state->ltp[ch], &ltp_ics[ch], &ltp_short[ch], rate,
                                   state->base[ch].previous_shape,
                                   tns_on[ch] ? &tns[ch] : NULL, spectral[ch]) ||
                        !restore_pns(&ics, rate, &factors[ch], saved[ch], spectral[ch]))
                        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                }
                if (!intensity_after_ltp(&ics, rate, ms_used, &factors[0], &factors[1],
                                        spectral[0], spectral[1]))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            }
            for (unsigned ch = 0; ch < 2u; ch++) {
                if (!sauti_aac_lc_synthesis_spectral(&next[ch], &ics, tns_on[ch] ? &tns[ch] : NULL,
                                                    rate, spectral[ch], raw[ch]))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            }
        } else if (ics.ltp_present) {
            float spec[1024];
            for (uint32_t s = 0; s < sections[0].section_count; s++)
                if (sections[0].sections[s].codebook >= 14u)
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (!sauti_aac_lc_dequantize(quant[0], rate, &ics, &sections[0], &factors[0], spec) ||
                !apply_ltp(&state->ltp[0], &ics, &ltp_short[0], rate, state->base[0].previous_shape,
                           tns_on[0] ? &tns[0] : NULL, spec) ||
                !sauti_aac_pns_apply(&ics, rate, &sections[0], &factors[0], &next[0].pns_seed, spec) ||
                !sauti_aac_lc_synthesis_spectral(&next[0], &ics, tns_on[0] ? &tns[0] : NULL,
                                                rate, spec, raw[0]))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        } else if (!sauti_aac_lc_synthesis_frame_tns(&next[0], rate, &ics, &sections[0], &factors[0],
                                                    quant[0], tns_on[0] ? &tns[0] : NULL, raw[0])) {
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        for (unsigned ch = 0; ch < channels; ch++) {
            for (unsigned i = 0; i < frame_n(rate); i++) {
                float sample = ldexpf(raw[ch][i], -16);
                if (!isfinite(sample)) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                scaled[ch][i] = sample;
            }
        }
        if (channels == 1u) {
            slide_ltp(&state->ltp[0], frame_n(rate), raw[0], next[0].overlap);
            state->base[0] = next[0];
        } else {
            for (unsigned ch = 0; ch < 2u; ch++) {
                slide_ltp(&state->ltp[ch], frame_n(rate), raw[ch], next[ch].overlap);
                state->base[ch] = next[ch];
            }
        }
        memcpy(state->channel, next, sizeof next);
        for (unsigned ch = 0; ch < channels; ch++)
            memcpy(pcm + (size_t)ch * frame_n(rate), scaled[ch], frame_n(rate) * sizeof(float));
    }
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

/* Table 4.18, long windows. Bits exist only for non-M/S bands in
 * [last_max_sfb_ms, min(last_mono_max_sfb, this max_sfb)). Missing bits stay 1. */
static int read_diff_long(const uint8_t *au, size_t length, size_t *pos, unsigned last_ms,
                          unsigned mono_max, unsigned this_max, uint8_t ms_used[8][64],
                          uint8_t diff[2][64]) {
    unsigned hi = mono_max < this_max ? mono_max : this_max;
    for (unsigned ch = 0; ch < 2u; ch++) {
        for (unsigned sfb = last_ms; sfb < hi; sfb++) {
            uint32_t bit = 1;
            if (ms_used[0][sfb]) continue;
            if (!take(au, length, pos, 1, &bit)) return 0;
            diff[ch][sfb] = (uint8_t)bit;
        }
    }
    return 1;
}

/* Table 4.18, eight short windows. Eight bits per channel, and only while
 * last_max_sfb_ms is still 0 (the first stereo layer, unless that layer
 * itself had max_sfb 0). */
static int read_diff_short(const uint8_t *au, size_t length, size_t *pos, unsigned last_ms,
                           uint8_t diff[2][8]) {
    if (last_ms != 0u) return 1;
    for (unsigned ch = 0; ch < 2u; ch++) {
        for (unsigned w = 0; w < 8u; w++) {
            uint32_t bit = 1;
            if (!take(au, length, pos, 1, &bit)) return 0;
            diff[ch][w] = (uint8_t)bit;
        }
    }
    return 1;
}

/* 4.6.14.2 and 4.5.2.2.4. M/S bands take M into the mid. Other bands take
 * 2*M when the control bit is 0. A missing bit stays 1 and adds nothing.
 * Runs before the single inverse M/S. */
static int apply_fss(const SautiAacIcsInfo *ics, unsigned rate, unsigned mono_max,
                     unsigned short_span, uint8_t ms_used[8][64], uint8_t diff_long[2][64],
                     uint8_t diff_short[2][8], const float mono[1024], float left[1024],
                     float right[1024]) {
    const unsigned shortwin = ics->window_sequence == 2u;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    unsigned win_of[8];
    unsigned nwin = 0;
    float *side[2];
    if (!sauti_aac_band_offsets(rate, shortwin, &offsets, &bands) || mono_max > bands || mono_max > 64u)
        return 0;
    if (ics->group_count > 8u) return 0;
    for (unsigned g = 0; g < ics->group_count; g++) {
        for (unsigned k = 0; k < ics->group_length[g]; k++) {
            if (nwin >= 8u) return 0;
            win_of[nwin++] = g;
        }
    }
    if (nwin != ics->window_count) return 0;
    side[0] = left;
    side[1] = right;
    for (unsigned w = 0; w < nwin; w++) {
        unsigned group = win_of[w];
        unsigned base = w * sauti_aac_layout_window_len(rate, shortwin);
        for (unsigned sfb = 0; sfb < mono_max; sfb++) {
            unsigned start = offsets[sfb];
            unsigned end = offsets[sfb + 1u];
            if (end <= start || end > sauti_aac_layout_window_len(rate, shortwin)) return 0;
            if (ms_used[group][sfb]) {
                for (unsigned i = start; i < end; i++) {
                    float sample = left[base + i] + mono[base + i];
                    if (!isfinite(sample)) return 0;
                    left[base + i] = sample;
                }
                continue;
            }
            for (unsigned ch = 0; ch < 2u; ch++) {
                int add = 0;
                if (!shortwin) add = diff_long[ch][sfb] == 0u;
                else if (sfb < short_span) add = diff_short[ch][w] == 0u;
                if (!add) continue;
                for (unsigned i = start; i < end; i++) {
                    float sample = side[ch][base + i] + 2.0f * mono[base + i];
                    if (!isfinite(sample)) return 0;
                    side[ch][base + i] = sample;
                }
            }
        }
    }
    return 1;
}

/* 4.6.9.3 counts filter lengths down from the top of the band table. The
 * lower boundary is the lowest band index any window of this tns_data() reaches. */
static unsigned tns_lower_edge(const SautiAacTnsData *tns, unsigned windows, unsigned bands) {
    unsigned lowest = bands;
    for (unsigned w = 0; w < windows && w < SAUTI_AAC_TNS_MAX_WINDOWS; w++) {
        unsigned bottom = bands;
        unsigned n = tns->filter_count[w];
        if (n > SAUTI_AAC_TNS_MAX_FILTERS) n = SAUTI_AAC_TNS_MAX_FILTERS;
        for (unsigned f = 0; f < n; f++) {
            unsigned length = tns->filter[w][f].length;
            bottom = length > bottom ? 0u : bottom - length;
        }
        if (bottom < lowest) lowest = bottom;
    }
    return lowest;
}

/* Table 4.104, after inverse M/S and before the filterbank. M is applied
 * with max_sfb of the highest mono layer. It is omitted on a channel whose
 * L or R filter reaches below that band, so each line is filtered once. */
static int apply_serial_tns(const SautiAacIcsInfo *base, unsigned rate, unsigned max_mono,
                            const SautiAacIcsInfo *stereo, const SautiAacTnsData *tns_m, unsigned on_m,
                            const SautiAacTnsData *tns_l, unsigned on_l, const SautiAacTnsData *tns_r,
                            unsigned on_r, float left[1024], float right[1024]) {
    const unsigned shortwin = base->window_sequence == 2u;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    SautiAacIcsInfo mono_ics;
    const SautiAacTnsData *chan[2];
    unsigned on_ch[2];
    float *spec[2];
    if (!on_m && !on_l && !on_r) return 1;
    if (!sauti_aac_band_offsets(rate, shortwin, &offsets, &bands) || max_mono > bands) return 0;
    mono_ics = *base;
    mono_ics.max_sfb = max_mono;
    chan[0] = tns_l;
    chan[1] = tns_r;
    on_ch[0] = on_l;
    on_ch[1] = on_r;
    spec[0] = left;
    spec[1] = right;
    for (unsigned ch = 0; ch < 2u; ch++) {
        unsigned use_m = on_m;
        if (use_m && on_ch[ch] && tns_lower_edge(chan[ch], base->window_count, bands) < max_mono)
            use_m = 0u;
        if (use_m && !sauti_aac_tns_apply(tns_m, &mono_ics, rate, spec[ch])) return 0;
        if (on_ch[ch] && !sauti_aac_tns_apply(chan[ch], stereo, rate, spec[ch])) return 0;
    }
    return 1;
}

/* AAC-Only-M/S. Leading payloads are mono. The first stereo payload is the
 * transition: its header carries both TNS bits and diff_control_lr. Later
 * stereo payloads carry a mask and, on long windows, any new diff bits. */
static int decode_fss(SautiAacScalableState *state, const uint8_t *const *au, const size_t *length,
                      unsigned layers, unsigned mono_layers, const SautiAacScalableConfig *cfg,
                      float *pcm, SautiAacScalableReason *reason) {
    const unsigned rate = tool_rate(cfg);
    SautiAacIcsInfo base, ms_ics;
    uint8_t ms_used[8][64];
    uint8_t diff_long[2][64];
    uint8_t diff_short[2][8];
    float mono[1024];
    float layer0[1024];
    float sum[2][1024];
    AacLtpShort ltp_short;
    unsigned last_ms = 0;
    unsigned max_mono = 0;
    unsigned prev_sfb = 0;
    unsigned short_span = 0;
    unsigned stereo_max = 0;
    unsigned seen_stereo = 0;
    SautiAacTnsData tns_m, tns_lr[2];
    SautiAacIcsInfo stereo_ics;
    unsigned on_m = 0;
    unsigned on_lr[2] = {0, 0};
    memset(&tns_m, 0, sizeof tns_m);
    memset(tns_lr, 0, sizeof tns_lr);
    memset(&stereo_ics, 0, sizeof stereo_ics);
    memset(ms_used, 0, sizeof ms_used);
    memset(diff_long, 1, sizeof diff_long);
    memset(diff_short, 1, sizeof diff_short);
    memset(mono, 0, sizeof mono);
    memset(layer0, 0, sizeof layer0);
    memset(sum, 0, sizeof sum);
    memset(&base, 0, sizeof base);
    memset(&ms_ics, 0, sizeof ms_ics);
    memset(&ltp_short, 0, sizeof ltp_short);
    for (unsigned layer = 0; layer < layers; layer++) {
        SautiAacIcsInfo ics;
        size_t pos = 0;
        int window;
        if (!au[layer] || length[layer] == 0u || length[layer] > SIZE_MAX / 8u)
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (layer < mono_layers) {
            SautiAacSections sections;
            SautiAacScaleFactors factors;
            int32_t quant[1024];
            float spec[1024];
            memset(&sections, 0, sizeof sections);
            memset(&factors, 0, sizeof factors);
            memset(quant, 0, sizeof quant);
            if (layer == 0u) {
                uint32_t present = 0;
                int ltp;
                window = fill_window(au[0], length[0], &pos, &ics);
                if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                base = ics;
                if (!take(au[0], length[0], &pos, 1, &present)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                if (present) {
                    if (!sauti_aac_tns_parse(au[0], length[0], &pos, &ics, &tns_m))
                        return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                    on_m = 1u;
                }
                ltp = read_ltp(au[0], length[0], &pos, &ics, &ltp_short);
                if (ltp == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                if (ltp < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
            } else {
                window = fill_extension(au[layer], length[layer], &pos, rate, &base, &ics);
                if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            }
            if (!parse_channel(0, au[layer], length[layer], &pos, rate, &ics, &sections, &factors, quant, NULL))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (spectral_tool(&sections)) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
            {
                int ext = take_extensions(au[layer], length[layer], &pos);
                if (ext == 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                if (ext < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
            }
            if (!sauti_aac_lc_dequantize(quant, rate, &ics, &sections, &factors, spec))
                return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (layer == 0u) {
                if (!apply_ltp(&state->ltp[0], &ics, &ltp_short, rate, state->base[0].previous_shape,
                               on_m ? &tns_m : NULL, spec))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                memcpy(layer0, spec, sizeof layer0);
            }
            for (unsigned i = 0; i < 1024u; i++) mono[i] += spec[i];
            if (ics.max_sfb > max_mono) max_mono = ics.max_sfb;
            prev_sfb = ics.max_sfb;
            continue;
        }
        {
            uint32_t ms = 0;
            window = fill_extension(au[layer], length[layer], &pos, rate, &base, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            window = merge_ms(au[layer], length[layer], &pos, base.group_count, last_ms, ics.max_sfb, &ms, ms_used);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (!seen_stereo) {
                for (unsigned ch = 0; ch < 2u; ch++) {
                    uint32_t present = 0;
                    if (!take(au[layer], length[layer], &pos, 1, &present))
                        return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                    if (present) {
                        if (!sauti_aac_tns_parse(au[layer], length[layer], &pos, &ics, &tns_lr[ch]))
                            return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                        on_lr[ch] = 1u;
                    }
                }
                stereo_ics = ics;
                short_span = prev_sfb;
                seen_stereo = 1u;
            }
            if (base.window_sequence == 2u) {
                if (!read_diff_short(au[layer], length[layer], &pos, last_ms, diff_short))
                    return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            } else if (!read_diff_long(au[layer], length[layer], &pos, last_ms, max_mono, ics.max_sfb,
                                       ms_used, diff_long)) {
                return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            }
            for (unsigned ch = 0; ch < 2u; ch++) {
                SautiAacSections sections;
                SautiAacScaleFactors factors;
                int32_t quant[1024];
                float spec[1024];
                memset(&sections, 0, sizeof sections);
                memset(&factors, 0, sizeof factors);
                memset(quant, 0, sizeof quant);
                if (!parse_channel(0, au[layer], length[layer], &pos, rate, &ics, &sections, &factors, quant, NULL))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                if (spectral_tool(&sections)) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
                if (!sauti_aac_lc_dequantize(quant, rate, &ics, &sections, &factors, spec))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                for (unsigned i = 0; i < 1024u; i++) sum[ch][i] += spec[i];
            }
            {
                int ext = take_extensions(au[layer], length[layer], &pos);
                if (ext == 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                if (ext < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
            }
            if (ics.max_sfb > stereo_max) stereo_max = ics.max_sfb;
            last_ms = ics.max_sfb;
            ms_ics = base;
        }
    }
    ms_ics.max_sfb = stereo_max;
    if (!apply_fss(&base, rate, max_mono, short_span, ms_used, diff_long, diff_short, mono,
                   sum[0], sum[1]))
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (!apply_sum_ms(&ms_ics, rate, ms_used, sum[0], sum[1]))
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (!apply_serial_tns(&base, rate, max_mono, &stereo_ics, &tns_m, on_m,
                          &tns_lr[0], on_lr[0], &tns_lr[1], on_lr[1], sum[0], sum[1]))
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    {
        SautiAacLcSynthesis hist = state->base[0];
        float hist_pcm[1024];
        SautiAacTnsData none[2];
        unsigned off[2] = {0, 0};
        int rc;
        memset(none, 0, sizeof none);
        if (!sauti_aac_lc_synthesis_spectral(&hist, &base, on_m ? &tns_m : NULL, rate,
                                            layer0, hist_pcm))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        for (unsigned i = 0; i < frame_n(rate); i++)
            if (!isfinite(ldexpf(hist_pcm[i], -16))) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        rc = commit_pair(state, &base, none, off, rate, sum, pcm, reason);
        if (rc != 1) return rc;
        slide_ltp(&state->ltp[0], frame_n(rate), hist_pcm, hist.overlap);
        state->base[0] = hist;
        return rc;
    }
}

int sauti_aac_scalable_decode_layers(SautiAacScalableState *state,
                                     const uint8_t *const *au, const size_t *length,
                                     unsigned layers, const SautiAacScalableConfig *cfg,
                                     float *pcm, SautiAacScalableReason *reason) {
    if (!state || !au || !length || !cfg || !pcm || !state->ready || layers == 0u || layers > 8u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (cfg->frame960 > 1u) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (cfg->channels != state->channels || cfg->rate_index != state->rate_index || cfg->rate_index > 12u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (layers == 1u) return decode_one(0,0,NULL, state, au[0], length[0], cfg, pcm, reason);
    /* Table 4.60: mono follows mono, stereo follows stereo. A mono layer
     * that becomes stereo (FSS, diff_control_lr) is not this call. */
    if (cfg->channels == 1u) return decode_mono_layers(state, au, length, layers, NULL, cfg, pcm, reason);
    if (cfg->channels != 2u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    return decode_stereo_layers(state, au, length, layers, NULL, cfg, pcm, reason);
}

int sauti_aac_scalable_decode(SautiAacScalableState *state,
                              const uint8_t *au, size_t length,
                              const SautiAacScalableConfig *cfg,
                              float *pcm, SautiAacScalableReason *reason) {
    const uint8_t *one = au;
    size_t one_len = length;
    return sauti_aac_scalable_decode_layers(state, &one, &one_len, 1u, cfg, pcm, reason);
}

int sauti_aac_scalable_er_decode(SautiAacScalableState *state,
                                 const uint8_t *au, size_t length,
                                 const SautiAacScalableConfig *cfg,
                                 float *pcm, SautiAacScalableReason *reason) {
    return decode_one(1,0,NULL, state, au, length, cfg, pcm, reason);
}

int sauti_aac_scalable_decode_fss(SautiAacScalableState *state, const uint8_t *const *au,
                                 const size_t *length, unsigned layers, unsigned mono_layers,
                                 const SautiAacScalableConfig *cfg, float *pcm,
                                 SautiAacScalableReason *reason) {
    if (!state || !au || !length || !cfg || !pcm || !state->ready || layers < 2u || layers > 8u ||
        cfg->frame960 > 1u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (mono_layers == 0u || mono_layers >= layers)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (cfg->channels != 2u || state->channels != 2u || cfg->channels != state->channels ||
        cfg->rate_index != state->rate_index || cfg->rate_index > 12u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    return decode_fss(state, au, length, layers, mono_layers, cfg, pcm, reason);
}

int sauti_aac_scalable_er_config(const uint8_t *asc,size_t length,
    SautiAacErScalableConfig *out,SautiAacScalableReason *reason){
    if(!out)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    return parse_asc(20u,0,0,out,asc,length,&out->base,reason);
}
int sauti_aac_scalable_er_frame(SautiAacScalableState *state,const uint8_t *au,
    size_t length,const SautiAacErScalableConfig *cfg,float *pcm,SautiAacScalableReason *reason){
    if(!cfg || cfg->vcb11>1 || cfg->rvlc>1 || cfg->hcr>1)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    return decode_one(1u+cfg->vcb11+2u*cfg->rvlc+4u*cfg->hcr,0,NULL,state,au,length,&cfg->base,pcm,reason);
}

int sauti_aac_scalable_er_layer_config(const uint8_t *asc,size_t length,unsigned layer,
    SautiAacErScalableConfig *out,SautiAacScalableReason *reason){
    if(!out || layer>=8)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    return parse_asc(20u,0,layer,out,asc,length,&out->base,reason);
}

int sauti_aac_scalable_er_layers(SautiAacScalableState *state,const uint8_t *const *au,
    const size_t *length,unsigned layers,const SautiAacErScalableConfig *cfg,
    float *pcm,SautiAacScalableReason *reason){
    unsigned tools[8];
    if(!state || !state->ready || !au || !length || !cfg || !pcm || !layers || layers>8)
        return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    const SautiAacScalableConfig *base=&cfg[0].base;
    if(base->channels!=state->channels || base->rate_index!=state->rate_index ||
       !base->channels || base->channels>2 || base->rate_index>12 || base->frame960>1)
        return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    for(unsigned i=0;i<layers;i++){
        if(cfg[i].base.channels!=base->channels || cfg[i].base.rate_index!=base->rate_index ||
           cfg[i].base.frame960!=base->frame960 || cfg[i].vcb11>1 || cfg[i].rvlc>1 || cfg[i].hcr>1)
            return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
        tools[i]=cfg[i].vcb11 | (cfg[i].rvlc<<1) | (cfg[i].hcr<<2) | (base->channels==2?8u:0u);
    }
    if(layers==1)return sauti_aac_scalable_er_frame(state,au[0],length[0],cfg,pcm,reason);
    if(base->channels==1)return decode_mono_layers(state,au,length,layers,tools,base,pcm,reason);
    return decode_stereo_layers(state,au,length,layers,tools,base,pcm,reason);
}

int sauti_aac_scalable_ep1_config(const uint8_t *asc,size_t length,
    SautiAacErScalableConfig *out,SautiAacScalableReason *reason){
    if(!out)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    return parse_asc(20u,1,0,out,asc,length,&out->base,reason);
}
int sauti_aac_scalable_ep1_frame(SautiAacScalableState *state,const uint8_t *au,
    size_t length,const SautiAacErScalableConfig *cfg,float *pcm,SautiAacScalableReason *reason){
    if(!cfg || cfg->vcb11>1 || cfg->hcr>1)return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    if(cfg->rvlc)return fail(reason,SAUTI_AAC_SCALABLE_UNSUPPORTED,-1);
    return decode_one(1u+cfg->vcb11+4u*cfg->hcr,1,NULL,state,au,length,&cfg->base,pcm,reason);
}

int sauti_aac_scalable_ep1_classes(SautiAacScalableState *state,
    const SautiAacScalableClasses *parts,const SautiAacErScalableConfig *cfg,
    float *pcm,SautiAacScalableReason *reason){
    if(!parts || !cfg || cfg->vcb11>1 || cfg->hcr>1 ||
       !valid_span(&parts->window_ms) || !valid_span(&parts->channel_side) ||
       !valid_span(&parts->filters) || !valid_span(&parts->spectrum))
        return fail(reason,SAUTI_AAC_SCALABLE_BAD,0);
    if(cfg->rvlc)return fail(reason,SAUTI_AAC_SCALABLE_UNSUPPORTED,-1);
    return decode_one(1u+cfg->vcb11+4u*cfg->hcr,1,parts,state,
                      parts->window_ms.data,parts->window_ms.bytes,&cfg->base,pcm,reason);
}
