#include "atari8_rmt_cycle.h"

static Atari8RmtResult same_state(const Atari8RmtSong *a, const Atari8RmtSong *b, bool *same)
{
    *same=false;
    if (a->speed!=b->speed || a->need_pattern!=b->need_pattern) return ATARI8_RMT_OK;
    if (a->need_pattern) {
        Atari8RmtSong left=*a,right=*b;
        Atari8RmtResult r=atari8_rmt_song_prepare(&left);
        if (r!=ATARI8_RMT_OK) return r;
        r=atari8_rmt_song_prepare(&right);
        if (r!=ATARI8_RMT_OK) return r;
        if (left.sequence_offset!=right.sequence_offset) return ATARI8_RMT_OK;
        if (a->info.track_length==256u) {
            for (unsigned ch=0;ch<a->info.channels;++ch) {
                const Atari8RmtTrackCursor *x=&left.channel[ch], *y=&right.channel[ch];
                if (x->track.data!=y->track.data ||
                    (x->track.data && x->offset!=y->offset))
                    return ATARI8_RMT_OK;
            }
        }
        *same=true;
        return ATARI8_RMT_OK;
    }
    if (a->sequence_offset!=b->sequence_offset || a->pattern_row!=b->pattern_row)
        return ATARI8_RMT_OK;
    for (unsigned i=0;i<a->info.channels;++i) {
        const Atari8RmtTrackCursor *x=&a->channel[i], *y=&b->channel[i];
        if (x->track.data!=y->track.data || x->track.size!=y->track.size ||
            x->offset!=y->offset || x->pause_remaining!=y->pause_remaining ||
            x->ended!=y->ended || x->stale!=y->stale) return ATARI8_RMT_OK;
    }
    *same=true;
    return ATARI8_RMT_OK;
}

static Atari8RmtResult advance(Atari8RmtSong *song, uint64_t *ticks)
{
    Atari8RmtSongRow row;
    Atari8RmtResult r=atari8_rmt_song_next_row(song,&row);
    if (r==ATARI8_RMT_OK && ticks)
        *ticks+=(uint64_t)(row.speed ? row.speed : 256u)*song->info.engine_speed;
    return r;
}

Atari8RmtResult atari8_rmt_analyze_cycle(const Atari8RmtInfo *info,
    size_t start_line, uint64_t max_rows, Atari8RmtCycle *result)
{
    Atari8RmtSong initial,slow,fast;
    Atari8RmtCycle cycle={0};
    Atari8RmtResult r;
    bool same=false;
    if (!info || !result || !max_rows || max_rows>1000000u) return ATARI8_RMT_BAD_FORMAT;
    if (info->engine_speed<1u || info->engine_speed>4u) return ATARI8_RMT_UNSUPPORTED;
    r=atari8_rmt_song_init(&initial,info,start_line);
    if (r!=ATARI8_RMT_OK) return r;
    slow=fast=initial;
    for (uint64_t i=0;i<max_rows;++i) {
        if ((r=advance(&slow,NULL))!=ATARI8_RMT_OK ||
            (r=advance(&fast,NULL))!=ATARI8_RMT_OK ||
            (r=advance(&fast,NULL))!=ATARI8_RMT_OK ||
            (r=same_state(&slow,&fast,&same))!=ATARI8_RMT_OK) return r;
        if (same) break;
    }
    if (!same) return ATARI8_RMT_LIMIT;
    slow=initial;
    for (;;) {
        r=same_state(&slow,&fast,&same);
        if (r!=ATARI8_RMT_OK) return r;
        if (same) break;
        if (cycle.intro_rows==max_rows) return ATARI8_RMT_LIMIT;
        if ((r=advance(&slow,&cycle.intro_ticks))!=ATARI8_RMT_OK ||
            (r=advance(&fast,NULL))!=ATARI8_RMT_OK) return r;
        ++cycle.intro_rows;
    }
    fast=slow;
    do {
        if (cycle.loop_rows==max_rows) return ATARI8_RMT_LIMIT;
        if ((r=advance(&fast,&cycle.loop_ticks))!=ATARI8_RMT_OK) return r;
        ++cycle.loop_rows;
        r=same_state(&slow,&fast,&same);
        if (r!=ATARI8_RMT_OK) return r;
    } while (!same);
    *result=cycle;
    return ATARI8_RMT_OK;
}
