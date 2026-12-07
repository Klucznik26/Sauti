/* Portable fallback and differential reference for the checked NASM kernel. */
#include "../decoders/retro/atari8/atari8_mpt_envelope_kernel.h"
bool sauti_mpt_envelope_step(Atari8MptEnvelope *s,const uint8_t *p,
    size_t available,uint8_t attenuation,uint8_t flags,Atari8MptEnvelopeFrame *out)
{
    unsigned offset=(flags&SAUTI_MPT_ENVELOPE_NOTE) ? 0 : s->offset;
    if (!(flags&SAUTI_MPT_ENVELOPE_STOP) && p) {
        if (available<36) return false;
        if (offset<32) {
            uint8_t control=p[offset+1];
            if ((control&7u) && 40u+(control>>5)>=available) return false;
        }
    }
    Atari8MptEnvelopeFrame frame={0};
    if (flags&SAUTI_MPT_ENVELOPE_STOP) {
        s->volume=s->fade_period=s->fade_counter=0;
    } else if (!p) {
        s->volume=s->audctl=0;
    } else {
        if (flags&SAUTI_MPT_ENVELOPE_NOTE) {
            s->offset=0; s->fade_period=s->fade_counter=p[34];
        }
        if (s->offset<32) {
            uint8_t control=p[s->offset+1];
            frame.action=control&7u;
            if (frame.action) frame.parameter=p[40u+(control>>5)];
            s->volume=(uint8_t)(p[s->offset]-attenuation);
            if (s->volume&0x10u) s->volume&=0xf0u;
            s->offset+=2; frame.advanced=true;
        } else if (s->fade_period) {
            --s->fade_counter;
            if (!s->fade_counter) {
                s->fade_counter=s->fade_period;
                if (s->volume&15u) --s->volume;
            }
        }
        s->audctl=frame.action ? 0 : p[35];
        frame.active=true; frame.volume=s->volume; frame.audctl=s->audctl;
    }
    *out=frame; return true;
}
