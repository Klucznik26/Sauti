/* AAC Scalable (ISO/IEC 14496-3:2001, 4.4.2.2 tables 4.13-4.16 and 4.51, 4.5.2.2).
 * One layer is an aac_scalable_main_element: the window side information sits in the header,
 * and each channel is individual_channel_stream(common_window=1, scale_flag=1). Further mono
 * layers are extension elements. Their inverse-quantized spectra are added, then the main
 * layer's TNS and the LC filterbank run once. No FAAD2, FDK, FFmpeg or OxideAV source. */
#include "sauti_aac_scalable.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_cpe.h"
#include "sauti_aac_headers.h"
#include "sauti_aac_lc_sections.h"
#include "sauti_aac_scalefactors.h"
#include "sauti_aac_spectral_data.h"
#include <math.h>
#include <string.h>

static int take(const uint8_t *p, size_t n, size_t *pos, unsigned width, uint32_t *v) {
    return sauti_aac_bits_read_asm(p, n, pos, width, v);
}
static int fail(SautiAacScalableReason *reason, SautiAacScalableReason why, int code) {
    if (reason) *reason = why;
    return code;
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

int sauti_aac_scalable_asc_parse(const uint8_t *asc, size_t length,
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
    if (aot != 6u) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (!take(asc, length, &pos, 4, &sfi)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (sfi == 15u || sfi > 12u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 4, &chan)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    /* 960-line frames, a CELP/other core, and program_config_element stay out of this slice.
     * Once one of those bits is present the object is unsupported, even if the buffer ends there. */
    if (chan != 1u && chan != 2u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 1, &frame)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (frame) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 1, &core)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (core) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (!take(asc, length, &pos, 1, &ext)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (!take(asc, length, &pos, 3, &layer)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
    if (layer != 0u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    if (ext) {
        uint32_t flag3 = 0;
        if (!take(asc, length, &pos, 1, &flag3)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (flag3) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    }
    out->rate_index = sfi;
    out->channels = chan;
    out->bits = (unsigned)pos;
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

int sauti_aac_scalable_init(SautiAacScalableState *state, unsigned channels,
                            unsigned rate_index, unsigned previous_shape) {
    if (!state || (channels != 1u && channels != 2u) || rate_index > 12u || previous_shape > 1u) return 0;
    memset(state, 0, sizeof(*state));
    for (unsigned ch = 0; ch < channels; ch++)
        if (!sauti_aac_lc_synthesis_init(&state->channel[ch], previous_shape)) return 0;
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

static int parse_channel(const uint8_t *au, size_t length, size_t *pos, unsigned rate,
                         const SautiAacIcsInfo *ics, SautiAacSections *sections,
                         SautiAacScaleFactors *factors, int32_t quant[1024]) {
    uint32_t gain = 0;
    const uint16_t *offsets = NULL;
    unsigned bands = 0;
    if (!sauti_aac_band_offsets(rate, ics->window_sequence == 2u, &offsets, &bands) || ics->max_sfb > bands) return 0;
    if (!take(au, length, pos, 8, &gain)) return 0;
    if (!sauti_aac_lc_sections_parse(au, length, pos, ics, sections)) return 0;
    if (!sauti_aac_lc_scalefactors_parse(au, length, pos, gain, sections, factors)) return 0;
    if (!sauti_aac_lc_spectral_data_parse(au, length, pos, rate, ics, sections, quant)) return 0;
    return 1;
}

static int spectral_tool(const SautiAacSections *sections) {
    for (uint32_t i = 0; i < sections->section_count; i++)
        if (sections->sections[i].codebook >= 13u) return 1;
    return 0;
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

static int commit_mono(SautiAacScalableState *state, const SautiAacIcsInfo *ics,
                       const SautiAacTnsData *tns, unsigned rate,
                       const float spectral[1024], float *pcm, SautiAacScalableReason *reason) {
    SautiAacLcSynthesis next = state->channel[0];
    float raw[1024];
    float scaled[1024];
    if (!sauti_aac_lc_synthesis_spectral(&next, ics, tns, rate, spectral, raw))
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    for (unsigned i = 0; i < 1024u; i++) {
        float sample = ldexpf(raw[i], -16);
        if (!isfinite(sample)) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        scaled[i] = sample;
    }
    state->channel[0] = next;
    memcpy(pcm, scaled, sizeof scaled);
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

/* AAC-Only-M. Each payload after the first is table 4.16 plus one channel. PNS and intensity are not added. */
static int decode_mono_layers(SautiAacScalableState *state, const uint8_t *const *au,
                              const size_t *length, unsigned layers,
                              const SautiAacScalableConfig *cfg, float *pcm,
                              SautiAacScalableReason *reason) {
    SautiAacIcsInfo base;
    SautiAacTnsData tns;
    unsigned tns_on = 0;
    float sum[1024];
    size_t pos = 0;
    memset(&tns, 0, sizeof tns);
    memset(sum, 0, sizeof sum);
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
            uint32_t present = 0, ltp = 0;
            window = fill_window(au[0], length[0], &pos, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            base = ics;
            if (!take(au[0], length[0], &pos, 1, &present)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (present) {
                if (!sauti_aac_tns_parse(au[0], length[0], &pos, &ics, &tns))
                    return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                tns_on = 1u;
            }
            if (!take(au[0], length[0], &pos, 1, &ltp)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (ltp) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        } else {
            window = fill_extension(au[layer], length[layer], &pos, cfg->rate_index, &base, &ics);
            if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        if (!parse_channel(au[layer], length[layer], &pos, cfg->rate_index, &ics, &sections, &factors, quant))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (spectral_tool(&sections)) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        {
            int ext = take_extensions(au[layer], length[layer], &pos);
            if (ext == 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            if (ext < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
        }
        if (!sauti_aac_lc_dequantize(quant, cfg->rate_index, &ics, &sections, &factors, spec))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        for (unsigned i = 0; i < 1024u; i++) sum[i] += spec[i];
    }
    return commit_mono(state, &base, tns_on ? &tns : NULL, cfg->rate_index, sum, pcm, reason);
}

static int decode_one(SautiAacScalableState *state,
                              const uint8_t *au, size_t length,
                              const SautiAacScalableConfig *cfg,
                              float *pcm, SautiAacScalableReason *reason) {
    SautiAacIcsInfo ics;
    SautiAacSections sections[2];
    SautiAacScaleFactors factors[2];
    SautiAacTnsData tns[2];
    unsigned tns_on[2] = {0, 0};
    int32_t quant[2][1024];
    size_t pos = 0;
    unsigned channels;
    if (!state || !au || !cfg || !pcm || !state->ready || length == 0u || length > SIZE_MAX / 8u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (cfg->channels != state->channels || cfg->rate_index != state->rate_index ||
        (cfg->channels != 1u && cfg->channels != 2u) || cfg->rate_index > 12u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    channels = cfg->channels;
    memset(quant, 0, sizeof quant);
    memset(tns, 0, sizeof tns);
    {
        int window = fill_window(au, length, &pos, &ics);
        if (window == 0) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (window < 0) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    }
    uint32_t ms = 0;
    uint8_t ms_used[8][64];
    memset(ms_used, 0, sizeof ms_used);
    if (channels == 2u) {
        /* Table 4.15. Mask 2 means every transmitted band, same as channel_pair_element(). */
        if (!take(au, length, &pos, 2, &ms)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (ms == 3u) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (ics.group_count > 8u || ics.max_sfb > 64u) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        if (ms == 1u) {
            for (unsigned g = 0; g < ics.group_count; g++)
                for (unsigned sfb = 0; sfb < ics.max_sfb; sfb++) {
                    uint32_t used = 0;
                    if (!take(au, length, &pos, 1, &used)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
                    ms_used[g][sfb] = (uint8_t)used;
                }
        } else if (ms == 2u) {
            for (unsigned g = 0; g < ics.group_count; g++)
                for (unsigned sfb = 0; sfb < ics.max_sfb; sfb++) ms_used[g][sfb] = 1u;
        }
    }
    for (unsigned ch = 0; ch < channels; ch++) {
        uint32_t present = 0, ltp = 0;
        if (!take(au, length, &pos, 1, &present)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (present) {
            if (!sauti_aac_tns_parse(au, length, &pos, &ics, &tns[ch]))
                return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
            tns_on[ch] = 1u;
        }
        if (!take(au, length, &pos, 1, &ltp)) return fail(reason, SAUTI_AAC_SCALABLE_TRUNCATED, 0);
        if (ltp) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    }
    for (unsigned ch = 0; ch < channels; ch++) {
        memset(&sections[ch], 0, sizeof sections[ch]);
        memset(&factors[ch], 0, sizeof factors[ch]);
        if (!parse_channel(au, length, &pos, cfg->rate_index, &ics, &sections[ch], &factors[ch], quant[ch]))
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    }
    {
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
            memcpy(cpe.ms_used, ms_used, sizeof cpe.ms_used);
            for (unsigned ch = 0; ch < 2u; ch++) {
                cpe.channel[ch].ics = ics;
                cpe.channel[ch].sections = sections[ch];
                cpe.channel[ch].factors = factors[ch];
                memcpy(cpe.channel[ch].quant, quant[ch], sizeof quant[ch]);
                cpe.channel[ch].tns_present = tns_on[ch];
                if (tns_on[ch]) cpe.channel[ch].tns = tns[ch];
            }
            status = sauti_aac_cpe_spectra(&cpe, cfg->rate_index, &seed, spectral, &tool);
            if (status < 0) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
            if (status != 1) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            next[0].pns_seed = seed;
            next[1].pns_seed = seed;
            for (unsigned ch = 0; ch < 2u; ch++) {
                if (!sauti_aac_lc_synthesis_spectral(&next[ch], &ics, tns_on[ch] ? &tns[ch] : NULL,
                                                    cfg->rate_index, spectral[ch], raw[ch]))
                    return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
            }
        } else if (!sauti_aac_lc_synthesis_frame_tns(&next[0], cfg->rate_index, &ics, &sections[0], &factors[0],
                                                    quant[0], tns_on[0] ? &tns[0] : NULL, raw[0])) {
            return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
        }
        for (unsigned ch = 0; ch < channels; ch++) {
            for (unsigned i = 0; i < 1024u; i++) {
                float sample = ldexpf(raw[ch][i], -16);
                if (!isfinite(sample)) return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
                scaled[ch][i] = sample;
            }
        }
        memcpy(state->channel, next, sizeof next);
        for (unsigned ch = 0; ch < channels; ch++)
            memcpy(pcm + (size_t)ch * 1024u, scaled[ch], 1024u * sizeof(float));
    }
    return fail(reason, SAUTI_AAC_SCALABLE_OK, 1);
}

int sauti_aac_scalable_decode_layers(SautiAacScalableState *state,
                                     const uint8_t *const *au, const size_t *length,
                                     unsigned layers, const SautiAacScalableConfig *cfg,
                                     float *pcm, SautiAacScalableReason *reason) {
    if (!state || !au || !length || !cfg || !pcm || !state->ready || layers == 0u || layers > 8u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (cfg->channels != state->channels || cfg->rate_index != state->rate_index || cfg->rate_index > 12u)
        return fail(reason, SAUTI_AAC_SCALABLE_BAD, 0);
    if (layers == 1u) return decode_one(state, au[0], length[0], cfg, pcm, reason);
    /* Table 4.60: a stereo layer is not followed by a mono layer, and this slice
     * does not yet combine mono into stereo. Every layer here is mono. */
    if (cfg->channels != 1u) return fail(reason, SAUTI_AAC_SCALABLE_UNSUPPORTED, -1);
    return decode_mono_layers(state, au, length, layers, cfg, pcm, reason);
}

int sauti_aac_scalable_decode(SautiAacScalableState *state,
                              const uint8_t *au, size_t length,
                              const SautiAacScalableConfig *cfg,
                              float *pcm, SautiAacScalableReason *reason) {
    const uint8_t *one = au;
    size_t one_len = length;
    return sauti_aac_scalable_decode_layers(state, &one, &one_len, 1u, cfg, pcm, reason);
}
