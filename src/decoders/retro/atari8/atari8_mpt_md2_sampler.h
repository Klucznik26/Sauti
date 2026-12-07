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
#endif
