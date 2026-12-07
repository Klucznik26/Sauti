#include "atari8_mpt_md1.h"
Atari8MptResult atari8_mpt_md1_open(Atari8MptMd1 *s,
    const Atari8Mpt *module,const Atari8MptBank *bank)
{
    if (!s || !module) return ATARI8_MPT_BAD_FORMAT;
    if (module->variant!=ATARI8_MPT_MD1) return ATARI8_MPT_UNSUPPORTED;
    Atari8MptBundle checked;
    Atari8MptResult r=atari8_mpt_bind(module,bank,&checked);
    if (r!=ATARI8_MPT_OK) return r;
    Atari8MptMd1 next={0}; next.module=module; next.bank=bank; next.channel=255;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_trigger(Atari8MptMd1 *s,uint8_t note,unsigned channel)
{
    if (!s || !s->module || !s->bank) return ATARI8_MPT_BAD_FORMAT;
    if (note>=64 || channel>=4) return ATARI8_MPT_OUT_OF_RANGE;
    unsigned sample=(note-1u)&15u;
    if (sample<s->bank->count) {
        Atari8MptSpan span=s->bank->samples[sample];
        if (!span.data || !span.size || (span.size&255u) || (span.address&255u) ||
            span.size>65536u-span.address) return ATARI8_MPT_BAD_FORMAT;
    }
    Atari8MptMd1 next=*s; next.position=0; next.low=false;
    next.sample=(uint8_t)sample; next.channel=(uint8_t)channel;
    next.active=sample<s->bank->count;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_next(Atari8MptMd1 *s,Atari8MptMd1Frame *out)
{
    if (!s || !s->module || !s->bank || !out) return ATARI8_MPT_BAD_FORMAT;
    if (!s->active) return ATARI8_MPT_EOF;
    if (s->sample>=s->bank->count || s->sample>=16 || s->channel>=4)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSpan span=s->bank->samples[s->sample];
    if (!span.data || s->position>=span.size) return ATARI8_MPT_BAD_FORMAT;
    uint8_t packed=span.data[s->position];
    Atari8MptMd1 next=*s; Atari8MptMd1Frame frame={0};
    frame.address=(uint16_t)(0xd201u+s->channel*2u);
    frame.value=(uint8_t)(0x10u|(s->low ? packed : packed>>4));
    frame.level=frame.value&15u;
    if (s->low) { ++next.position; next.active=next.position<span.size; }
    next.low=!s->low; frame.last=!next.active;
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md1_cancel(Atari8MptMd1 *s)
{
    if (!s || !s->module || !s->bank) return ATARI8_MPT_BAD_FORMAT;
    s->active=s->low=false; s->position=0; s->channel=255; s->sample=0;
    return ATARI8_MPT_OK;
}
