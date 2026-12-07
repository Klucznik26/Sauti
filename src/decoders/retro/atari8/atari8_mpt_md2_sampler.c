#include "atari8_mpt_md2_sampler.h"
Atari8MptResult atari8_mpt_md2_sampler_open(Atari8MptMd2Sampler *s,
    const Atari8Mpt *module,const Atari8MptBank *bank)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next={0};
    Atari8MptResult r=atari8_mpt_md2_melody_open(&next.melody,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_md2_drum_open(&next.drum,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_sampler_next(Atari8MptMd2Sampler *s,
    const uint8_t volume[16],const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out)
{
    if (!s || !volume || !out || s->melody.module!=s->drum.module || s->melody.bank!=s->drum.bank)
        return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Sampler next=*s; Atari8MptMd2SamplerFrame frame={0};
    Atari8MptResult r=atari8_mpt_md2_drum_next(&next.drum,&frame.drum);
    if (r!=ATARI8_MPT_OK) return r;
    if (frame.drum.write_upper) frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.upper};
    r=atari8_mpt_md2_melody_next(&next.melody,volume,external_bytes,&frame.melody[0]);
    if (r!=ATARI8_MPT_OK) return r;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody[0].value};
    if (frame.drum.write_lower) frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd207,frame.drum.lower};
    r=atari8_mpt_md2_melody_next(&next.melody,volume,external_bytes ? external_bytes+1 : NULL,&frame.melody[1]);
    if (r!=ATARI8_MPT_OK) return r;
    frame.writes[frame.write_count++]=(Atari8MptMd2Write){0xd205,frame.melody[1].value};
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
