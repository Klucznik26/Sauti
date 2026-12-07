#ifndef ATARI8_MPT_ENVELOPE_H
#define ATARI8_MPT_ENVELOPE_H
#include "atari8_mpt_sequence.h"

typedef struct {
    const Atari8Mpt *module;
    uint8_t offset,volume,audctl,fade_period,fade_counter;
} Atari8MptEnvelope;
typedef struct {
    uint8_t volume,audctl,action,parameter;
    bool active,advanced; /* active means selected data, not necessarily audible. */
} Atari8MptEnvelopeFrame;

/* Original MPT 2.4 envelope component, one tick per player call after the
 * sequence step. Borrows module and immutable image. Covers the sixteen
 * volume/control pairs, byte attenuation, note retrigger and tail fade.
 * Selection without a note retains envelope position and cached fade.
 * Frequency actions 1..7 are returned as descriptors, NOT executed. The
 * caller must implement them before treating this as a register renderer.
 * No pitch effects, POKEY writes, sample engine or PCM here.
 * Accesses are bounded by the module image, not inferred object spans.
 * Default x86-64 execution uses a checked NASM kernel; C is the portable
 * fallback/reference. Failed operations leave state/output unchanged. */
Atari8MptResult atari8_mpt_envelope_open(Atari8MptEnvelope *s,const Atari8Mpt *module);
Atari8MptResult atari8_mpt_envelope_tick(Atari8MptEnvelope *s,
    const Atari8MptChannel *voice,uint8_t events,bool stopped,Atari8MptEnvelopeFrame *out);
#endif
