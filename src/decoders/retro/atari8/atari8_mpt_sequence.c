/* Independent control-state implementation. Semantics checked against the
 * original 6502/mpt.asx externally; no player code included or linked. */
#include "atari8_mpt_sequence.h"
#include "atari8_mpt_pattern_kernel.h"
#include "atari8_mpt_order_kernel.h"
#include <string.h>

Atari8MptResult atari8_mpt_sequence_open(Atari8MptSequence *s,
    const Atari8Mpt *module,unsigned position,uint64_t limit)
{
    if (!s || !module || !module->data || !limit) return ATARI8_MPT_BAD_FORMAT;
    if (position>=128 || position>=module->track_length[0]/2) return ATARI8_MPT_OUT_OF_RANGE;
    Atari8MptSequence next={0}; next.module=module; next.call_limit=limit;
    next.next_position=(uint8_t)position; next.row=module->pattern_rows;
    next.timer=1; next.tempo=(uint8_t)(module->tempo-1u); next.playing=true;
    *s=next; return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_sequence_set_end_policy(Atari8MptSequence *s,Atari8MptEndPolicy policy)
{
    if (!s || !s->module || s->calls || !s->playing ||
        (policy!=ATARI8_MPT_END_STRICT && policy!=ATARI8_MPT_END_TRACK0))
        return ATARI8_MPT_BAD_FORMAT;
    if (policy==ATARI8_MPT_END_TRACK0 && s->module->track_length[0]>256)
        return ATARI8_MPT_UNSUPPORTED;
    s->end_policy=policy; return ATARI8_MPT_OK;
}
static void stop(Atari8MptSequence *s,Atari8MptSequenceFrame *frame)
{
    memset(s->channels,0,sizeof s->channels);
    s->next_position=s->row=s->timer=0; s->playing=false; frame->stopped=true;
    s->track_end_pending=false; s->end_reason=ATARI8_MPT_ENDED_STOP;
}
static Atari8MptResult order(Atari8MptSequence *s,Atari8MptSequenceFrame *frame)
{
    unsigned position=s->next_position;
    for (unsigned ch=0;ch<4;++ch) {
        Atari8MptChannel *voice=&s->channels[ch];
        Atari8MptSpan track=s->module->tracks[ch];
        uint8_t io[2]={(uint8_t)position,0};
        Atari8MptResult r=sauti_mpt_order(voice,track.data,track.size,
            s->module->track_length[ch],s->module->padded_tracks,io);
        if (r!=ATARI8_MPT_OK) return r;
        if (io[1]) { frame->stop_channel=(uint8_t)ch; stop(s,frame); return ATARI8_MPT_OK; }
        position=io[0];
    }
    s->next_position=(uint8_t)((position+1u)&127u);
    s->track_end_pending=position+1u==s->module->track_length[0]/2;
    frame->pattern_started=true; return ATARI8_MPT_OK;
}
static Atari8MptResult pattern_row(Atari8MptSequence *s,unsigned ch,uint8_t *flags)
{
    Atari8MptChannel *voice=&s->channels[ch];
    Atari8MptSpan pattern=s->module->patterns[voice->pattern];
    if (!pattern.data) return ATARI8_MPT_OK; /* absent pattern holds instrument state */
    /* A pointer is an entry point, not a length: another pattern may begin
     * inside this one's stream. Preserve shared suffixes, bounded by the
     * module image and the player's byte cursor rather than the next pointer. */
    size_t available=s->module->size-(size_t)(pattern.data-s->module->data);
    uint8_t globals[3]={s->row,s->timer,s->tempo};
    Atari8MptResult r=sauti_mpt_pattern(voice,pattern.data,available,globals,s->module->pattern_rows,flags);
    if (r==ATARI8_MPT_OK) {
        s->row=globals[0]; s->timer=globals[1]; s->tempo=globals[2];
    }
    return r;
}
Atari8MptResult atari8_mpt_sequence_step(Atari8MptSequence *s,Atari8MptSequenceFrame *out)
{
    if (!s || !out || !s->module) return ATARI8_MPT_BAD_FORMAT;
    if (!s->playing) return ATARI8_MPT_EOF;
    /* A finite container boundary is a playback policy, not an additional
     * 6502 call. Do not decrement timers or clear instrument/channel state. */
    if (s->end_policy==ATARI8_MPT_END_TRACK0 && s->track_end_pending &&
        s->row>=s->module->pattern_rows && s->timer==1) {
        s->playing=false; s->end_reason=ATARI8_MPT_ENDED_TRACK0;
        return ATARI8_MPT_EOF;
    }
    if (s->calls==s->call_limit) return ATARI8_MPT_LIMIT;
    Atari8MptSequence next=*s; Atari8MptSequenceFrame frame={0};
    frame.call=++next.calls;
    --next.timer;
    if (next.row>=next.module->pattern_rows) {
        if (!next.timer) {
            next.row=0;
            Atari8MptResult r=order(&next,&frame);
            if (r!=ATARI8_MPT_OK) return r;
        }
    } else if (next.timer&0x80u) {
        next.timer=next.tempo; frame.row_decoded=true; frame.row=next.row;
        for (int ch=3;ch>=0;--ch) {
            --next.channels[ch].skip;
            if (!(next.channels[ch].skip&0x80u)) continue;
            if (!next.module->patterns[next.channels[ch].pattern].data) continue;
            Atari8MptResult r=pattern_row(&next,(unsigned)ch,&frame.flags[ch]);
            if (r!=ATARI8_MPT_OK) return r;
            next.channels[ch].skip=next.channels[ch].spacing;
        }
        ++next.row;
    }
    frame.tempo=next.tempo; memcpy(frame.channels,next.channels,sizeof frame.channels);
    *s=next; *out=frame; return ATARI8_MPT_OK;
}
