#ifndef ATARI8_RMT_VOICE_H
#define ATARI8_RMT_VOICE_H

#include "atari8_rmt.h"

/* Experimental register-producing voice. The caller supplies the effective
 * 0..15 volume, including tracker/envelope volume scaling. This initial
 * implementation supports direct-frequency commands and rejects effects
 * it cannot reproduce rather than approximating them. */
typedef struct {
    Atari8RmtEnvelopeCursor envelope;
    uint8_t frequency;
} Atari8RmtVoice;

typedef struct {
    uint8_t audf, audc;
} Atari8RmtVoiceOutput;

Atari8RmtResult atari8_rmt_voice_init(Atari8RmtVoice *voice,
                                       const Atari8RmtInstrument *instrument);
/* Each call consumes one envelope tick. Returns UNSUPPORTED without changing
 * the voice or output if a step needs an unimplemented effect or distortion. */
Atari8RmtResult atari8_rmt_voice_tick(Atari8RmtVoice *voice,
                                       uint8_t effective_volume,
                                       Atari8RmtVoiceOutput *output);

#endif
