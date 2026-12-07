#ifndef ATARI8_MPT_ENVELOPE_KERNEL_H
#define ATARI8_MPT_ENVELOPE_KERNEL_H
#include "atari8_mpt_envelope.h"
#include <stddef.h>
enum { SAUTI_MPT_ENVELOPE_NOTE=1, SAUTI_MPT_ENVELOPE_STOP=128 };
/* NASM x86-64 uses pointer=8; portable hosts use the matching C structure.
 * Check every byte offset and all six output bytes used by assembly. */
typedef char Atari8MptEnvelopeLayout[(offsetof(Atari8MptEnvelope,module)==0 &&
    offsetof(Atari8MptEnvelope,offset)==sizeof(void *) &&
    offsetof(Atari8MptEnvelope,volume)==sizeof(void *)+1 &&
    offsetof(Atari8MptEnvelope,audctl)==sizeof(void *)+2 &&
    offsetof(Atari8MptEnvelope,fade_period)==sizeof(void *)+3 &&
    offsetof(Atari8MptEnvelope,fade_counter)==sizeof(void *)+4 &&
    sizeof(Atari8MptEnvelopeFrame)==6 &&
    offsetof(Atari8MptEnvelopeFrame,volume)==0 && offsetof(Atari8MptEnvelopeFrame,audctl)==1 &&
    offsetof(Atari8MptEnvelopeFrame,action)==2 && offsetof(Atari8MptEnvelopeFrame,parameter)==3 &&
    offsetof(Atari8MptEnvelopeFrame,active)==4 && offsetof(Atari8MptEnvelopeFrame,advanced)==5 &&
    (unsigned)ATARI8_MPT_EVENT_NOTE==(unsigned)SAUTI_MPT_ENVELOPE_NOTE) ? 1 : -1];
/* Internal checked envelope kernel. Caller supplies valid, distinct state
 * and output; cursor is even and <=32. Instrument is NULL for absence, or
 * points to exactly available immutable bytes. STOP ignores instrument.
 * Checks the fixed header and only the selected, used parameter byte before
 * modifying anything. False leaves state AND output unchanged. True emits
 * all six frame bytes. Module pointer/padding are never modified. No I/O,
 * allocation, frequency actions, sample triggering or bus-cycle timing. */
bool sauti_mpt_envelope_step(Atari8MptEnvelope *s,const uint8_t *instrument,
    size_t available,uint8_t attenuation,uint8_t flags,Atari8MptEnvelopeFrame *out);
#endif
