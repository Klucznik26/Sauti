#include "atari8_rmt_cycle.h"

/* Resolve only sequence jumps; pattern contents are still interpreted by
 * the ordinary row scheduler. This canonicalizes the state before a jump. */
static Atari8RmtResult canonical_line(const Atari8RmtSong *song, size_t *line)
{
    size_t current=song->sequence_line;
    for (unsigned i=0;i<256u;++i) {
        Atari8RmtSequenceLine entry;
        Atari8RmtResult r=atari8_rmt_sequence_line(&song->info,current,&entry);
        if (r!=ATARI8_RMT_OK) return r;
        if (!entry.is_jump) { *line=current; return ATARI8_RMT_OK; }
        current=entry.target_line;
    }
    return ATARI8_RMT_BAD_FORMAT;
}

static Atari8RmtResult same_state(const Atari8RmtSong *a, const Atari8RmtSong *b, bool *same)
{
    *same=false;
    if (a->speed!=b->speed || a->need_pattern!=b->need_pattern) return ATARI8_RMT_OK;
    if (a->need_pattern) {
        size_t left,right;
        Atari8RmtResult r=canonical_line(a,&left);
        if (r!=ATARI8_RMT_OK) return r;
        r=canonical_line(b,&right);
        if (r!=ATARI8_RMT_OK) return r;
        if (left!=right) return ATARI8_RMT_OK;
        if (a->info.track_length==256u) {
            Atari8RmtSequenceLine line;
            r=atari8_rmt_sequence_line(&a->info,left,&line);
            if (r!=ATARI8_RMT_OK) return r;
            for (unsigned ch=0;ch<a->info.channels;++ch) {
                const Atari8RmtTrackCursor *x=&a->channel[ch], *y=&b->channel[ch];
                if (line.tracks[ch]!=0xffu) continue;
                if (x->track.data!=y->track.data ||
                    (x->track.data && (x->track.size!=y->track.size || x->offset!=y->offset)))
                    return ATARI8_RMT_OK;
            }
        }
        *same=true;
        return ATARI8_RMT_OK;
    }
    if (a->sequence_line!=b->sequence_line || a->pattern_row!=b->pattern_row)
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
