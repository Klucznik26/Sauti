/* Independent envelope state; original player used only as external oracle. */
#include "atari8_mpt_envelope.h"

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
    if (stopped) {
        /* Original INIT clears RAM volume/fade, but leaves zero-page cursor
         * and AUDZER. Hardware stop writes zeros; do not expose stale AUDCTL
         * as an output contribution even though the internal byte survives. */
        next.volume=next.fade_period=next.fade_counter=0;
    } else {
        Atari8MptSpan span=s->module->instruments[voice->instrument];
        if (!voice->instrument_selected || !span.data) {
            next.volume=next.audctl=0;
        } else {
            size_t available=s->module->size-(size_t)(span.data-s->module->data);
            if (available<36) return ATARI8_MPT_BAD_FORMAT;
            if (events&ATARI8_MPT_EVENT_NOTE) {
                next.offset=0; next.fade_period=next.fade_counter=span.data[34];
            }
            if (next.offset<32) {
                uint8_t control=span.data[next.offset+1];
                frame.action=control&7u;
                if (frame.action) {
                    unsigned index=40u+(control>>5);
                    if (index>=available) return ATARI8_MPT_BAD_FORMAT;
                    frame.parameter=span.data[index];
                }
                next.volume=(uint8_t)(span.data[next.offset]-voice->attenuation);
                if (next.volume&0x10u) next.volume&=0xf0u; /* original SPRVOL=0x10 */
                next.offset+=2; frame.advanced=true;
            } else if (next.fade_period) {
                --next.fade_counter;
                if (!next.fade_counter) {
                    next.fade_counter=next.fade_period;
                    if (next.volume&15u) --next.volume;
                }
            }
            next.audctl=frame.action ? 0 : span.data[35];
            frame.active=true; frame.volume=next.volume; frame.audctl=next.audctl;
        }
    }
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
