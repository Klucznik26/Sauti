/* Bounded libFuzzer target for the native RMT parser and voice scheduler. */
#include "../src/decoders/retro/atari8/atari8_rmt_player.h"
#include "../src/decoders/retro/atari8/atari8_rmt_cycle.h"
#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* A reported scheduler cycle must reproduce subsequent rows, not just
 * revisit a similar sequence position. Compare field-wise, avoiding C
 * struct padding and ignoring event fields that are not present. */
static int same_row(const Atari8RmtSongRow *a, const Atari8RmtSongRow *b)
{
    if (a->sequence_line!=b->sequence_line || a->pattern_row!=b->pattern_row ||
        a->channels!=b->channels || a->speed!=b->speed) return 0;
    for (unsigned i=0;i<a->channels;++i) {
        const Atari8RmtRow *x=&a->channel[i], *y=&b->channel[i];
        if (x->has_event!=y->has_event || x->has_speed!=y->has_speed ||
            x->ended!=y->ended || x->has_pending_note!=y->has_pending_note ||
            (x->has_pending_note && x->pending_note!=y->pending_note) ||
            (x->has_speed && x->speed!=y->speed)) return 0;
        if (x->has_event && (x->stale_event!=y->stale_event ||
            x->event.type!=y->event.type || x->event.note!=y->event.note ||
            x->event.instrument!=y->event.instrument || x->event.volume!=y->event.volume ||
            x->event.value!=y->event.value || x->event.size!=y->event.size)) return 0;
    }
    return 1;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    Atari8RmtInfo info;
    Atari8RmtSong song;
    Atari8RmtV2Inspection inspection;
    Atari8RmtTuning modern={0};
    modern.present=ATARI8_RMT_COMMAND7_AUDCTL|ATARI8_RMT_HOLD_LINKED_VOICE|
                   ATARI8_RMT_MUTE_LINKED_DAC|ATARI8_RMT_LINKED_FILTER_PRIORITY;
    if (size>131072u) return 0;
    if (atari8_rmt_v2_inspect(data,size,&inspection)==ATARI8_RMT_OK) {
        size_t offset=0;
        Atari8RmtV2Field field;
        for (unsigned i=0;i<128u;++i)
            if (atari8_rmt_v2_metadata_next(&inspection,&offset,&field)!=ATARI8_RMT_OK) break;
        offset=0;
        Atari8RmtV2Segment segment;
        for (unsigned i=0;i<128u;++i)
            if (atari8_rmt_v2_segment_next(&inspection,&offset,&segment)!=ATARI8_RMT_OK) break;
    }
    if (atari8_rmt_parse(data,size,&info)!=ATARI8_RMT_OK) return 0;
    Atari8RmtSubsongs subsongs;
    (void)atari8_rmt_subsongs(&info,&subsongs);
    for (size_t i=0;i<info.instrument_count;++i) {
        Atari8RmtInstrument instrument;
        Atari8RmtText name;
        (void)atari8_rmt_instrument_name(&info,i,&name);
        (void)atari8_rmt_instrument(&info,i,&instrument);
        if (atari8_rmt_instrument_playback(&info,i,&instrument)==ATARI8_RMT_OK && instrument.data) {
            Atari8RmtVoice voice;
            if (atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK) {
                Atari8RmtVoiceOutput output;
                for (unsigned n=0;n<16;++n)
                    if (atari8_rmt_voice_tick(&voice,15,&output)!=ATARI8_RMT_OK) break;
                if (atari8_rmt_voice_init_note(&voice,&instrument,24)==ATARI8_RMT_OK) {
                    voice.tuning=&modern;
                    for (unsigned n=0;n<16;++n)
                        if (atari8_rmt_voice_tick(&voice,15,&output)!=ATARI8_RMT_OK) break;
                }
            }
        }
    }
    for (size_t i=0;i<info.track_count;++i) {
        Atari8RmtTrack track;
        if (atari8_rmt_track(&info,i,&track)==ATARI8_RMT_OK && track.data) {
            Atari8RmtTrackCursor cursor;
            Atari8RmtRow row;
            atari8_rmt_track_cursor_init(&cursor,&track);
            for (unsigned n=0;n<32;++n)
                if (atari8_rmt_track_next_row(&cursor,&row)!=ATARI8_RMT_OK || row.ended) break;
        }
    }
    if (atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK) {
        Atari8RmtSongRow row;
        unsigned rows=info.track_length==256u ? 270u : 32u;
        for (unsigned n=0;n<rows;++n)
            if (atari8_rmt_song_next_row(&song,&row)!=ATARI8_RMT_OK) break;
    }
    Atari8RmtCycle cycle;
    if (atari8_rmt_analyze_cycle(&info,0,128,&cycle)==ATARI8_RMT_OK &&
        size && !(data[size-1u]&15u)) {
        Atari8RmtSong a,b;
        Atari8RmtSongRow x,y;
        if (atari8_rmt_song_init(&a,&info,0)!=ATARI8_RMT_OK) abort();
        for (uint64_t n=0;n<cycle.intro_rows;++n)
            if (atari8_rmt_song_next_row(&a,&x)!=ATARI8_RMT_OK) abort();
        b=a;
        for (uint64_t n=0;n<cycle.loop_rows;++n)
            if (atari8_rmt_song_next_row(&b,&y)!=ATARI8_RMT_OK) abort();
        for (unsigned n=0;n<256u;++n) {
            Atari8RmtResult ra=atari8_rmt_song_next_row(&a,&x);
            Atari8RmtResult rb=atari8_rmt_song_next_row(&b,&y);
            if (ra!=rb || (ra==ATARI8_RMT_OK && !same_row(&x,&y))) abort();
            if (ra!=ATARI8_RMT_OK) break;
        }
    }
    Atari8RmtPlayer player;
    if (atari8_rmt_player_open(&player,data,size,0,48000,false)==ATARI8_RMT_OK) {
        int16_t frame[2];
        if (size && (data[size-1u]&1u)) (void)atari8_rmt_player_set_tuning(&player,&modern);
        for (unsigned n=0;n<8;++n)
            if (atari8_rmt_player_next(&player,frame)!=ATARI8_RMT_OK) break;
    }
    /* Exercise owned input and deterministic seeking as well as the borrowed
     * parser/player. Limit this expensive path to a fraction of valid files. */
    if (size && !(data[size-1u]&7u)) {
        Atari8RmtStream *stream=NULL;
        if (atari8_rmt_stream_open(&stream,data,size,0,8000,false)==ATARI8_RMT_OK) {
            int16_t original[16][2], replayed[16][2];
            size_t got=0, again=0;
            Atari8RmtResult r=atari8_rmt_stream_read(stream,original,16,&got);
            if (r==ATARI8_RMT_OK && got==16u) {
                if (atari8_rmt_stream_seek(stream,0)!=ATARI8_RMT_OK ||
                    atari8_rmt_stream_read(stream,replayed,16,&again)!=ATARI8_RMT_OK ||
                    again!=got || memcmp(original,replayed,sizeof(original))) abort();
                if (atari8_rmt_stream_seek(stream,5)!=ATARI8_RMT_OK ||
                    atari8_rmt_stream_read(stream,replayed,11,&again)!=ATARI8_RMT_OK ||
                    again!=11u || memcmp(original+5,replayed,11u*sizeof(*original))) abort();
            }
            atari8_rmt_stream_close(stream);
        }
    }
    return 0;
}
