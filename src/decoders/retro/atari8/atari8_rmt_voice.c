#include "atari8_rmt_voice.h"
#include <string.h>

Atari8RmtResult atari8_rmt_voice_init(Atari8RmtVoice *voice,
                                       const Atari8RmtInstrument *instrument)
{
    Atari8RmtVoice next;
    Atari8RmtResult r;
    if (!voice || !instrument || !instrument->data)
        return ATARI8_RMT_BAD_FORMAT;
    memset(&next,0,sizeof(next));
    r=atari8_rmt_envelope_init(&next.envelope,instrument);
    if (r!=ATARI8_RMT_OK) return r;
    /* The frequency-table, modulation and global AUDCTL paths are not yet
     * modeled. An all-zero table has no pitch effect. */
    if (instrument->audctl || instrument->volume_slide || instrument->delay ||
        instrument->table_control)
        return ATARI8_RMT_UNSUPPORTED;
    for (size_t i=12u;i<=(size_t)instrument->table_end;++i)
        if (instrument->data[i]) return ATARI8_RMT_UNSUPPORTED;
    *voice=next;
    return ATARI8_RMT_OK;
}

Atari8RmtResult atari8_rmt_voice_tick(Atari8RmtVoice *voice,
                                       uint8_t effective_volume,
                                       Atari8RmtVoiceOutput *output)
{
    Atari8RmtVoice next;
    Atari8RmtVoiceOutput result;
    Atari8RmtEnvelopeStep step;
    Atari8RmtResult r;
    if (!voice || !output || effective_volume>15u)
        return ATARI8_RMT_BAD_FORMAT;
    next=*voice;
    r=atari8_rmt_envelope_next(&next.envelope,&step);
    if (r!=ATARI8_RMT_OK) return r;
    if (step.filter || step.portamento) return ATARI8_RMT_UNSUPPORTED;
    if (step.command==1u) {
        if (step.distortion==6u || step.distortion==14u)
            return ATARI8_RMT_UNSUPPORTED;
        next.frequency=step.parameter;
        result.audf=next.frequency;
        result.audc=(uint8_t)((step.distortion<<4)|effective_volume);
    } else {
        return ATARI8_RMT_UNSUPPORTED;
    }
    *voice=next;
    *output=result;
    return ATARI8_RMT_OK;
}
