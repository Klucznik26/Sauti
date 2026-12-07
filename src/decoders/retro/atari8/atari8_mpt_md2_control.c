#include "atari8_mpt_md2_control.h"
#include <string.h>
Atari8MptResult atari8_mpt_md2_control_open(Atari8MptMd2Control *s,
    const Atari8Mpt *module,const Atari8MptBank *bank,unsigned position,uint64_t limit)
{
    if (!s) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Control next={0};
    Atari8MptResult r=atari8_mpt_md2_sampler_open(&next.sampler,module,bank);
    if (r!=ATARI8_MPT_OK) return r;
    r=atari8_mpt_sequence_open(&next.sequence,module,position,limit);
    if (r!=ATARI8_MPT_OK) return r;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_control_step(Atari8MptMd2Control *s,
    const Atari8MptMd2Tables *tables,Atari8MptMd2ControlFrame *out)
{
    if (!s || !out || !s->sequence.module || s->sequence.module!=s->sampler.melody.module ||
        s->sequence.module!=s->sampler.drum.module) return ATARI8_MPT_BAD_FORMAT;
    Atari8MptMd2Control next=*s; Atari8MptMd2ControlFrame frame={0};
    Atari8MptResult r=atari8_mpt_sequence_step(&next.sequence,&frame.music);
    if (r==ATARI8_MPT_EOF) { s->sequence=next.sequence; return r; }
    if (r!=ATARI8_MPT_OK) return r;
    if (!frame.music.stopped) {
        if (frame.music.flags[3]&ATARI8_MPT_EVENT_NOTE) {
            r=atari8_mpt_md2_drum_trigger(&next.sampler.drum,frame.music.channels[3].instrument);
            if (r!=ATARI8_MPT_OK) return r;
            frame.drum_triggered=true;
        }
        if (frame.music.flags[2]&ATARI8_MPT_EVENT_NOTE) {
            uint8_t pitch=frame.music.channels[2].pitch;
            if (!tables || !tables->pitch_low || !tables->pitch_high || !tables->pitch_count ||
                tables->pitch_count>256 || pitch>=tables->pitch_count) return ATARI8_MPT_UNSUPPORTED;
            uint16_t step=(uint16_t)(tables->pitch_low[pitch]|(unsigned)tables->pitch_high[pitch]<<8);
            r=atari8_mpt_md2_melody_trigger(&next.sampler.melody,frame.music.channels[2].instrument,step);
            if (r!=ATARI8_MPT_OK) return r;
            frame.melody_triggered=true;
        }
        if (frame.music.flags[2]) {
            next.volume_level=frame.music.channels[2].attenuation^15u;
            frame.volume_updated=true;
        }
        if (!next.volume_ready || frame.volume_updated) {
            if (!tables || !tables->dac || tables->dac_size<256) return ATARI8_MPT_UNSUPPORTED;
            memcpy(next.volume,tables->dac+(unsigned)next.volume_level*16u,16); next.volume_ready=true;
        }
    }
    frame.volume_level=next.volume_level;
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_md2_control_pair(Atari8MptMd2Control *s,
    const uint8_t external_bytes[2],Atari8MptMd2SamplerFrame *out)
{
    if (!s || !out) return ATARI8_MPT_BAD_FORMAT;
    if (!s->volume_ready) return ATARI8_MPT_UNSUPPORTED;
    return atari8_mpt_md2_sampler_next(&s->sampler,s->volume,external_bytes,out);
}
