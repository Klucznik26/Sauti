#include "atari8_mpt_md2_melody.h"
Atari8MptResult atari8_mpt_md2_melody_open(Atari8MptMd2Melody *s,
    const Atari8Mpt *module,const Atari8MptBank *bank)
{
    if (!s || !module) return ATARI8_MPT_BAD_FORMAT;
    if (module->variant!=ATARI8_MPT_MD2) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBundle checked; Atari8MptResult r=atari8_mpt_bind(module,bank,&checked);
    if (r!=ATARI8_MPT_OK) return r;
    Atari8MptMd2Melody next={0}; next.module=module; next.bank=bank;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_melody_trigger(Atari8MptMd2Melody *s,
    unsigned instrument,uint16_t step)
{
    if (!s || !s->module || !s->bank || !s->bank->count || s->bank->count>16)
        return ATARI8_MPT_BAD_FORMAT;
    if (instrument>=32) return ATARI8_MPT_OUT_OF_RANGE;
    Atari8MptMd2Melody next=*s; unsigned slot=instrument&15u;
    next.fraction=0; next.address=0; next.end_page=0; next.step=0; next.triggered=true;
    if (slot<s->bank->count) {
        Atari8MptSpan span=s->bank->samples[slot];
        if (!span.data || !span.size || (span.size&255u) || (span.address&255u) ||
            span.size>65536u-span.address) return ATARI8_MPT_BAD_FORMAT;
        next.address=span.address; next.end_page=(uint8_t)((span.address+span.size)>>8); next.step=step;
    }
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_melody_next(Atari8MptMd2Melody *s,
    const uint8_t volume[16],const uint8_t *external_byte,Atari8MptMd2MelodyFrame *out)
{
    if (!s || !out || !volume || !s->module || !s->bank || !s->bank->count || s->bank->count>16)
        return ATARI8_MPT_BAD_FORMAT;
    if (!s->triggered) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptMd2Melody next=*s; Atari8MptMd2MelodyFrame frame={0};
    unsigned fraction=(unsigned)s->fraction+(s->step&255u);
    unsigned low=(s->address&255u)+(s->step>>8)+(fraction>>8);
    next.fraction=(uint8_t)fraction;
    next.address=(uint16_t)(s->address+(s->step>>8)+(fraction>>8));
    frame.sample_address=next.address;
    if (low>255u && (next.address>>8)==s->end_page) {
        next.step=0; frame.stopped=true; frame.value=s->end_page;
    } else {
        uint8_t packed=0; bool mapped=false;
        for (unsigned i=0;i<s->bank->count;++i) {
            Atari8MptSpan span=s->bank->samples[i];
            if (next.address>=span.address && (size_t)(next.address-span.address)<span.size) {
                if (!span.data) return ATARI8_MPT_BAD_FORMAT;
                packed=span.data[next.address-span.address]; mapped=true; break;
            }
        }
        if (!mapped) {
            if (!external_byte) return ATARI8_MPT_UNSUPPORTED;
            packed=*external_byte; frame.external=true;
        }
        frame.nibble=(uint8_t)((next.fraction&128u ? packed : packed>>4)&15u);
        frame.value=volume[frame.nibble];
    }
    frame.level=frame.value&15u;
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
