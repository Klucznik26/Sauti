#ifndef ATARI8_MPT_INSTRUMENT_H
#define ATARI8_MPT_INSTRUMENT_H
#include "atari8_mpt_envelope.h"

typedef struct {
    uint8_t frequency,pitch,amount,phase,offset,delay,bank,mode,transpose_phase;
} Atari8MptFrequency;
typedef struct {
    const uint8_t *low,*high;
    size_t count; /* 1..256. Driver-specific bytes, including any known overflow. */
} Atari8MptBassTable;
typedef struct {
    const Atari8Mpt *module;
    Atari8MptEnvelope envelopes[4];
    Atari8MptFrequency channels[4];
    uint8_t call_phase;
} Atari8MptInstrument;
typedef struct {
    uint8_t audf[4],audc[4],audctl;
    Atari8MptEnvelopeFrame envelopes[4];
} Atari8MptInstrumentFrame;

/* Original MPT 2.4 register-value computation, sampler disabled.
 * One valid sequence frame per tick, including order-load/wait frames.
 * Envelopes, all 8 modulation modes, 7 actions, filter-channel coupling
 * and optional driver-specific paired-bass lookup. No bus scheduling,
 * POKEY writes, sample engine or PCM. Supplied RANDOM bytes must represent
 * the appropriate read time; NULL is unsupported when action 7 needs one.
 * Bass lookup is explicit; missing/short tables are unsupported rather
 * than approximated. Borrow module/image and lookup data. Failed calls
 * leave the entire four-channel state/output unchanged. A future renderer
 * must also stage its sequence step before publishing this result. */
Atari8MptResult atari8_mpt_instrument_open(Atari8MptInstrument *s,const Atari8Mpt *module);
Atari8MptResult atari8_mpt_instrument_tick(Atari8MptInstrument *s,
    const Atari8MptSequenceFrame *control,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptInstrumentFrame *out);
/* MD2 processes only normal channels 1 then 0. Auxiliary frequencies 2/3
 * retain their state except for filter coupling from 0/1. Their envelopes,
 * actions and RANDOM reads are skipped. Use a fresh MD2 instrument state;
 * switching from another playback mode is outside this API. */
Atari8MptResult atari8_mpt_instrument_tick_md2(Atari8MptInstrument *s,
    const Atari8MptSequenceFrame *control,const uint8_t random[4],
    const Atari8MptBassTable *bass,Atari8MptInstrumentFrame *out);
#endif
