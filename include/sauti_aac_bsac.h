#ifndef SAUTI_AAC_BSAC_H
#define SAUTI_AAC_BSAC_H
/* Native BSAC syntax (MPEG-4 Audio AOT 22). This module parses configuration
 * and side information only; arithmetic spectra and PCM are not decoded yet.
 * No reference implementation or model tables are embedded here. */
#include "sauti_aac_tns.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    unsigned rate_index, sample_rate, channels, frame_samples;
    unsigned extension, num_of_subframe, layer_length;
    size_t bits;                    /* ASC end, including epConfig */
} SautiAacBsacConfig;

typedef struct {
    unsigned frame_bytes, header_length, sba_mode, top_layer, base_snf, base_band;
    unsigned max_scalefactor[2], cband_side_info_type[2];
    unsigned scf_model0[2], scf_model1[2], max_sfb_side_info_length[2];
    SautiAacIcsInfo ics;             /* common window information, no prediction */
    unsigned pns_present, pns_start_sfb, stereo_mode;
    unsigned tns_present[2];
    SautiAacTnsData tns[2];
    size_t payload_bit;             /* arithmetic payload starts here (not byte aligned) */
} SautiAacBsacHeader;

/* 1 parsed, 0 malformed/truncated, -1 unsupported (other AOT, PCE, core
 * dependency, unknown explicit rate, nonzero epConfig / extensionFlag3).
 * Output is unchanged on any failure. A standard ASC includes epConfig;
 * historical VM configs omitting it must be normalized by the VM extractor. */
int sauti_aac_bsac_asc_parse(const uint8_t *asc, size_t length, SautiAacBsacConfig *out);
/* One complete reassembled AU (all transport layers): 1 parsed, 0 malformed,
 * -1 unsupported LTP flag. Validates band bounds and TNS before committing.
 * Accepts both SBA modes, all four windows, mono/stereo and 1024/960 blocks.
 * This validates the header only, not the arithmetic payload. Atomic output. */
int sauti_aac_bsac_header_parse(const SautiAacBsacConfig *config,
    const uint8_t *au, size_t length, SautiAacBsacHeader *out);
#endif
