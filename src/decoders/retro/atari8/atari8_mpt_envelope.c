/* Independent envelope state; original player used only as external oracle. */
#include "atari8_mpt_envelope.h"
#include "atari8_mpt_envelope_kernel.h"

Atari8MptResult atari8_mpt_envelope_open(Atari8MptEnvelope *s,const Atari8Mpt *module)
{
    if (!s || !module || !module->data) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptEnvelope next={0}; next.module=module; *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_envelope_tick(Atari8MptEnvelope *s,
    const Atari8MptChannel *voice,uint8_t events,bool stopped,Atari8MptEnvelopeFrame *out)
{
    if (!s || !s->module || !voice || !out || voice->instrument>=32 ||
        s->offset>32 || (s->offset&1u)) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptEnvelope next=*s; Atari8MptEnvelopeFrame frame={0};
    const uint8_t *instrument=NULL; size_t available=0;
    if (!stopped && voice->instrument_selected) {
        Atari8MptSpan span=s->module->instruments[voice->instrument];
        if (span.data) {
            instrument=span.data;
            available=atari8_mpt_instrument_available(s->module,voice->instrument);
        }
    }
    uint8_t flags=(events&ATARI8_MPT_EVENT_NOTE)|(stopped ? SAUTI_MPT_ENVELOPE_STOP : 0);
    if (!sauti_mpt_envelope_step(&next,instrument,available,voice->attenuation,flags,&frame))
        return ATARI8_MPT_BAD_FORMAT;
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
