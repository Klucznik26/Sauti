#include "atari8_mpt_md2_drum.h"
Atari8MptResult atari8_mpt_md2_drum_open(Atari8MptMd2Drum *s,
    const Atari8Mpt *module,const Atari8MptBank *bank)
{
    if (!s || !module) return ATARI8_MPT_BAD_FORMAT;
    if (module->variant!=ATARI8_MPT_MD2) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBundle checked; Atari8MptResult r=atari8_mpt_bind(module,bank,&checked);
    if (r!=ATARI8_MPT_OK) return r;
    Atari8MptMd2Drum next={0}; next.module=module; next.bank=bank;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_drum_trigger(Atari8MptMd2Drum *s,unsigned instrument)
{
    if (!s || !s->module || !s->bank || !s->bank->count || s->bank->count>16)
        return ATARI8_MPT_BAD_FORMAT;
    if (instrument>=32) return ATARI8_MPT_OUT_OF_RANGE;
    Atari8MptMd2Drum next=*s; unsigned slot=instrument&15u;
    next.enabled=false; next.address&=255u;
    if (slot<s->bank->count) {
        Atari8MptSpan span=s->bank->samples[slot];
        if (!span.data || !span.size || (span.size&255u) || (span.address&255u) ||
            span.size>65536u-span.address) return ATARI8_MPT_BAD_FORMAT;
        next.address=span.address; next.pages=(uint8_t)(span.size>>8); next.enabled=true;
    }
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_drum_next(Atari8MptMd2Drum *s,Atari8MptMd2DrumFrame *out)
{
    if (!s || !out || !s->module || !s->bank || !s->bank->count || s->bank->count>16)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Drum next=*s; Atari8MptMd2DrumFrame frame={0}; uint8_t packed=0;
    frame.sample_address=s->address; frame.write_upper=s->enabled;
    if (s->enabled) {
        bool found=false;
        for (unsigned i=0;i<s->bank->count;++i) {
            Atari8MptSpan span=s->bank->samples[i];
            if (s->address>=span.address && (size_t)(s->address-span.address)<span.size) {
                if (!span.data) return ATARI8_MPT_BAD_FORMAT;
                packed=span.data[s->address-span.address]; found=true; break;
            }
        }
        if (!found) return ATARI8_MPT_BAD_FORMAT;
        frame.upper=(uint8_t)((packed>>4)|0x10u);
    }
    ++next.address;
    if (!(next.address&255u)) {
        --next.pages;
        if (!next.pages) next.enabled=false;
    }
    frame.write_lower=next.enabled; frame.ended=s->enabled && !next.enabled;
    if (frame.write_lower) frame.lower=(uint8_t)(packed|0x10u);
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
