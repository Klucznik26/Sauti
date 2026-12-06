#ifndef SAUTI_AAC_BSAC_H
#define SAUTI_AAC_BSAC_H
/* Native BSAC (MPEG-4 Audio AOT 22): configuration, layer planning,
 * arithmetic decoding and spectral reconstruction. Numeric model data have
 * separate provenance; no reference decoder is linked into this module. */
#include "sauti_aac_ep.h"
#include "sauti_aac_tns.h"
#include "sauti_aac_lc_synth.h"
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
/* Separate entry point for epConfig=1 ASC. Returns the same normalized core
 * configuration, for use with explicit ESC inputs below. It does not enable
 * epConfig=1 in raw-AU containers, or implement CRC/FEC (epConfig=2/3). */
int sauti_aac_bsac_esc_asc_parse(const uint8_t *asc,size_t length,SautiAacBsacConfig *out);
/* Metadata-only epConfig=2/3 ASC. Does not enable protected AU decoding.
 * core.bits ends after epConfig; bits includes EP config and directMapping.
 * Returns 1 parsed, 0 malformed, -1 unsupported (including reserved
 * directMapping=0). Outputs unchanged on failure.
 * Class/set arrays can be extracted separately with sauti_aac_ep_config_parse
 * starting at core.bits. Ordinary epConfig=0/1 parsers stay strict. */
typedef struct {
    SautiAacBsacConfig core;SautiAacEpConfig protection;
    unsigned ep_config,direct_mapping;size_t bits;
} SautiAacBsacEpConfig;
int sauti_aac_bsac_ep_asc_parse(const uint8_t *asc,size_t length,SautiAacBsacEpConfig *out);
/* One externally delimited ESC instance, MSB first. `bits` excludes byte
 * padding; unused low bits of the final byte are ignored. Caller supplies
 * present instances in category order (0..5), with no missing payload bits.
 * This API joins instances; it does not infer/validate category boundaries. */
typedef struct { const uint8_t *data;size_t bytes,bits; } SautiAacBsacEsc;
/* Concatenate 1..6 instances without per-instance byte padding. Combined AU
 * must be 8..2047 bytes, byte aligned and match its frame_length. Empty
 * instances are allowed (NULL data with zero bits). Output/length atomic on
 * failure. Source may alias destination. No memory allocation. */
int sauti_aac_bsac_esc_join(const SautiAacBsacEsc *classes,size_t count,
    uint8_t *au,size_t capacity,size_t *length);
/* One complete reassembled AU (all transport layers): 1 parsed, 0 malformed,
 * -1 unsupported LTP flag. Validates band bounds and TNS before committing.
 * Accepts both SBA modes, all four windows, mono/stereo and 1024/960 blocks.
 * This validates the header only, not the arithmetic payload. Atomic output. */
int sauti_aac_bsac_header_parse(const SautiAacBsacConfig *config,
    const uint8_t *au, size_t length, SautiAacBsacHeader *out);

/* One arithmetic context; plain assignment makes an independent saved copy.
 * `pending` is both the next input-bit demand and the VM's codeword-length
 * estimate (the first demand is 30 bits). The layer scheduler owns cursors. */
typedef struct {
    uint32_t value, range;
    unsigned pending;
} SautiAacBsacArith;
void sauti_aac_bsac_arith_init(SautiAacBsacArith *state);
/* Input `bits` is the exact available bit count, not a byte count. The caller
 * supplies ceil(bits/8) bytes. No implicit zero padding or reading beyond a
 * layer is allowed. Return 1 on success, 0 for invalid model/state/truncation.
 * State, cursor and symbol are all unchanged on failure.
 * Multi-symbol CDF: 1..512 descending/nonincreasing Q14 lower bounds, final
 * entry zero, implicit upper bound 16384; zero-width symbols are skipped.
 * Binary `frequency_zero` is the probability of symbol 0 (0..16384); its
 * interval orientation differs from the multi-symbol model's ordering. */
int sauti_aac_bsac_arith_symbol(SautiAacBsacArith *state,
    const uint8_t *data, size_t bits, size_t *cursor,
    const uint16_t *cdf, unsigned count, unsigned *symbol);
int sauti_aac_bsac_arith_binary(SautiAacBsacArith *state,
    const uint8_t *data, size_t bits, size_t *cursor,
    unsigned frequency_zero, unsigned *symbol);

#define SAUTI_BSAC_MAX_LAYERS 100u
typedef struct {
    unsigned group, frequency, cband, qband, flush;
    unsigned side_info_bits;
    unsigned start_bit, end_bit, source_end_bit; /* end may include explicit zero padding */
} SautiAacBsacLayer;
typedef struct {
    unsigned base_layers, layer_count, selected_layers, payload_bit, source_bits, logical_end_bit;
    SautiAacBsacLayer layer[SAUTI_BSAC_MAX_LAYERS];
} SautiAacBsacPlan;
/* Build the layer geometry and source bit budgets from a parsed header.
 * target=0 selects all encoded layers; otherwise 16..79 kb/s/channel.
 * Includes both SBA modes, four windows and grouped short-window regions.
 * This plans complete AUs, not truncated transport layers or PCM. Returns 1
 * on success, 0 for inconsistent configuration/header or impossible budgets;
 * output is unchanged on failure. max_sfb=0 produces a valid empty plan. */
int sauti_aac_bsac_plan(const SautiAacBsacConfig *config,
    const SautiAacBsacHeader *header,unsigned target,SautiAacBsacPlan *out);

typedef struct {
    int32_t quantized[2][1024]; /* natural [window][line] order for short blocks */
    int16_t scalefactor[2][8][64];
    uint8_t ms[8][64], intensity[8][64];
    uint8_t noise[2][8][64], noise_mode[8][64];
    unsigned channels, frame_samples;
} SautiAacBsacSpectrum;
/* Complete AU -> quantized spectra and side information, without dequantizing
 * or producing PCM. Current implementation accepts SBA/non-SBA mono/stereo and
 * all four windows, 1024/960. 1 decoded, 0 malformed/no memory, -1 unsupported
 * (unsupported header/config). Output is unchanged on failure. */
int sauti_aac_bsac_spectrum_decode(const SautiAacBsacConfig *config,
    const uint8_t *au,size_t length,unsigned target,SautiAacBsacSpectrum *out);

/* Stateful BSAC PCM decoder. Plain assignment makes an independent copy
 * for checkpoints; reset by init. Noise history is part of each checkpoint.
 * Reserved PNS mode 3 returns -1 rather than being ignored. */
typedef struct {
    SautiAacBsacConfig config;
    SautiAacLcSynthesis channel[2];
    uint32_t noise_seed;
} SautiAacBsacState;
int sauti_aac_bsac_state_init(SautiAacBsacState *state,const SautiAacBsacConfig *config);
/* One raw AU -> frame_samples interleaved floats per channel, full scale +/-1.
 * 1 success, 0 malformed/no memory, -1 unsupported. On any failure both PCM
 * and persistent state are unchanged. Output capacity is channels*frame_samples. */
int sauti_aac_bsac_decode(SautiAacBsacState *state,const uint8_t *au,
    size_t length,unsigned target,float *pcm);

/* Explicit ESC input -> ordinary native BSAC PCM, preserving the same
 * atomic state/output semantics as raw-AU decode. Initialize state with the
 * normalized result of esc_asc_parse. No implicit transport demultiplexing,
 * channel error correction or concealment is performed. */
int sauti_aac_bsac_esc_decode(SautiAacBsacState *state,const SautiAacBsacEsc *classes,
    size_t count,unsigned target,float *pcm);

/* Inject normalized BSAC noise after M/S and before intensity/TNS. Each noise
 * band has energy 2^(scalefactor/2). Uses an explicit signed 32-bit LCG stream.
 * Modes 0/1/2 provide independent/in-phase/out-of-phase stereo; reserved mode
 * 3 returns -1. Correlation requires noise in both channels. Seed and spectra
 * commit atomically; shared vectors advance the random history only once. */
int sauti_aac_bsac_pns_apply(const SautiAacBsacConfig *config,
    const SautiAacBsacHeader *header,const SautiAacBsacSpectrum *spectrum,
    uint32_t *seed,float output[2][1024]);
#endif
