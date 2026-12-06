#ifndef SAUTI_AAC_LC_FRAME_H
#define SAUTI_AAC_LC_FRAME_H
#include "sauti_aac_ssr.h"
#include "sauti_aac_lc_synth.h"
#include "sauti_aac_headers.h"
#include "sauti_aac_tns.h"
#include <stddef.h>
#include <stdint.h>

/* AAC-13/14: restricted mono, one-raw-block ADTS -> 1024 float samples.
 * Return 1 decoded, 0 malformed/truncated, -1 valid but unsupported tool.
 * Mono SCE supports PNS and inverse TNS; pulse/gain control are rejected.
 * CPE/stereo, intensity stereo, SBR and unsupported extensions remain gated.
 * On any failure PCM and synthesis state stay unchanged. */
int sauti_aac_lc_adts_mono_decode(const uint8_t *frame,size_t length,
                                 SautiAacLcSynthesis *state,
                                 float pcm[1024]);

/* Tool pulse (AAC-LC, okna dlugie): dodaje amplitudy do skwantowanych wspolczynnikow (q > 0: q + amp, w przeciwnym razie q - amp, jak w specyfikacji) PRZED odwrotna kwantyzacja.
 * Pasma szumowe (PNS), zerowe i intensywnosci sa pomijane, jak w FFmpeg.  1 = zastosowano (takze gdy cala pulsacja trafila w pominiete pasma), 0 = poza zakresem
 * (start_sfb >= liczby pasm albo pozycja >= 1024): ramka niepoprawna. */
#include "sauti_aac_syntax.h"
#include "sauti_aac_scalefactors.h"
int sauti_aac_lc_pulse_apply(int32_t quant[1024],unsigned rate_index,
                             const SautiAacIcsInfo *ics,
                             const SautiAacScaleFactors *factors,
                             const SautiAacPulseData *pulse);

/* Isolated parsed SCE from a raw_data_block. Produces the quantized spectrum
 * and scale factor fields. On failure leaves output and offset unchanged.
 * -1 = unsupported AAC element/tool; 0 = malformed or truncated. */
typedef struct {
    SautiAacIcsInfo ics;
    SautiAacSections sections;
    SautiAacScaleFactors factors;
    int32_t quant[1024];
    uint32_t global_gain;
    unsigned tns_present;
    SautiAacTnsData tns;
    unsigned gain_present;                  /* AAC SSR: gain_control_data() of this channel was present */
    SautiAacSsrGain gain;
} SautiAacLcMonoData;
int sauti_aac_lc_mono_parse(const uint8_t *raw,size_t length,
                           size_t *bit_offset,unsigned sample_rate_index,
                           SautiAacLcMonoData *out);
/* AAC-16: explicit failure diagnostics. Reasons describe the first
 * rejected feature or the stage where parsing/synthesis failed. */
typedef enum {
    SAUTI_AAC_REASON_OK=0,
    SAUTI_AAC_REASON_INVALID_ADTS,
    SAUTI_AAC_REASON_UNSUPPORTED_ADTS,
    SAUTI_AAC_REASON_UNSUPPORTED_PREFIX,
    SAUTI_AAC_REASON_UNSUPPORTED_FIL,
    SAUTI_AAC_REASON_INVALID_SCE,
    SAUTI_AAC_REASON_INVALID_SCALEFACTORS,
    SAUTI_AAC_REASON_PULSE,
    SAUTI_AAC_REASON_TNS,
    SAUTI_AAC_REASON_GAIN_CONTROL,
    SAUTI_AAC_REASON_PNS,
    SAUTI_AAC_REASON_INTENSITY,
    SAUTI_AAC_REASON_INVALID_SPECTRAL,
    SAUTI_AAC_REASON_UNSUPPORTED_ELEMENT,
    SAUTI_AAC_REASON_INVALID_TRAILING,
    SAUTI_AAC_REASON_INVALID_SYNTH,
    SAUTI_AAC_REASON_UNSUPPORTED_HISTORY,
    SAUTI_AAC_REASON_MID_SIDE,
    SAUTI_AAC_REASON_NO_MEMORY
} SautiAacReason;
const char *sauti_aac_reason_name(SautiAacReason reason);
/* Pojedynczy element kanalowy (ID_SCE = 0 albo ID_LFE = 3) od pozycji `*bit_offset` wskazujacej na jego id; pomija poprzedzajace elementy FIL (nie-SBR).  Dla wieloelementowych
 * ramek (sauti_aac_lc_multi).  1 / 0 / -1 jak sauti_aac_lc_mono_parse, powod w `reason`. */
int sauti_aac_lc_element_parse(const uint8_t *raw,size_t length,
                               size_t *bit_offset,unsigned rate_index,
                               unsigned element_id,SautiAacLcMonoData *out,
                               SautiAacReason *reason);
int sauti_aac_lc_adts_mono_decode_ex(const uint8_t *frame,size_t length,
                                     SautiAacLcSynthesis *state,
                                     float pcm[1024],SautiAacReason *reason);
#endif
