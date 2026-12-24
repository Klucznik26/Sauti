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
    if (s->end_policy==ATARI8_MPT_END_TRACK0 &&
        s->row>=s->module->pattern_rows && s->timer==1) {
        bool ended=s->track_end_pending;
        if (!ended) {
            /* A jump-only cycle never reaches another pattern or returns
             * from the original PLAY. Reuse the bounded NASM/portable
             * resolver on a copy, before consuming a callback. A jump
             * resolving to a pattern still makes musical progress. After a
             * playable prefix, a reserved pattern number also marks this
             * explicit container boundary, not a guest STOP or RAM read.
             * The resolver reports other malformed reads separately. */
            Atari8MptChannel probe=s->channels[0];
            Atari8MptSpan track=s->module->tracks[0];
            uint8_t io[2]={s->next_position,0};
            Atari8MptResult resolved=sauti_mpt_order(&probe,track.data,track.size,
                s->module->track_length[0],s->module->padded_tracks,io);
            ended=resolved==ATARI8_MPT_LIMIT ||
                (s->calls && resolved==ATARI8_MPT_UNSUPPORTED);
        }
        if (ended) {
            s->playing=false; s->end_reason=ATARI8_MPT_ENDED_TRACK0;
            return ATARI8_MPT_EOF;
        }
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

/* Compare semantic fields, never padding or the monotonically growing call
 * counter. Retain all channel latches: equal order positions alone do not
 * imply equal future row events (tempo, spacing and inherited notes matter). */
static bool same_control(const Atari8MptSequence *a,const Atari8MptSequence *b)
{
    if(a->next_position!=b->next_position || a->row!=b->row || a->timer!=b->timer ||
       a->tempo!=b->tempo || a->playing!=b->playing ||
       a->track_end_pending!=b->track_end_pending)return false;
    for(unsigned ch=0;ch<4;++ch){
        const Atari8MptChannel *x=&a->channels[ch],*y=&b->channels[ch];
        if(x->pattern!=y->pattern || x->transpose!=y->transpose ||
           x->order_position!=y->order_position || x->instrument!=y->instrument ||
           x->note!=y->note || x->pitch!=y->pitch || x->attenuation!=y->attenuation ||
           x->spacing!=y->spacing || x->skip!=y->skip || x->offset!=y->offset ||
           x->instrument_selected!=y->instrument_selected)return false;
    }
    return true;
}
static Atari8MptResult control_advance(Atari8MptSequence *s)
{
    Atari8MptSequenceFrame frame;
    return atari8_mpt_sequence_step(s,&frame);
}
static bool finite_control(const Atari8MptSequence *s,Atari8MptControlCycle *result)
{
    if(s->playing || (s->end_reason!=ATARI8_MPT_ENDED_STOP &&
                     s->end_reason!=ATARI8_MPT_ENDED_TRACK0))return false;
    Atari8MptControlCycle found={0};
    found.end_calls=s->calls;found.end_reason=s->end_reason;
    *result=found;return true;
}
Atari8MptResult atari8_mpt_analyze_control(const Atari8Mpt *module,
    unsigned start,Atari8MptEndPolicy policy,uint64_t max_calls,Atari8MptControlCycle *result)
{
    if(!result || !max_calls || max_calls>1000000u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequence initial;
    Atari8MptResult r=atari8_mpt_sequence_open(&initial,module,start,UINT64_MAX);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sequence_set_end_policy(&initial,policy);
    if(r!=ATARI8_MPT_OK)return r;
    Atari8MptSequence anchor=initial,scan=initial;
    uint64_t power=1,period=0;
    bool found=false;
    /* Brent's cycle detection: one forward walk, no history table and no
     * probabilistic hashes. max_calls bounds every reachable cursor here. */
    for(uint64_t i=0;i<max_calls;++i){
        r=control_advance(&scan);
        if(r!=ATARI8_MPT_OK && r!=ATARI8_MPT_EOF)return r;
        if(finite_control(&scan,result))return ATARI8_MPT_OK;
        if(r!=ATARI8_MPT_OK)return r;
        ++period;
        if(same_control(&anchor,&scan)){found=true;break;}
        if(period==power){anchor=scan;power*=2u;period=0;}
    }
    if(!found){
        /* TRACK0 can end without a new PLAY exactly at the budget. A STOP
         * requiring an additional PLAY is outside the budget and rejected. */
        Atari8MptSequence probe=scan;
        r=control_advance(&probe);
        if(r==ATARI8_MPT_EOF && probe.calls==scan.calls && finite_control(&probe,result))
            return ATARI8_MPT_OK;
        return ATARI8_MPT_LIMIT;
    }
    Atari8MptSequence left=initial,right=initial;
    for(uint64_t i=0;i<period;++i){
        r=control_advance(&right);
        if(r!=ATARI8_MPT_OK)return r;
    }
    uint64_t intro=0;
    while(!same_control(&left,&right)){
        if(intro==max_calls)return ATARI8_MPT_LIMIT;
        r=control_advance(&left);if(r!=ATARI8_MPT_OK)return r;
        r=control_advance(&right);if(r!=ATARI8_MPT_OK)return r;
        ++intro;
    }
    Atari8MptControlCycle cycle={0};
    cycle.intro_calls=intro;cycle.loop_calls=period;
    *result=cycle;return ATARI8_MPT_OK;
}
Atari8MptResult atari8_mpt_song_pass(const Atari8Mpt *module,unsigned start,
    Atari8MptEndPolicy policy,unsigned passes,uint64_t max_calls,Atari8MptSongPass *result)
{
    if(!result || !passes || !max_calls || max_calls>1000000u)return ATARI8_MPT_BAD_FORMAT;
    Atari8MptSequence s;
    Atari8MptResult r=atari8_mpt_sequence_open(&s,module,start,UINT64_MAX);
    if(r!=ATARI8_MPT_OK)return r;
    r=atari8_mpt_sequence_set_end_policy(&s,policy);
    if(r!=ATARI8_MPT_OK)return r;
    uint64_t heard[256]={0}; /* call of the first load of each position; calls start at 1 */
    unsigned again=256;
    Atari8MptSongPass found={0};
    for(;;){
        Atari8MptSequenceFrame frame;
        r=atari8_mpt_sequence_step(&s,&frame);
        if(r==ATARI8_MPT_EOF || (r==ATARI8_MPT_OK && frame.stopped)){
            found.calls=s.calls;found.loop_calls=0;*result=found;return ATARI8_MPT_OK;
        }
        if(r!=ATARI8_MPT_OK){
            if(!s.calls || s.row<module->pattern_rows || s.timer!=1 || r==ATARI8_MPT_LIMIT)return r;
            found.calls=s.calls;found.loop_calls=0;found.cut=true;*result=found;return ATARI8_MPT_OK;
        }
        if(frame.pattern_started){
            unsigned at=frame.channels[0].order_position;
            if(again==256 && heard[at]){again=at;found.loop_calls=frame.call-heard[at];}
            else if(!heard[at])heard[at]=frame.call;
            if(at==again && !--passes){found.calls=frame.call-1;*result=found;return ATARI8_MPT_OK;}
        }
        if(s.calls>=max_calls)return ATARI8_MPT_LIMIT;
    }
}
