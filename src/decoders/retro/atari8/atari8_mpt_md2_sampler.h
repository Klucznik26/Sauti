#ifndef ATARI8_MPT_MD2_SAMPLER_H
#define ATARI8_MPT_MD2_SAMPLER_H
#include "atari8_mpt_md2_melody.h"
#include "atari8_mpt_md2_drum.h"
typedef struct {
    Atari8MptMd2Melody melody;
    Atari8MptMd2Drum drum;
} Atari8MptMd2Sampler;
typedef struct { uint16_t address; uint8_t value; } Atari8MptMd2Write;
typedef struct {
    Atari8MptMd2Write writes[4];
    uint8_t write_count;
    Atari8MptMd2MelodyFrame melody[2];
    Atari8MptMd2DrumFrame drum;
} Atari8MptMd2SamplerFrame;
/* Private untimed uninterrupted K2..K5 pair. Trigger the exposed component
 * states explicitly (melody is required, including an explicit empty slot).
 * Order: optional drum upper D207, melody D205, optional drum lower D207,
 * melody D205. Each melody step advances its fractional cursor separately.
 * external_bytes, when non-NULL, supplies two exact unmapped guest reads;
 * mapped/end-page reads ignore the corresponding entry. volume is fixed
 * across this pair. No mid-pair callbacks or mutable bank memory modeled.
 * Both voices and the entire write list commit together only on success;
 * a missing second guest byte cannot consume the first half or drum tail.
 * Open is neutral, without original INIT writes. No song sequencing,
 * VCOUNT/IRQ timing, hardware writes or PCM rendering is performed here.
 * State/output must be distinct. */
Atari8MptResult atari8_mpt_md2_sampler_open(Atari8MptMd2Sampler *s,
    const Atari8Mpt *module,const Atari8MptBank *bank);
Atari8MptResult atari8_mpt_md2_sampler_next(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out);
typedef struct {
    uint64_t entry_cycle; /* first opcode of K2 on the global ANTIC timeline */
    uint16_t pair_address,melody_address,volume_address;
    bool ntsc,repeat; /* repeat: return to K2; false: return through RTS */
    bool refresh; /* Display-disabled ANTIC refresh, nine stalls per line. */
} Atari8MptMd2PairTiming;
typedef struct {
    Atari8MptMd2SamplerFrame pair;
    uint64_t cycles[4]; /* matching pair.writes, bus write completion */
    uint64_t next_cycle; /* next K2 entry, or completion of final RTS */
} Atari8MptMd2TimedPair;
/* Uninterrupted original K2..K5 with K6 and VCOUNT polling, PAL/NTSC.
 * VCOUNT is sampled at the last physical bus slot of each LDX/CPX,
 * including the early h=111 transition and one-slot frame-end value.
 * Addresses describe the unmodified MPT 2.4 code layout and DAC table.
 * Assumes Y=0, decimal clear, fixed volume, no IRQ/video DMA/PLAY intervention,
 * and no code/zero-page changes during the pair. Disabled drum loads still
 * consume their original cycles. End-of-sample suppresses the lower store.
 * Optional refresh advances CPU segments through the shared NASM clock and
 * resamples VCOUNT after each physical read, rather than stretching a raw
 * pair's final timestamps. All state/output commit together, including on
 * overflow/missing RAM.
 * This is a timed pair primitive, not a complete song scheduler or PCM. */
Atari8MptResult atari8_mpt_md2_sampler_next_timed(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2TimedPair *out);
typedef struct {
    const Atari8Mpt *module;
    const Atari8MptBank *bank;
    uint64_t cycle; /* immediately after first D205, before second LDX VCOUNT */
    uint16_t pair_address,melody_address;
    bool ntsc,pending;
    bool refresh;
} Atari8MptMd2PairBoundary;
typedef struct {
    Atari8MptMd2Write writes[2];
    uint64_t cycles[2],next_cycle;
    uint8_t write_count;
    Atari8MptMd2MelodyFrame melody;
    Atari8MptMd2DrumFrame drum;
} Atari8MptMd2TimedHalf;
/* Split at the instruction boundary immediately after the first STA D205.
 * Begin advances melody once, but leaves drum pointer/pages unchanged.
 * Resume may follow a caller-scheduled PLAY or delay: it rereads the current
 * drum byte, advances drum, and uses current melody/volume/return policy.
 * Caller preserves CPU registers/flags across the intervention; no IRQ entry
 * or PLAY cost is inferred. Resume entry must be >= boundary.cycle, with
 * unchanged module/bank, K2/K6 addresses, clock and refresh mode; DAC base may change.
 * Begin/resume each commit state, boundary and output atomically. Resume
 * consumes boundary.pending only on success, so missing RAM can be retried.
 * Do not substitute the full-pair API for the pending second half. Begin's
 * drum output contains only sample_address/upper/write_upper; resume's drum
 * output describes the freshly read pair byte (only its lower write emits).
 * All objects and outputs must be distinct. */
Atari8MptResult atari8_mpt_md2_sampler_begin(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t *external_byte,
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2PairBoundary *boundary,
    Atari8MptMd2TimedHalf *out);
Atari8MptResult atari8_mpt_md2_sampler_resume(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t *external_byte,
    const Atari8MptMd2PairTiming *timing,Atari8MptMd2PairBoundary *boundary,
    Atari8MptMd2TimedHalf *out);
#endif
