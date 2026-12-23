#include "../src/decoders/retro/atari8/atari8_rmt.h"
#include "rmt_v2_song_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void word(uint8_t *p, unsigned value)
{
    p[0]=(uint8_t)value;
    p[1]=(uint8_t)(value>>8);
}

static size_t module(uint8_t *p, bool stereo, bool names)
{
    enum { start=0x4000, instruments=0x4010, tracks_lo=0x4014,
           tracks_hi=0x4017, sequence=0x4020, end=0x4027 };
    size_t n=6u+(end-start+1u);
    memset(p,0,n+32u);
    word(p,0xffff); word(p+2,start); word(p+4,end);
    memcpy(p+6,stereo ? "RMT8" : "RMT4",4);
    p[10]=0; p[11]=6; p[12]=1; p[13]=1;
    word(p+14,instruments); word(p+16,tracks_lo); word(p+18,tracks_hi);
    word(p+20,sequence);
    if (names) {
        word(p+n,end+1); word(p+n+2,end+5);
        memcpy(p+n+4,"Song",5); n+=9u;
    }
    return n;
}

static void test_legacy_instrument(void)
{
    uint8_t bytes[192]={0}, *m=bytes+6, *old=m+0x1a, value;
    Atari8RmtInfo info; Atari8RmtInstrument instrument;
    Atari8RmtEnvelopeCursor cursor; Atari8RmtEnvelopeStep step;
    word(bytes,0xffff); word(bytes+2,0x4000); word(bytes+4,0x4097);
    memcpy(m,"RMT4",4); m[4]=1; m[5]=m[6]=1;
    word(m+8,0x4010); word(m+10,0x4014); word(m+12,0x4017); word(m+14,0x4090);
    word(m+0x10,0x401a);
    for (unsigned i=0;i<8;++i) old[i]=(uint8_t)(i+1u);
    old[8]=0xff; old[9]=(uint8_t)((15u<<3)|4u); old[10]=0x82;
    old[11]=9; old[12]=0xa3; old[13]=4; old[14]=7; old[15]=5;
    for (unsigned i=0;i<32;++i) { old[16+3u*i]=(uint8_t)i; old[17+3u*i]=0x1a; old[18+3u*i]=(uint8_t)(255u-i); }
    CHECK(atari8_rmt_parse(bytes,6u+0x98u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&info,0,&instrument)==ATARI8_RMT_OK && instrument.legacy_v0);
    CHECK(instrument.table_end==19 && instrument.table_loop==16 && instrument.envelope_end==113 && instrument.envelope_loop==65);
    CHECK(instrument.audctl==0x81 && instrument.volume_minimum==0xa0 && instrument.vibrato==3);
    CHECK(atari8_rmt_instrument_byte(&instrument,19,&value) && value==8);
    CHECK(atari8_rmt_envelope_init(&cursor,&instrument)==ATARI8_RMT_OK);
    for (unsigned i=0;i<32;++i) {
        CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK);
        CHECK(step.volume_left==(i&15u) && step.command==1 && step.distortion==10 && step.parameter==255u-i);
    }
    CHECK(cursor.looped && cursor.offset==65);
    instrument.size=20;
    CHECK(atari8_rmt_envelope_init(&cursor,&instrument)==ATARI8_RMT_BAD_FORMAT);
}

static void external_file(const char *path)
{
    FILE *f=fopen(path,"rb");
    uint8_t *data;
    long n;
    Atari8RmtInfo info;
    CHECK(f && fseek(f,0,SEEK_END)==0 && (n=ftell(f))>0 && n<=131072);
    CHECK(fseek(f,0,SEEK_SET)==0);
    data=malloc((size_t)n);
    CHECK(data && fread(data,1,(size_t)n,f)==(size_t)n);
    CHECK(fclose(f)==0);
    CHECK(atari8_rmt_parse(data,(size_t)n,&info)==ATARI8_RMT_OK);
    size_t events=0, present=0, instruments=0, cursor_rows=0;
    for (size_t k=0;k<info.instrument_count;++k) {
        Atari8RmtInstrument instrument;
        CHECK(atari8_rmt_instrument(&info,k,&instrument)==ATARI8_RMT_OK);
        if (instrument.data) {
            Atari8RmtText instrument_name;
            Atari8RmtEnvelopeCursor cursor;
            Atari8RmtEnvelopeStep step;
            CHECK(atari8_rmt_instrument_name(&info,k,&instrument_name)==ATARI8_RMT_OK);
            CHECK(atari8_rmt_envelope_init(&cursor,&instrument)==ATARI8_RMT_OK);
            for (unsigned j=0;j<64;++j)
                CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK);
            ++instruments;
        }
    }
    for (size_t k=0;k<info.track_count;++k) {
        Atari8RmtTrack track;
        size_t pos=0, rows=0;
        CHECK(atari8_rmt_track(&info,k,&track)==ATARI8_RMT_OK);
        if (!track.data) continue;
        ++present;
        while (pos<track.size && rows<info.track_length) {
            Atari8RmtEvent event;
            CHECK(atari8_rmt_event(&track,&pos,&event)==ATARI8_RMT_OK);
            ++events;
            if (event.type==ATARI8_RMT_TRACK_END || event.type==ATARI8_RMT_JUMP)
                break;
            if (event.type==ATARI8_RMT_PAUSE) rows+=event.value;
            else if (event.type!=ATARI8_RMT_SPEED) ++rows;
        }
        Atari8RmtTrackCursor cursor;
        atari8_rmt_track_cursor_init(&cursor,&track);
        for (size_t row=0;row<info.track_length;++row) {
            Atari8RmtRow decoded;
            CHECK(atari8_rmt_track_next_row(&cursor,&decoded)==ATARI8_RMT_OK);
            if (decoded.ended) break;
            ++cursor_rows;
        }
    }
    size_t lines=0, jumps=0;
    while (lines*info.channels<info.sequence_size) {
        Atari8RmtSequenceLine line;
        CHECK(atari8_rmt_sequence_line(&info,lines,&line)==ATARI8_RMT_OK);
        jumps+=line.is_jump;
        ++lines;
    }
    Atari8RmtSubsongs subsongs;
    Atari8RmtResult subsong_status=atari8_rmt_subsongs(&info,&subsongs);
    printf("PASS: %s (%u channels, %zu instruments, %zu tracks, %zu events, %zu rows, %zu lines, %zu jumps, inferred subsongs ",
           path,info.channels,instruments,present,events,cursor_rows,lines,jumps);
    if (subsong_status==ATARI8_RMT_OK) {
        printf("%zu:",subsongs.count);
        for (size_t i=0;i<subsongs.count;++i) printf(" %u",subsongs.start_lines[i]);
        puts(")");
    } else printf("unavailable, status %d)\n",(int)subsong_status);
    free(data);
}

static void test_instrument_names(void)
{
    uint8_t p[128];
    Atari8RmtInfo info;
    Atari8RmtText text, before={(const uint8_t *)"unchanged",9};
    module(p,false,false);
    word(p+4,0x402f); word(p+20,0x4028);
    word(p+6+0x10,0); word(p+6+0x12,0x401a); /* sparse: only instrument 1 */
    size_t end=6+0x30;
    word(p+end,0x4030); word(p+end+2,0x4039);
    memcpy(p+end+4,"Song\0Bass\0",10);
    CHECK(atari8_rmt_parse(p,end+14,&info)==ATARI8_RMT_OK && info.names_size==10);
    CHECK(atari8_rmt_instrument_name(&info,0,&text)==ATARI8_RMT_OK && !text.data);
    CHECK(atari8_rmt_instrument_name(&info,1,&text)==ATARI8_RMT_OK && text.size==4 && !memcmp(text.data,"Bass",4));
    text=before;
    CHECK(atari8_rmt_instrument_name(&info,2,&text)==ATARI8_RMT_BAD_FORMAT &&
          text.data==before.data && text.size==before.size);
    word(p+end+2,0x4038); /* names segment ends inside Bass */
    CHECK(atari8_rmt_parse(p,end+13,&info)==ATARI8_RMT_OK);
    text=before;
    CHECK(atari8_rmt_instrument_name(&info,1,&text)==ATARI8_RMT_BAD_FORMAT &&
          text.data==before.data && text.size==before.size);
    word(p+end+2,0x4034); /* title only: names unavailable */
    CHECK(atari8_rmt_parse(p,end+9,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument_name(&info,1,&text)==ATARI8_RMT_OK && !text.data);
    word(p+6+0x10,0xffff); /* invalid unused instrument still has a name */
    word(p+end+2,0x403d);
    memcpy(p+end+4,"Song\0Bad\0Bass\0",14);
    CHECK(atari8_rmt_parse(p,end+18,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument_name(&info,0,&text)==ATARI8_RMT_OK && text.size==3 && !memcmp(text.data,"Bad",3));
    CHECK(atari8_rmt_instrument_name(&info,1,&text)==ATARI8_RMT_OK && text.size==4 && !memcmp(text.data,"Bass",4));
    { Atari8RmtInstrument ins; Atari8RmtInfo bad=info;
      CHECK(atari8_rmt_instrument_playback(&info,0,&ins)==ATARI8_RMT_BAD_FORMAT);
      bad.segment_size=0x13; text=before;
      CHECK(atari8_rmt_instrument_name(&bad,1,&text)==ATARI8_RMT_BAD_FORMAT &&
            text.data==before.data && text.size==before.size); }
}

static void test_high_track_table(void)
{
    uint8_t p[6u+0x237u]={0}, *m=p+6;
    Atari8RmtInfo info; Atari8RmtTrack track; Atari8RmtSong song;
    Atari8RmtSongRow row; Atari8RmtSequenceLine line;
    word(p,0xffff); word(p+2,0x4000); word(p+4,0x422e);
    memcpy(m,"RMT4",4); m[4]=1; m[5]=4; m[6]=m[7]=1;
    word(m+8,0x4010); word(m+10,0x4012);
    word(m+12,0x4111); word(m+14,0x4227);
    word(m+0x10,0x4210);
    m[0x12+253]=0x23; m[0x111+253]=0x42;
    m[0x223]=0xc0; m[0x224]=3; m[0x225]=0x3e; m[0x226]=63;
    m[0x227]=0xff; m[0x228]=253; m[0x229]=m[0x22a]=0xff;
    m[0x22b]=0xfe; word(m+0x22d,0x4227);
    CHECK(atari8_rmt_parse(p,6u+0x22fu,&info)==ATARI8_RMT_OK && info.track_count==255);
    CHECK(atari8_rmt_track(&info,253,&track)==ATARI8_RMT_OK && track.data==m+0x223);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK &&
          atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[1].has_event && row.channel[1].event.type==ATARI8_RMT_NOTE);
    m[0x228]=0xfe; /* reserved sequence byte is not replayed as track 254 */
    CHECK(atari8_rmt_sequence_line(&info,0,&line)==ATARI8_RMT_BAD_FORMAT);
    word(m+12,0x4112); /* permit a full 256-entry address table */
    CHECK(atari8_rmt_parse(p,6u+0x22fu,&info)==ATARI8_RMT_OK && info.track_count==256);
    /* A jump in channel 1 loads channel 0 before entering the destination.
     * An empty destination retains that cursor and resumes it on row 255. */
    word(m+12,0x4111); word(p+4,0x4236); m[4]=0;
    m[0x227]=253; m[0x228]=0xfe; word(m+0x229,0x422f);
    memset(m+0x22b,0xff,8); m[0x233]=0xfe; word(m+0x235,0x422f);
    CHECK(atari8_rmt_parse(p,sizeof(p),&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK &&
          atari8_rmt_song_prepare(&song)==ATARI8_RMT_OK &&
          song.sequence_line==2 && song.channel[0].stale && song.channel[0].track.data==m+0x223);
    for (unsigned i=0;i<256u;++i)
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              (i!=255u || (row.channel[0].has_event && row.channel[0].stale_event)));
}

static void test_full_track_table(void)
{
    uint8_t p[6u+0x231u]={0}, *m=p+6;
    Atari8RmtInfo info; Atari8RmtTrack track; Atari8RmtSong song;
    Atari8RmtInstrument decoded;
    Atari8RmtSongRow row; Atari8RmtSubsongs subsongs;
    word(p,0xffff); word(p+2,0x4000); word(p+4,0x4230);
    memcpy(m,"RMT4",4); m[4]=1; m[5]=4; m[6]=m[7]=1;
    word(m+8,0x4010); word(m+10,0x4012);
    word(m+12,0x4112); word(m+14,0x4229);
    word(m+0x10,0x4212);
    m[0x12+253]=m[0x12+255]=0x25;
    m[0x112+253]=m[0x112+255]=0x42;
    { static const uint8_t instrument[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      static const uint8_t track_data[]={0xc0,3,0x3e,63};
      static const uint8_t sequence[]={255,253,255,255,254,0,0x29,0x42};
      memcpy(m+0x212,instrument,sizeof(instrument));
      memcpy(m+0x225,track_data,sizeof(track_data));
      memcpy(m+0x229,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,sizeof(p),&info)==ATARI8_RMT_OK && info.track_count==256);
    CHECK(atari8_rmt_track(&info,255,&track)==ATARI8_RMT_OK && track.address==0x4225 && track.size==4);
    CHECK(atari8_rmt_instrument(&info,0,&decoded)==ATARI8_RMT_OK && decoded.address==0x4212 && decoded.size==19);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK &&
          atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[1].has_event && row.channel[1].event.note==0);
    CHECK(atari8_rmt_subsongs(&info,&subsongs)==ATARI8_RMT_OK && subsongs.count==1);
    m[7]=2;
    CHECK(atari8_rmt_parse(p,sizeof(p),&info)==ATARI8_RMT_OK && info.track_count==256);
    CHECK(atari8_rmt_instrument(&info,0,&decoded)==ATARI8_RMT_OK && decoded.address==0x4212);
    CHECK(atari8_rmt_subsongs(&info,&subsongs)==ATARI8_RMT_OK && subsongs.count==1);
    word(m+12,0x4113); /* more than 256 table slots */
    CHECK(atari8_rmt_parse(p,sizeof(p),&info)==ATARI8_RMT_BAD_FORMAT);
}

static void test_sequence_address_bounds(void)
{
    uint8_t p[128];
    Atari8RmtInfo info, before;
    size_t n=module(p,false,false);
    for (unsigned version=1;version<=2;++version) {
        p[13]=(uint8_t)version;
        word(p+20,0x4027); /* Last byte remains inside the segment. */
        CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK && info.sequence_size==1);
        word(p+20,0x4028); /* One past the final loaded byte. */
        memset(&before,0x5a,sizeof(before)); info=before;
        CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_BAD_FORMAT &&
              !memcmp(&info,&before,sizeof(info)));
    }
}

static void test_empty_track_resume(void)
{
    uint8_t data[128]={0}, *m=data+6;
    Atari8RmtInfo info; Atari8RmtSong song; Atari8RmtSongRow row;
    word(data,0xffff); word(data+2,0x4000); word(data+4,0x4030);
    memcpy(m,"RMT4",4); m[4]=0; m[5]=1; m[6]=m[7]=1;
    word(m+8,0x4010); word(m+10,0x4010); word(m+12,0x4013); word(m+14,0x4025);
    m[0x10]=0x16; m[0x11]=0x1e; m[0x12]=0x21;
    m[0x13]=m[0x14]=m[0x15]=0x40;
    { static const uint8_t tracks[]={0xd8,3,0xde,3,0xe4,3,0x3e,255,
                                     0xd0,3,0xff, 0xd2,3,0x3e,255};
      memcpy(m+0x16,tracks,sizeof(tracks)); }
    { static const uint8_t sequence[]={0,1,1,0, 255,2,2,2, 0xfe,1,0x29,0x40};
      memcpy(m+0x25,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(data,6u+0x31u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.channel[0].event.note==24);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.sequence_line==1 &&
          row.channel[0].has_pending_note && row.channel[0].pending_note==30);
    for (unsigned i=1;i<255;++i) {
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && !row.channel[0].has_event);
    }
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.pattern_row==255 &&
          row.channel[0].has_event && row.channel[0].event.type==ATARI8_RMT_NOTE &&
          row.channel[0].event.note==36 && row.channel[0].stale_event);
    /* An initially empty channel uses the standalone player's zero-filled
     * first two memory bytes after its 255-row countdown expires. */
    m[0x25]=255; m[0x26]=m[0x27]=m[0x28]=2;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    for (unsigned i=0;i<255u;++i)
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              !row.channel[0].has_event);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.pattern_row==255 && row.channel[0].has_event &&
          row.channel[0].stale_event && row.channel[0].event.type==ATARI8_RMT_NOTE &&
          row.channel[0].event.note==0 && row.channel[0].event.instrument==0 &&
          row.channel[0].event.volume==0);
    /* At load address 1, the second zero-page byte is the module's R. */
    word(data+2,1); word(data+4,0x31);
    word(m+8,0x11); word(m+10,0x11); word(m+12,0x14); word(m+14,0x26);
    m[0x10]=0x17; m[0x11]=0x1f; m[0x12]=0x22;
    m[0x13]=m[0x14]=m[0x15]=0;
    m[0x2f]=0x2a; m[0x30]=0;
    CHECK(atari8_rmt_parse(data,6u+0x31u,&info)==ATARI8_RMT_OK &&
          atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    for (unsigned i=0;i<255u;++i)
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[0].has_event && row.channel[0].stale_event &&
          row.channel[0].event.note==0 && row.channel[0].event.instrument==20 &&
          row.channel[0].event.volume==8);
    /* A numbered null pointer uses the same known address-zero bytes
     * immediately, unlike the delayed $FF channel above. */
    m[0x10]=0; m[0x25]=0;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK &&
          atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[0].has_event && !row.channel[0].stale_event &&
          row.channel[0].event.note==0 && row.channel[0].event.instrument==20 &&
          row.channel[0].event.volume==8);
    { Atari8RmtTrackCursor stale={0}; Atari8RmtRow empty;
      stale.track.data=m+0x16; stale.track.size=8; stale.offset=8; stale.stale=true;
      CHECK(atari8_rmt_track_next_row(&stale,&empty)==ATARI8_RMT_OK &&
            !empty.has_event && !empty.ended && !stale.track.data); }
    { uint8_t bytes[256]={0}; Atari8RmtTrackCursor stale={0}; Atari8RmtRow wrapped;
      stale.track.data=bytes; stale.track.size=sizeof(bytes); stale.offset=255; stale.stale=true;
      bytes[255]=0xc5; bytes[0]=3;
      CHECK(atari8_rmt_track_next_row(&stale,&wrapped)==ATARI8_RMT_OK &&
            wrapped.has_event && wrapped.event.note==5 && wrapped.event.volume==15 && stale.offset==1);
      stale.stale=false; stale.offset=255;
      CHECK(atari8_rmt_track_next_row(&stale,&wrapped)==ATARI8_RMT_OK &&
            wrapped.has_event && wrapped.event.note==5 && stale.offset==1);
      stale.offset=254; bytes[254]=0xc7; bytes[255]=3;
      CHECK(atari8_rmt_track_next_row(&stale,&wrapped)==ATARI8_RMT_OK &&
            wrapped.has_event && wrapped.event.note==7 && stale.offset==0);
      stale.stale=true;
      stale.offset=255; bytes[255]=0xbf; bytes[0]=2; bytes[2]=0xc6; bytes[3]=3;
      CHECK(atari8_rmt_track_next_row(&stale,&wrapped)==ATARI8_RMT_OK &&
            wrapped.has_event && wrapped.event.note==6 && stale.offset==4);
      stale.stale=false; stale.offset=255;
      CHECK(atari8_rmt_track_next_row(&stale,&wrapped)==ATARI8_RMT_OK &&
            wrapped.has_event && wrapped.event.note==6 && stale.offset==4);
      stale.stale=true;
      stale.offset=0; bytes[0]=0xbf; bytes[1]=0;
      CHECK(atari8_rmt_track_next_row(&stale,&wrapped)==ATARI8_RMT_OK &&
            !wrapped.has_event && !wrapped.ended && !stale.track.data); }
}

static void test_subsongs(void)
{
    uint8_t p[128]; Atari8RmtInfo info; Atari8RmtSubsongs songs, before;
    size_t n=module(p,false,false); uint8_t *m=p+6;
    (void)n;
    word(p+4,0x402f);
    { static const uint8_t sequence[]={0,255,255,255, 0xfe,99,0x20,0x40,
                                        1,255,255,255, 0xfe,0,0x28,0x40};
      memcpy(m+0x20,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,6u+0x30u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
          songs.start_lines[0]==0 && songs.start_lines[1]==2);
    {
        size_t line=999;
        CHECK(atari8_rmt_subsong_at(&info,0,&line)==ATARI8_RMT_OK && line==0);
        CHECK(atari8_rmt_subsong_at(&info,1,&line)==ATARI8_RMT_OK && line==2);
        line=999;
        CHECK(atari8_rmt_subsong_at(&info,2,&line)==ATARI8_RMT_EOF && line==999);
        CHECK(atari8_rmt_subsong_at(&info,256,&line)==ATARI8_RMT_BAD_FORMAT && line==999);
        CHECK(atari8_rmt_subsong_at(&info,0,NULL)==ATARI8_RMT_BAD_FORMAT);
        /* An unrelated malformed third entry must not hide earlier songs. */
        m[0x30]=3; m[0x31]=m[0x32]=m[0x33]=255; word(p+4,0x4033);
        CHECK(atari8_rmt_parse(p,6u+0x34u,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_BAD_FORMAT);
        CHECK(atari8_rmt_subsong_at(&info,1,&line)==ATARI8_RMT_OK && line==2);
        line=999;
        CHECK(atari8_rmt_subsong_at(&info,2,&line)==ATARI8_RMT_BAD_FORMAT && line==999);
        word(p+4,0x402f);
        CHECK(atari8_rmt_parse(p,6u+0x30u,&info)==ATARI8_RMT_OK);
    }
    /* A later line joining an earlier song is still a separate entry. */
    m[0x2e]=0x20;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 && songs.start_lines[1]==2);
    m[0x2e]=0x21;
    memset(&before,0x5a,sizeof(before)); songs=before;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_BAD_FORMAT && !memcmp(&songs,&before,sizeof(songs)));
    /* A jump into a line that overlaps another aligned entry stays in the
     * first song; the following disjoint line is a separate entry. */
    n=module(p,false,false); (void)n; m=p+6; word(p+4,0x402c);
    { static const uint8_t sequence[]={0xfe,0,0x25,0x40,0xff,
          0,0xff,0xff,0xff,0xfe,0,0x25,0x40};
      memcpy(m+0x20,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,6u+0x2du,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 && songs.start_lines[0]==0);
    /* A second song begins at the next disjoint aligned entry. */
    word(p+4,0x4037); memset(m+0x2d,0xff,3);
    { static const uint8_t second[]={1,0xff,0xff,0xff,0xfe,4,0x30,0x40};
      memcpy(m+0x30,second,sizeof(second)); }
    CHECK(atari8_rmt_parse(p,6u+0x38u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
          songs.start_lines[0]==0 && songs.start_lines[1]==4);
    n=module(p,true,false); (void)n; m=p+6;
    word(p+4,0x402b);
    memset(m+0x20,255,8); m[0x20]=0;
    m[0x28]=0xfe; m[0x29]=0; word(m+0x2a,0x4020);
    CHECK(atari8_rmt_parse(p,6u+0x2cu,&info)==ATARI8_RMT_OK &&
          atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1);
    /* A real segment may end with padding shorter than a sequence entry.
     * Complete patterns and the short stereo jump remain discoverable. */
    for (unsigned extra=1;extra<=7;++extra) {
        memset(m+0x2c,0xff,extra); word(p+4,0x402b+extra);
        CHECK(atari8_rmt_parse(p,6u+0x2cu+extra,&info)==ATARI8_RMT_OK &&
              atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1);
    }
    n=module(p,false,false); (void)n; m=p+6;
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x20,0x40};
      memcpy(m+0x20,sequence,sizeof(sequence)); }
    for (unsigned extra=1;extra<=3;++extra) {
        memset(m+0x28,0xff,extra); word(p+4,0x4027+extra);
        CHECK(atari8_rmt_parse(p,6u+0x28u+extra,&info)==ATARI8_RMT_OK &&
              atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1);
    }
    n=module(p,false,false); (void)n; m=p+6;
    word(p+4,0x4042); word(m+0x10,0x4030);
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x20,0x40,
                                       1,255,255,255,0xfe,2,0x28,0x40};
      static const uint8_t ins[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      memcpy(m+0x20,sequence,sizeof(sequence)); memcpy(m+0x30,ins,sizeof(ins)); }
    CHECK(atari8_rmt_parse(p,6u+0x43u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
          songs.start_lines[0]==0 && songs.start_lines[1]==2);
    /* A track after the sequence gives the same inference boundary. */
    word(m+0x10,0); m[0x14]=0x30; m[0x17]=0x40;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 && songs.start_lines[1]==2);
    /* A jump crosses the heuristic boundary, then returns to another
     * candidate line. That line is reachable, not a second subsong. */
    n=module(p,false,false); (void)n; m=p+6;
    word(p+4,0x402b); m[0x14]=0x28; m[0x17]=0x40;
    { static const uint8_t sequence[]={0xfe,0,0x28,0x40,
                                       0xfe,0,0x20,0x40,
                                       0xfe,1,0x24,0x40};
      memcpy(m+0x20,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,6u+0x2cu,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 && songs.start_lines[0]==0);
    /* A track can begin inside the first stereo sequence line. The line
     * remains a valid entry despite the unaligned heuristic boundary. */
    n=module(p,true,false); (void)n; m=p+6; word(p+4,0x402b);
    m[0x14]=0x21; m[0x17]=0x40;
    { static const uint8_t sequence[]={0,1,0,1,0,1,0,1,0xfe,0,0x20,0x40};
      memcpy(m+0x20,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,6u+0x2cu,&info)==ATARI8_RMT_OK);
    for (unsigned offset=1;offset<8;++offset) {
        m[0x14]=(uint8_t)(0x20u+offset);
        CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 && songs.start_lines[0]==0);
    }
    /* A genuinely truncated segment still fails, leaving the output alone. */
    info.sequence_size=3; memset(&before,0x5a,sizeof(before)); songs=before;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_BAD_FORMAT && !memcmp(&songs,&before,sizeof(songs)));
}

static void test_extended_subsongs(void)
{
    uint8_t p[8192],*m=p+6; Atari8RmtInfo info; Atari8RmtSubsongs songs;
    for (unsigned channels=4;channels<=8;channels+=4) {
        (void)module(p,channels==8,false); m[4]=1; m[5]=1;
        m[0x14]=m[0x15]=0x1a; m[0x17]=m[0x18]=0x40;
        m[0x1a]=0xc0; m[0x1b]=3; m[0x1c]=0xff;
        /* The first song skips entry 255 but reaches patterns past the
         * 8-bit entry window. Entry 255 joins that later tail. */
        for (unsigned line=0;line<258;++line) {
            uint8_t *entry=m+0x20+line*channels;
            memset(entry,255,channels); entry[0]=line==255 ? 1 : 0;
            if (line==254 || line==257) {
                entry[0]=254; entry[1]=0;
                word(entry+2,0x4020+(line==254 ? 256u*channels : 0));
            }
        }
        size_t size=6+0x20+258*channels;
        word(p+4,0x4000+(unsigned)size-7);
        CHECK(atari8_rmt_parse(p,size,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 && songs.start_lines[0]==0 && songs.start_lines[1]==255);
        size_t start=999;
        CHECK(atari8_rmt_subsong_at(&info,1,&start)==ATARI8_RMT_OK && start==255);
        start=999;
        CHECK(atari8_rmt_subsong_at(&info,2,&start)==ATARI8_RMT_EOF && start==999);
        CHECK(atari8_rmt_default_line(&info)==0);
        if (channels==8) {
            size-=4; word(p+4,0x4000+(unsigned)size-7);
            CHECK(atari8_rmt_parse(p,size,&info)==ATARI8_RMT_OK);
            CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 && songs.start_lines[1]==255);
        }
        /* All 256 addressable entry indices may independently jump to
         * patterns outside the entry window. Never expose a 257th index. */
        for (unsigned line=0;line<768;++line) memset(m+0x20+line*channels,255,channels);
        for (unsigned index=0;index<256;++index) {
            unsigned target=256+index*2;
            uint8_t *entry=m+0x20+index*channels,*pattern=m+0x20+target*channels;
            entry[0]=254; entry[1]=0; word(entry+2,0x4020+target*channels);
            pattern[0]=0;
            pattern+=channels; pattern[0]=254; pattern[1]=0; word(pattern+2,0x4020+target*channels);
        }
        size=6+0x20+768*channels; word(p+4,0x4000+(unsigned)size-7);
        CHECK(atari8_rmt_parse(p,size,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==256);
        for (unsigned index=0;index<256;++index) CHECK(songs.start_lines[index]==index);
        CHECK(atari8_rmt_subsong_at(&info,255,&start)==ATARI8_RMT_OK && start==255);
        start=999;
        CHECK(atari8_rmt_subsong_at(&info,256,&start)==ATARI8_RMT_BAD_FORMAT && start==999);
    }
}

static void test_recovered_subsongs(void)
{
    uint8_t p[256],*m=p+6;Atari8RmtInfo info;Atari8RmtSubsongs got,before;
    (void)module(p,false,false);m[4]=4;
    m[0x14]=m[0x15]=0x1a;m[0x17]=m[0x18]=0x40;
    m[0x1a]=0xc0;m[0x1b]=3;m[0x1c]=0xff;
    /* The failed path through unaligned offset 17 covers byte 20. Recovery
     * must not commit that coverage and hide the independent entry at 20. */
    const uint8_t seq[]={0,255,255,255,254,0,0x20,0x40,
        1,255,255,255,254,0,0x31,0x40,3,255,255,255,
        1,255,255,255,254,0,0x34,0x40};
    memcpy(m+0x20,seq,sizeof seq);word(p+4,0x403b);
    CHECK(atari8_rmt_parse(p,6u+0x3cu,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK&&got.count==2&&
        got.start_lines[0]==0&&got.start_lines[1]==5);
    memset(&before,0xa5,sizeof before);got=before;m[0x20]=3;
    CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_BAD_FORMAT&&!memcmp(&got,&before,sizeof got));
    unsigned cases=0;
    for(unsigned stereo=0;stereo<2;++stereo)for(unsigned length=101;length<=102;++length){
        unsigned channels=stereo?8u:4u;
        (void)module(p,stereo!=0,false);m[4]=(uint8_t)length;
        m[0x14]=0x1a;m[0x17]=0x40; /* track 1 remains NULL */
        m[0x1a]=0xc0;m[0x1b]=3;m[0x1c]=0xff;
        memset(m+0x20,255,4u*channels);m[0x20]=0;
        m[0x20+channels]=254;word(m+0x22+channels,0x4020);
        memset(m+0x20+2u*channels,1,2u*channels);
        size_t size=6u+0x20+4u*channels;word(p+4,(unsigned)(0x4000+size-7u));
        CHECK(atari8_rmt_parse(p,size,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK&&got.count==2);
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK&&got.count==(length==101?1u:2u));
        /* A null prefix reaching a real sounding pattern is retained. */
        m[0x20+3u*channels]=0;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK&&got.count==2);
        ++cases;
    }
    for(unsigned stereo=0;stereo<2;++stereo)for(unsigned suffix=0;suffix<4;++suffix){
        unsigned channels=stereo?8u:4u;
        (void)module(p,stereo!=0,false);m[4]=4;
        m[0x14]=0x1a;m[0x17]=0x40;
        m[0x1a]=0xc0;m[0x1b]=3;m[0x1c]=0xff;
        memset(m+0x20,255,4u*channels);m[0x20]=0;
        m[0x20+channels]=254;word(m+0x22+channels,0x4020);
        m[0x20+2u*channels]=m[0x20+3u*channels]=0;
        size_t size=6u+0x20+4u*channels+suffix;memset(p+size-suffix,0x41,suffix);
        word(p+4,(unsigned)(0x4000+size-7u));
        CHECK(atari8_rmt_parse(p,size,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK&&got.count==(suffix?1u:2u));
        /* Legacy prefix selection and exact finite boundaries are retained. */
        size_t selected=999;
        CHECK(atari8_rmt_subsong_at(&info,1,&selected)==ATARI8_RMT_OK&&selected==2);
        /* A closed independent path never reads the short physical suffix. */
        m[0x20+3u*channels]=254;word(m+0x22+3u*channels,(unsigned)(0x4020+2u*channels));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK&&got.count==2);
    }
    puts("PASS: RMT recovery: atomic coverage, malformed paths, finite/null tails, short physical suffix refusal, closed paths and legacy prefix retention");
    CHECK(cases==4);
}

static void test_null_prefix_subsongs(void)
{
    /* A null pointer does not make the entire reachable song silent.
     * The original player's next pattern can activate a real instrument. */
    for (unsigned channels=4;channels<=8;channels+=4)
    for (unsigned channel=0;channel<channels;++channel) {
        uint8_t p[128],*m=p+6; Atari8RmtInfo info; Atari8RmtSubsongs songs;
        (void)module(p,channels==8,false); m[4]=4;
        m[0x14]=m[0x16]=0x1a; m[0x17]=m[0x19]=0x40;
        m[0x15]=m[0x18]=0;
        m[0x1a]=0xc0; m[0x1b]=3; m[0x1c]=0xff;
        for (unsigned line=0;line<5;++line) {
            uint8_t *entry=m+0x20+line*channels;
            memset(entry,255,channels);
            if (line==1 || line==4) {
                entry[0]=254; entry[1]=(uint8_t)(line==1?0:2);
                word(entry+2,0x4020+(line==1?0:2*channels));
            } else entry[line==0?0:channel]=(uint8_t)(line==2?1:2);
        }
        size_t size=6+0x20+5*channels; word(p+4,0x4000+(unsigned)size-7);
        CHECK(atari8_rmt_parse(p,size,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
              songs.start_lines[0]==0 && songs.start_lines[1]==2);
        size_t selected=999;
        CHECK(atari8_rmt_subsong_at(&info,1,&selected)==ATARI8_RMT_OK && selected==2);
    }
}

static void test_silent_subsong_loop(void)
{
    uint8_t p[128], *m=p+6;
    Atari8RmtInfo info;
    Atari8RmtSubsongs songs;
    (void)module(p,false,false);
    word(p+4,0x4037); m[4]=4;
    m[0x14]=0x1a; m[0x15]=0x1d; m[0x16]=0x1a;
    m[0x17]=m[0x18]=m[0x19]=0x40;
    { static const uint8_t tracks[]={0xc0,3,0xff, 0x3d,0,0xff};
      static const uint8_t seq[]={0,255,255,255, 0xfe,0,0x20,0x40,
                                  1,255,255,255, 0xfe,2,0x28,0x40,
                                  2,255,255,255, 0xfe,4,0x30,0x40};
      memcpy(m+0x1a,tracks,sizeof(tracks)); memcpy(m+0x20,seq,sizeof(seq)); }
    CHECK(atari8_rmt_parse(p,6u+0x38u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
          songs.start_lines[0]==0 && songs.start_lines[1]==4);
    /* A note in the second entry makes it a song again. */
    m[0x1d]=0xc0;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==3 &&
          songs.start_lines[1]==2);
    /* Empty channels also produce no note from a fresh player. */
    m[0x28]=0xff;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
          songs.start_lines[1]==4);
    /* The 256-row empty-channel wrap requires playback-state analysis. */
    info.track_length=256;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==3);
}

static void test_silent_multi_pattern_loop(void)
{
    uint8_t p[128], *m=p+6;
    Atari8RmtInfo info;
    Atari8RmtSubsongs songs;
    (void)module(p,false,false);
    word(p+4,0x403b); m[4]=4;
    m[0x14]=0x1a; m[0x15]=0x1d; m[0x16]=0x1a;
    m[0x17]=m[0x18]=m[0x19]=0x40;
    { static const uint8_t tracks[]={0xc0,3,0xff, 0x3d,0,0xff};
      static const uint8_t seq[]={0,255,255,255, 0xfe,0,0x20,0x40,
                                  1,255,255,255, 255,255,255,255,
                                  0xfe,2,0x28,0x40,
                                  2,255,255,255, 0xfe,5,0x34,0x40};
      memcpy(m+0x1a,tracks,sizeof(tracks)); memcpy(m+0x20,seq,sizeof(seq)); }
    CHECK(atari8_rmt_parse(p,6u+0x3cu,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==2 &&
          songs.start_lines[0]==0 && songs.start_lines[1]==5);
    /* A note in the second pattern makes the entry audible. */
    m[0x2c]=0;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==3 &&
          songs.start_lines[1]==2 && songs.start_lines[2]==5);
    m[0x2c]=0xff;
    /* A silent prefix that joins an audible earlier loop is an entry. */
    m[0x32]=0x20;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==3 &&
          songs.start_lines[1]==2);
    /* A non-progressing jump cycle is not classified as a silent song. */
    m[0x32]=0x30;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==3 &&
          songs.start_lines[1]==2);
}

/* A note at zero track volume and a volume-only event in another channel
 * do not form an audible entry. Same-channel events across patterns do. */
static void test_silent_channel_association(void)
{
    unsigned cases=0;
    for(unsigned stereo=0;stereo<2;++stereo){
        unsigned channels=stereo?8u:4u;
        for(unsigned note=0;note<channels;++note)for(unsigned volume=0;volume<channels;++volume){
            uint8_t p[128],*m=p+6;Atari8RmtInfo info;Atari8RmtSubsongs songs;
            (void)module(p,stereo!=0,false);m[4]=4;
            word(m+14,0x4024);word(p+4,0x4024+4u*channels+3u);
            m[0x14]=0x1a;m[0x15]=0x1d;m[0x16]=0x20;
            m[0x17]=m[0x18]=m[0x19]=0x40;
            const uint8_t tracks[]={0,0,255,253,3,255,192,3,255};
            memcpy(m+0x1a,tracks,sizeof tracks);
            memset(m+0x24,255,4u*channels+4u);
            m[0x24+note]=0;m[0x24+channels+volume]=1;
            uint8_t *jump=m+0x24+2u*channels;jump[0]=254;jump[1]=0;word(jump+2,0x4024);
            m[0x24+3u*channels]=2;
            jump=m+0x24+4u*channels;jump[0]=254;jump[1]=3;word(jump+2,0x4024+3u*channels);
            CHECK(atari8_rmt_parse(p,6u+0x24u+4u*channels+4u,&info)==ATARI8_RMT_OK);
            CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK);
            CHECK(songs.count==(note==volume?2u:1u));
            CHECK(songs.start_lines[0]==(note==volume?0u:3u));
            CHECK(atari8_rmt_default_line(&info)==songs.start_lines[0]);
            ++cases;
        }
    }
    printf("PASS: RMT silent entry association: %u mono/stereo channel pairs and multi-pattern loops\n",cases);
}

static void test_leading_silent_loop(void)
{
    uint8_t p[128], *m=p+6;
    Atari8RmtInfo info;
    Atari8RmtSubsongs songs;
    (void)module(p,false,false);
    word(p+4,0x4033); m[4]=4;
    m[0x14]=0x1a; m[0x17]=0x40;
    m[0x1a]=0xc0; m[0x1b]=3; m[0x1c]=0xff;
    { static const uint8_t seq[]={255,255,255,255, 255,255,255,255,
                                  0xfe,0,0x20,0x40,
                                  0,255,255,255, 0xfe,3,0x2c,0x40};
      memcpy(m+0x20,seq,sizeof(seq)); }
    CHECK(atari8_rmt_parse(p,6u+0x34u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 &&
          songs.start_lines[0]==3 && atari8_rmt_default_line(&info)==3);
    /* A note at zero track volume is silent; a nonzero volume command
     * must conservatively keep the entry selectable. */
    m[0x15]=0x1d; m[0x18]=0x40;
    m[0x1d]=0xc0; m[0x1e]=3; m[0x1f]=0xff; m[0x2c]=1;
    m[0x20]=0; m[0x1a]=0; m[0x1b]=4;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 &&
          songs.start_lines[0]==3 && atari8_rmt_default_line(&info)==3);
    m[0x21]=1; m[0x1d]=0x7d; m[0x1e]=0;
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 &&
          songs.start_lines[0]==0 && atari8_rmt_default_line(&info)==0);
    m[0x20]=0xff; m[0x21]=0xff; m[0x2c]=0; m[0x1a]=0xc0; m[0x1b]=3; m[0x1c]=0xff;
    /* A module with no other entry keeps its silent first line. */
    word(p+4,0x402b);
    CHECK(atari8_rmt_parse(p,6u+0x2cu,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 &&
          songs.start_lines[0]==0 && atari8_rmt_default_line(&info)==0);
    /* A classic placeholder followed by another silent entry must not
     * hide the later sounding entry either. */
    word(p+4,0x4037); m[0x15]=0x1d; m[0x18]=0x40;
    m[0x1d]=0x3d; m[0x1e]=0; m[0x1f]=0xff;
    { static const uint8_t seq[]={255,255,255,255, 0xfe,0,0x20,0x40,
                                  1,255,255,255, 0xfe,2,0x28,0x40,
                                  0,255,255,255, 0xfe,4,0x30,0x40};
      memcpy(m+0x20,seq,sizeof(seq)); }
    CHECK(atari8_rmt_parse(p,6u+0x38u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 &&
          songs.start_lines[0]==4 && atari8_rmt_default_line(&info)==4);
}

static void test_v2_inspection(void)
{
    uint8_t p[256];
    static const uint8_t metadata[]={'R','M','X','1',0x9b,'N','A','M','E',' ',
                                     '"','X','"',0x9b,0,0x60};
    static const uint8_t tuning[]={'T','U','N','1',0x12};
    Atari8RmtV2Inspection got, untouched;
    Atari8RmtInfo playable;
    size_t first=module(p,false,false),pos=first;
    p[13]=2;
    CHECK(atari8_rmt_v2_inspect(p,first,&got)==ATARI8_RMT_OK &&
          got.module.version==2 && !got.has_metadata && !got.additional_segments);
    word(p+pos,0x2000); word(p+pos+2,0x2000+sizeof(metadata)-1u); pos+=4;
    memcpy(p+pos,metadata,sizeof(metadata)); pos+=sizeof(metadata);
    size_t run=pos;
    word(p+pos,0x02e0); word(p+pos+2,0x02e1); word(p+pos+4,0x2000+sizeof(metadata)-1u); pos+=6;
    size_t complete=pos;
    CHECK(atari8_rmt_parse(p,complete,&playable)==ATARI8_RMT_OK &&
          playable.name_size==1 && playable.name[0]=='X' && playable.names_size==0);
    { Atari8RmtText name;
      CHECK(atari8_rmt_instrument_name(&playable,0,&name)==ATARI8_RMT_OK && !name.data); }
    memcpy(p+first+9,"TYPE",4);
    CHECK(atari8_rmt_parse(p,complete,&playable)==ATARI8_RMT_UNSUPPORTED);
    memcpy(p+first+9,"XKEY",4);
    CHECK(atari8_rmt_parse(p,complete,&playable)==ATARI8_RMT_OK && !playable.name);
    memcpy(p+first+9,"NAME",4);
    p[first+15]=0x80;
    CHECK(atari8_rmt_parse(p,complete,&playable)==ATARI8_RMT_OK && playable.name[0]==0x80);
    p[first+15]='X'; p[first+14]='!';
    CHECK(atari8_rmt_parse(p,complete,&playable)==ATARI8_RMT_OK && !playable.name);
    p[first+14]='"';
    word(p+pos,0xe000); word(p+pos+2,0xe000+sizeof(tuning)-1u); pos+=4;
    memcpy(p+pos,tuning,sizeof(tuning)); pos+=sizeof(tuning);
    CHECK(atari8_rmt_parse(p,pos,&playable)==ATARI8_RMT_UNSUPPORTED);
    CHECK(atari8_rmt_v2_inspect(p,pos,&got)==ATARI8_RMT_OK && got.has_metadata &&
          got.display_address==0x200f && got.metadata_size==9 &&
          !memcmp(got.metadata,"NAME \"X\"\x9b",9) &&
          got.additional_segments==1 && got.has_tuning && !got.has_player);
    memcpy(p+complete+4,"PLR",3);
    CHECK(atari8_rmt_v2_inspect(p,pos,&got)==ATARI8_RMT_OK && got.has_player && !got.has_tuning);
    CHECK(atari8_rmt_parse(p,pos,&playable)==ATARI8_RMT_UNSUPPORTED);
    memcpy(p+complete+4,"ABC",3);
    CHECK(atari8_rmt_parse(p,pos,&playable)==ATARI8_RMT_OK && playable.name[0]=='X');
    { Atari8RmtV2Segment segment; size_t offset=0;
      CHECK(atari8_rmt_v2_inspect(p,pos,&got)==ATARI8_RMT_OK &&
            got.extensions==p+complete && got.extensions_size==pos-complete);
      CHECK(atari8_rmt_v2_segment_next(&got,&offset,&segment)==ATARI8_RMT_OK &&
            !memcmp(segment.type,"ABC",3) && segment.version=='1' &&
            segment.size==1 && segment.data[0]==0x12);
      CHECK(atari8_rmt_v2_segment_next(&got,&offset,&segment)==ATARI8_RMT_EOF); }
    /* RMT is reserved for the first load segment, for every extension
     * version. Reject it transactionally instead of silently ignoring it. */
    Atari8RmtV2Inspection extension_view=got;
    memcpy(p+complete+4,"RMT",3);
    for (unsigned version=0;version<10u;++version) {
        Atari8RmtV2Segment segment, saved;
        size_t offset=0;
        p[complete+7]=(uint8_t)('0'+version);
        memset(&saved,0x6b,sizeof(saved)); memcpy(&segment,&saved,sizeof(segment));
        CHECK(atari8_rmt_v2_segment_next(&extension_view,&offset,&segment)==ATARI8_RMT_BAD_FORMAT &&
              offset==0 && !memcmp(&segment,&saved,sizeof(segment)));
        memset(&untouched,0x5a,sizeof(untouched)); got=untouched;
        CHECK(atari8_rmt_v2_inspect(p,pos,&got)==ATARI8_RMT_BAD_FORMAT &&
              !memcmp(&got,&untouched,sizeof(got)));
        memset(&playable,0x3c,sizeof(playable));
        Atari8RmtInfo saved_info; memcpy(&saved_info,&playable,sizeof(saved_info));
        CHECK(atari8_rmt_parse(p,pos,&playable)==ATARI8_RMT_BAD_FORMAT &&
              !memcmp(&playable,&saved_info,sizeof(playable)));
    }
    memcpy(p+complete+4,"ABC1",4);
    CHECK(atari8_rmt_parse(p,pos,&playable)==ATARI8_RMT_OK);
    memset(&untouched,0x5a,sizeof(untouched));
    for (size_t n=first+1;n<pos;++n) {
        if (n==complete) continue;
        got=untouched;
        CHECK(atari8_rmt_v2_inspect(p,n,&got)==ATARI8_RMT_BAD_FORMAT &&
              !memcmp(&got,&untouched,sizeof(got)));
    }
    word(p+run+4,0x2000);
    CHECK(atari8_rmt_v2_inspect(p,pos,&got)==ATARI8_RMT_BAD_FORMAT);
    word(p+run+4,0x200f); p[complete+4]='p';
    CHECK(atari8_rmt_v2_inspect(p,pos,&got)==ATARI8_RMT_BAD_FORMAT);
}

static size_t v2_text(uint8_t *p, size_t first, const char *text)
{
    size_t len=strlen(text),pos=first;
    unsigned display=(unsigned)(0x2000u+6u+len);
    word(p+pos,0x2000); word(p+pos+2,display); pos+=4;
    memcpy(p+pos,"RMX1\x9b",5); pos+=5;
    memcpy(p+pos,text,len); pos+=len;
    p[pos++]=0; p[pos++]=0x60;
    word(p+pos,0x02e0); word(p+pos+2,0x02e1); word(p+pos+4,display);
    return pos+6;
}

static void test_v2_fastplay(void)
{
    static const struct { const char *text; Atari8RmtResult result; unsigned fastplay; } cases[]={
        {"FASTPLAY 1\x9b",ATARI8_RMT_OK,1},
        {"FASTPLAY 156\x9b",ATARI8_RMT_OK,156},
        {"FASTPLAY 32767\x9b",ATARI8_RMT_OK,32767},
        {"FASTPLAY 000001\x9b",ATARI8_RMT_OK,1},
        {"FASTPLAY 0\x9b",ATARI8_RMT_BAD_FORMAT,0},
        {"FASTPLAY 32768\x9b",ATARI8_RMT_BAD_FORMAT,0},
        {"FASTPLAY -1\x9b",ATARI8_RMT_BAD_FORMAT,0},
        {"FASTPLAY 1\x9b" "FASTPLAY 2\x9b",ATARI8_RMT_BAD_FORMAT,0}
    };
    uint8_t p[256]; Atari8RmtInfo info;
    for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        size_t first=module(p,false,false); p[13]=2;
        size_t size=v2_text(p,first,cases[i].text);
        CHECK(atari8_rmt_parse(p,size,&info)==cases[i].result);
        if (cases[i].result==ATARI8_RMT_OK) CHECK(info.metadata_fastplay==cases[i].fastplay);
    }
}

static void test_v2_structural_song_map(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        size_t n=rmt_v2_song_fixture(file,channels,1,0);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==3u && info.metadata_default_song==2u);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==3u && got.start_lines[0]==0 && got.start_lines[1]==2 &&
              got.start_lines[2]==4);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 3",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='4';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==4u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_span_song_map(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        size_t n=rmt_v2_span_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==3);
        n=rmt_v2_span_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==3);
        n=rmt_v2_span_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_finite_song_end(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song, saved;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_finite_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==1u);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==2);
        CHECK(atari8_rmt_song_init(&song,&info,2)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2 && row.channel[0].has_event &&
              row.channel[0].event.note==7);
        saved=song;
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_BAD_FORMAT &&
              !memcmp(&song,&saved,sizeof song));
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        for (unsigned i=0;i<4u;++i)
            CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
                  row.sequence_line==0 && row.channel[0].event.note==0);
        n=rmt_v2_finite_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==2);
        n=rmt_v2_finite_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_goto_entry(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_goto_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==1);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==3 && row.channel[0].has_event &&
              row.channel[0].event.note==7);
        CHECK(atari8_rmt_song_init(&song,&info,3)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==3 && row.channel[0].event.note==7);
        CHECK(atari8_rmt_song_init(&song,&info,1)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==1 && row.channel[0].event.note==0);
        n=rmt_v2_goto_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==1);
        n=rmt_v2_goto_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_shared_loop(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_shared_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==3);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].event.note==0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==1 && row.channel[0].event.note==7);
        CHECK(atari8_rmt_song_init(&song,&info,3)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==3 && row.channel[0].event.note==15);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==1 && row.channel[0].event.note==7);
        n=rmt_v2_shared_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==3);
        n=rmt_v2_shared_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_silent_prefix(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_silent_fixture(file,channels,1);
        size_t songs=0;
        unsigned lines[3]={0,1,0};
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        CHECK(atari8_rmt_default_line(&info)==0);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==3 && got.start_lines[1]==5);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        for (unsigned i=0;i<3u;++i) {
            CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
                  row.sequence_line==lines[i]);
            for (unsigned ch=0;ch<channels;++ch)
                CHECK(!row.channel[ch].has_event);
        }
        CHECK(atari8_rmt_song_init(&song,&info,3)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==3 && row.channel[0].has_event &&
              row.channel[0].event.note==0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==3 && row.channel[0].event.note==0);
        CHECK(atari8_rmt_song_init(&song,&info,5)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==5 && row.channel[0].has_event &&
              row.channel[0].event.note==7);
        n=rmt_v2_silent_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==3 && got.start_lines[1]==5);
        CHECK(atari8_rmt_default_line(&info)==3);
        n=rmt_v2_silent_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_join_audible(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_join_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        CHECK(atari8_rmt_default_line(&info)==0);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==2);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].has_event &&
              row.channel[0].event.note==0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].event.note==0);
        CHECK(atari8_rmt_song_init(&song,&info,2)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2);
        for (unsigned ch=0;ch<channels;++ch)
            CHECK(!row.channel[ch].has_event);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].has_event &&
              row.channel[0].event.note==0);
        n=rmt_v2_join_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==0 && got.start_lines[1]==2);
        CHECK(atari8_rmt_default_line(&info)==0);
        n=rmt_v2_join_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_channel_split(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_channel_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        CHECK(atari8_rmt_default_line(&info)==0);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==2 && got.start_lines[1]==5);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 &&
              row.channel[0].has_event && row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[0].event.volume==0 &&
              row.channel[1].has_event && row.channel[1].event.type==ATARI8_RMT_VOLUME &&
              row.channel[1].event.volume!=0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[1].event.type==ATARI8_RMT_VOLUME);
        CHECK(atari8_rmt_song_init(&song,&info,2)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[0].event.volume==0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==3 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_VOLUME &&
              row.channel[0].event.volume!=0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2 && row.channel[0].event.note==0);
        CHECK(atari8_rmt_song_init(&song,&info,5)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==5 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[0].event.note==15 && row.channel[0].event.volume!=0);
        n=rmt_v2_channel_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==2 && got.start_lines[1]==5);
        CHECK(atari8_rmt_default_line(&info)==2);
        n=rmt_v2_channel_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_placeholder(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_placeholder_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.metadata_song_count==2u && info.metadata_default_song==0u);
        CHECK(atari8_rmt_default_line(&info)==0);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==4 && got.start_lines[1]==6);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_VOLUME &&
              row.channel[0].event.volume==0);
        CHECK(!row.channel[1].has_event);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].event.type==ATARI8_RMT_VOLUME &&
              row.channel[0].event.volume==0);
        CHECK(atari8_rmt_song_init(&song,&info,2)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2 && row.channel[0].event.type==ATARI8_RMT_VOLUME &&
              row.channel[0].event.volume==0);
        CHECK(atari8_rmt_song_init(&song,&info,4)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==4 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[0].event.note==0 && row.channel[0].event.volume!=0);
        CHECK(atari8_rmt_song_init(&song,&info,6)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==6 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[0].event.note==7 && row.channel[0].event.volume!=0);
        n=rmt_v2_placeholder_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.version==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==4 && got.start_lines[1]==6);
        CHECK(atari8_rmt_default_line(&info)==4);
        n=rmt_v2_placeholder_fixture(file,channels,1);
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 2",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='3';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_v2_long_pattern(void)
{
    uint8_t file[512];
    for (unsigned channels=4u; channels<=8u; channels+=4u) {
        Atari8RmtInfo info;
        Atari8RmtSubsongs before, got;
        Atari8RmtSong song;
        Atari8RmtSongRow row;
        size_t n=rmt_v2_long_fixture(file,channels,1);
        size_t songs=0;
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(info.track_length==256u);
        CHECK(info.metadata_song_count==3u && info.metadata_default_song==0u);
        CHECK(atari8_rmt_default_line(&info)==0);
        memset(&before,0x5a,sizeof before);
        got=before;
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==3u && got.start_lines[0]==0 && got.start_lines[1]==2 &&
              got.start_lines[2]==4);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_VOLUME &&
              row.channel[0].event.volume==0);
        CHECK(!row.channel[1].has_event);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0);
        CHECK(atari8_rmt_song_init(&song,&info,2)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2 && row.channel[0].has_event &&
              row.channel[0].event.type==ATARI8_RMT_NOTE &&
              row.channel[0].event.note==0 && row.channel[0].event.volume!=0);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==2);
        CHECK(atari8_rmt_song_init(&song,&info,4)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==4 && row.channel[0].event.note==7);
        n=rmt_v2_long_fixture(file,channels,0);
        CHECK(n && atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK &&
              info.version==1u && info.track_length==256u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==3u && got.start_lines[0]==0 && got.start_lines[1]==2 &&
              got.start_lines[2]==4);
        CHECK(atari8_rmt_default_line(&info)==0);
        file[10]=1;
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.track_length==1u);
        CHECK(atari8_rmt_subsongs(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==2 && got.start_lines[1]==4);
        CHECK(atari8_rmt_default_line(&info)==2);
        n=rmt_v2_long_fixture(file,channels,1);
        file[10]=1;
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK &&
              info.track_length==1u && info.metadata_song_count==3u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 3",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='2';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==2u);
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_OK &&
              got.count==2u && got.start_lines[0]==2 && got.start_lines[1]==4);
        n=rmt_v2_long_fixture(file,channels,1);
        songs=0;
        for (size_t i=0;i+7u<=n;++i)
            if (!memcmp(file+i,"SONGS 3",7u)) { songs=i; break; }
        CHECK(songs);
        file[songs+6u]='4';
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.metadata_song_count==4u);
        got=before;
        CHECK(atari8_rmt_subsongs_recover(&info,&got)==ATARI8_RMT_UNSUPPORTED &&
              !memcmp(&got,&before,sizeof got));
    }
}

static void test_song_time(void)
{
    uint8_t file[512];
    Atari8RmtInfo info;
    Atari8RmtSongTime time, kept;
    size_t n;
    for (unsigned channels=4; channels<=8; channels+=4) {
        n=rmt_v2_song_fixture(file,channels,0,0);
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_time(&info,0,&time)==ATARI8_RMT_OK &&
              time.duration_ms==40 && time.loops);
        CHECK(atari8_rmt_song_time(&info,1,&time)==ATARI8_RMT_OK &&
              time.duration_ms==40 && time.loops);
        CHECK(atari8_rmt_song_time(&info,2,&time)==ATARI8_RMT_OK &&
              time.duration_ms==40 && time.loops);
        CHECK(atari8_rmt_song_time(&info,4,&time)==ATARI8_RMT_OK &&
              time.duration_ms==40 && time.loops);
        file[12]=2;
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK && info.engine_speed==2);
        CHECK(atari8_rmt_song_time(&info,0,&time)==ATARI8_RMT_OK &&
              time.duration_ms==20 && time.loops);
        file[12]=0;
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        memset(&kept,0x5a,sizeof kept);
        CHECK(atari8_rmt_song_time(&info,0,&kept)==ATARI8_RMT_BAD_FORMAT &&
              kept.duration_ms==0x5a5a5a5au &&
              ((unsigned char *)&kept.loops)[0]==0x5au);
        file[12]=1;
        CHECK(atari8_rmt_parse(file,n,&info)==ATARI8_RMT_OK);
        memset(&kept,0x5a,sizeof kept);
        CHECK(atari8_rmt_song_time(&info,9,&kept)==ATARI8_RMT_EOF &&
              kept.duration_ms==0x5a5a5a5au &&
              ((unsigned char *)&kept.loops)[0]==0x5au);
    }
}

static void test_v2_song_declarations(void)
{
    static const struct { const char *text; Atari8RmtResult result; unsigned count,selected; } cases[]={
        {"SONGS 2\x9b" "DEFSONG 1\x9b",ATARI8_RMT_OK,2,1},
        {"SONGS 256\x9b" "DEFSONG 255\x9b",ATARI8_RMT_OK,256,255},
        {"DEFSONG 1\x9b" "SONGS 2\x9b",ATARI8_RMT_OK,2,1},
        {"SONGS 2\x9b" "DEFSONG 2\x9b",ATARI8_RMT_BAD_FORMAT,0,0},
        {"SONGS 0\x9b",ATARI8_RMT_BAD_FORMAT,0,0},
        {"SONGS 257\x9b",ATARI8_RMT_BAD_FORMAT,0,0}
    };
    uint8_t p[256]; Atari8RmtInfo info;
    for (size_t i=0;i<sizeof(cases)/sizeof(cases[0]);++i) {
        size_t first=module(p,false,false); p[13]=2;
        size_t size=v2_text(p,first,cases[i].text);
        CHECK(atari8_rmt_parse(p,size,&info)==cases[i].result);
        if (cases[i].result==ATARI8_RMT_OK)
            CHECK(info.metadata_song_count==cases[i].count && info.metadata_default_song==cases[i].selected);
    }
}

static void test_v2_metadata_fields(void)
{
    static const uint8_t lines[]={
        'N','A','M','E',' ','"','T','u','n','e','"',0x9b,
        'T','I','M','E',' ','1',0x9b,'T','I','M','E','\t','2',0x9b,
        'X','-','T','A','G',' ',0x80,0x9b
    };
    Atari8RmtV2Inspection inspection={0};
    Atari8RmtV2Field field,unchanged;
    size_t offset=0;
    inspection.metadata=lines; inspection.metadata_size=sizeof(lines);
    CHECK(atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_OK &&
          field.key_size==4 && !memcmp(field.key,"NAME",4) &&
          field.value_size==6 && !memcmp(field.value,"\"Tune\"",6));
    for (unsigned i=1;i<=2;++i)
        CHECK(atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_OK &&
              field.key_size==4 && !memcmp(field.key,"TIME",4) &&
              field.value_size==1 && field.value[0]=='0'+i);
    CHECK(atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_OK &&
          field.key_size==5 && !memcmp(field.key,"X-TAG",5) &&
          field.value_size==1 && field.value[0]==0x80);
    memset(&unchanged,0x5a,sizeof(unchanged)); field=unchanged;
    CHECK(atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_EOF &&
          offset==sizeof(lines) && !memcmp(&field,&unchanged,sizeof(field)));
    inspection.metadata_size=sizeof(lines)-1u; offset=sizeof(lines)-8u; field=unchanged;
    CHECK(atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_BAD_FORMAT &&
          offset==sizeof(lines)-8u && !memcmp(&field,&unchanged,sizeof(field)));
    { static const uint8_t empty[]={0x9b};
      inspection.metadata=empty; inspection.metadata_size=sizeof(empty); offset=0;
      CHECK(atari8_rmt_v2_metadata_next(&inspection,&offset,&field)==ATARI8_RMT_BAD_FORMAT && offset==0); }
}

static void test_v2_segments(void)
{
    static const uint8_t bytes[]={
        0x00,0xe0,0x05,0xe0,'T','U','N','1',0x12,0x34,
        0xff,0xff,0x00,0xe0,0x03,0xe0,'P','L','R','2'
    };
    Atari8RmtV2Inspection inspection={0};
    Atari8RmtV2Segment segment,before;
    size_t offset=0;
    inspection.extensions=bytes; inspection.extensions_size=sizeof(bytes);
    CHECK(atari8_rmt_v2_segment_next(&inspection,&offset,&segment)==ATARI8_RMT_OK &&
          !memcmp(segment.type,"TUN",3) && segment.version=='1' && segment.size==2 &&
          segment.data[0]==0x12 && segment.data[1]==0x34 && offset==10);
    CHECK(atari8_rmt_v2_segment_next(&inspection,&offset,&segment)==ATARI8_RMT_OK &&
          !memcmp(segment.type,"PLR",3) && segment.version=='2' && segment.size==0 && offset==sizeof(bytes));
    before=segment;
    CHECK(atari8_rmt_v2_segment_next(&inspection,&offset,&segment)==ATARI8_RMT_EOF &&
          offset==sizeof(bytes) && !memcmp(&segment,&before,sizeof(segment)));
    for (size_t n=1;n<sizeof(bytes);++n) {
        if (n==10) continue;
        inspection.extensions_size=n; offset=n<10 ? 0 : 10;
        memset(&before,0x5a,sizeof(before)); segment=before;
        size_t saved=offset;
        CHECK(atari8_rmt_v2_segment_next(&inspection,&offset,&segment)==ATARI8_RMT_BAD_FORMAT &&
              offset==saved && !memcmp(&segment,&before,sizeof(segment)));
    }
    inspection.extensions=NULL; inspection.extensions_size=1; offset=0;
    CHECK(atari8_rmt_v2_segment_next(&inspection,&offset,&segment)==ATARI8_RMT_BAD_FORMAT);
    inspection.extensions=bytes; inspection.extensions_size=sizeof(bytes); offset=sizeof(bytes)+1;
    CHECK(atari8_rmt_v2_segment_next(&inspection,&offset,&segment)==ATARI8_RMT_BAD_FORMAT);
}

static void test_v2_atascii(void)
{
    static const uint32_t graphics[]={
        0x2665,0x251c,0x1fb87,0x2518,0x2524,0x2510,0x2571,0x2572,
        0x25e2,0x2597,0x25e3,0x259d,0x2598,0x1fb82,0x2582,0x2596,
        0x2663,0x250c,0x2500,0x253c,0x2022,0x2584,0x258e,0x252c,
        0x2534,0x258c,0x2514
    };
    for (unsigned i=0;i<256u;++i) {
        uint32_t scalar=0xdeadbeefu;
        unsigned c=i&0x7fu;
        bool valid=c<0x7du && (c<0x1bu || c>=0x20u) && !(i>=0x8bu && i<=0x8fu);
        CHECK(atari8_rmt_atascii_scalar((uint8_t)i,&scalar)==valid);
        if (!valid) CHECK(scalar==0xdeadbeefu);
        else CHECK(scalar==(c<0x1bu ? graphics[c] : (c==0x60u ? 0x2666u : (c==0x7bu ? 0x2660u : c))));
    }
    CHECK(!atari8_rmt_atascii_scalar('A',NULL));
}

static void test_events(void)
{
    static const uint8_t bytes[]={0xc5,0x9b, 0x7d,0x02, 0xbe,
                                  0x3e,0x09, 0x3f,0x06, 0xbf,0x00,
                                  0x3e,0x00, 0xff};
    Atari8RmtTrack track={bytes,sizeof(bytes),0x4000};
    Atari8RmtEvent e;
    size_t pos=0;
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_NOTE && e.note==5 && e.instrument==38 &&
          e.volume==15 && pos==2);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_VOLUME && e.volume==9 && pos==4);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_PAUSE && e.value==2 && pos==5);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_PAUSE && e.value==9 && pos==7);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_SPEED && e.value==6 && pos==9);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_JUMP && e.value==0 && pos==11);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_TRACK_END && pos==13);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_OK &&
          e.type==ATARI8_RMT_TRACK_END && pos==14);
    CHECK(atari8_rmt_event(&track,&pos,&e)==ATARI8_RMT_BAD_FORMAT && pos==14);
    for (unsigned first=0;first<256u;++first) {
        uint8_t truncated=(uint8_t)first;
        Atari8RmtTrack short_track={&truncated,1,0};
        Atari8RmtEvent untouched;
        memset(&untouched,0x5a,sizeof(untouched));
        e=untouched; pos=0;
        Atari8RmtResult r=atari8_rmt_event(&short_track,&pos,&e);
        if (r==ATARI8_RMT_BAD_FORMAT)
            CHECK(pos==0 && memcmp(&e,&untouched,sizeof(e))==0);
        else CHECK(r==ATARI8_RMT_OK && pos==1);
    }
    { const uint8_t invalid[]={0xbf,2};
      Atari8RmtTrack t={invalid,sizeof(invalid),0}; pos=0;
      CHECK(atari8_rmt_event(&t,&pos,&e)==ATARI8_RMT_BAD_FORMAT && pos==0); }
    { const uint8_t speed[]={0x7f,5};
      Atari8RmtTrack t={speed,sizeof(speed),0}; pos=0;
      CHECK(atari8_rmt_event(&t,&pos,&e)==ATARI8_RMT_OK &&
            e.type==ATARI8_RMT_SPEED && e.value==5 && pos==2); }
    for (unsigned volume=0;volume<16u;++volume) {
        uint8_t encoded[]={ (uint8_t)(((volume&3u)<<6)|0x05u),
                            (uint8_t)((17u<<2)|(volume>>2)) };
        Atari8RmtTrack t={encoded,sizeof(encoded),0}; pos=0;
        CHECK(atari8_rmt_event(&t,&pos,&e)==ATARI8_RMT_OK &&
              e.type==ATARI8_RMT_NOTE && e.volume==volume && e.instrument==17);
        encoded[0]=(uint8_t)(((volume&3u)<<6)|0x3du); pos=0;
        CHECK(atari8_rmt_event(&t,&pos,&e)==ATARI8_RMT_OK &&
              e.type==ATARI8_RMT_VOLUME && e.volume==volume);
    }
}

static void test_track_cursor(void)
{
    static const uint8_t bytes[]={0x3f,0x06, 0xc5,0x9b, 0xbe,
                                  0x7d,0x02, 0xbf,0x02};
    Atari8RmtTrack t={bytes,sizeof(bytes),0x4000};
    Atari8RmtTrackCursor c, old;
    Atari8RmtRow row, untouched;
    { static const uint8_t speed7f[]={0x7f,5,0xc5,0x9b};
      Atari8RmtTrack t={speed7f,sizeof(speed7f),0};
      atari8_rmt_track_cursor_init(&c,&t);
      CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
            row.has_speed && row.speed==5 && row.has_event &&
            row.event.type==ATARI8_RMT_NOTE && row.event.note==5); }
    { static const uint8_t zero_speed[]={0x3f,0,0xc5,3,0xff};
      Atari8RmtTrack t={zero_speed,sizeof(zero_speed),0};
      atari8_rmt_track_cursor_init(&c,&t);
      CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
            row.has_speed && row.speed==0 && row.has_event && row.event.note==5); }
    atari8_rmt_track_cursor_init(&c,&t);
    CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
          row.has_speed && row.speed==6 && row.has_event &&
          row.event.type==ATARI8_RMT_NOTE && row.event.note==5);
    CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
          !row.has_event && !row.has_speed && !row.ended);
    CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
          !row.has_event && !row.ended);
    CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
          row.has_event && row.event.type==ATARI8_RMT_VOLUME && row.event.volume==9);
    CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK &&
          row.has_event && row.event.type==ATARI8_RMT_NOTE && !row.has_speed);
    { static const uint8_t cycle[]={0xbf,0x00};
      Atari8RmtTrack bad={cycle,sizeof(cycle),0};
      atari8_rmt_track_cursor_init(&c,&bad); old=c;
      memset(&untouched,0x5a,sizeof(untouched)); row=untouched;
      CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_BAD_FORMAT &&
            memcmp(&c,&old,sizeof(c))==0 && memcmp(&row,&untouched,sizeof(row))==0); }
    { static const uint8_t end[]={0x3e,0};
      Atari8RmtTrack t_end={end,sizeof(end),0};
      atari8_rmt_track_cursor_init(&c,&t_end);
      CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK && row.ended);
      CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK && row.ended); }
    atari8_rmt_track_cursor_init(&c,NULL);
    CHECK(atari8_rmt_track_next_row(&c,&row)==ATARI8_RMT_OK && row.ended);
}

static void test_tracks(void)
{
    uint8_t p[128];
    Atari8RmtInfo info;
    Atari8RmtTrack t;
    size_t n=module(p,false,false);
    /* Track 0 and 2 share one address; track 1 begins four bytes later. */
    p[6+0x14]=0x1a; p[6+0x15]=0x1e; p[6+0x16]=0x1a;
    p[6+0x17]=p[6+0x18]=p[6+0x19]=0x40;
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_track(&info,0,&t)==ATARI8_RMT_OK &&
          t.data==p+6+0x1a && t.address==0x401a && t.size==4);
    CHECK(atari8_rmt_track(&info,1,&t)==ATARI8_RMT_OK && t.size==2);
    CHECK(atari8_rmt_track(&info,2,&t)==ATARI8_RMT_OK && t.size==4);
    p[6+0x16]=p[6+0x19]=0;
    CHECK(atari8_rmt_track(&info,2,&t)==ATARI8_RMT_OK && !t.data && !t.size);
    CHECK(atari8_rmt_track(&info,3,&t)==ATARI8_RMT_BAD_FORMAT);
    p[6+0x14]=0x17;
    CHECK(atari8_rmt_track(&info,0,&t)==ATARI8_RMT_BAD_FORMAT);
    p[6+0x14]=0x20;
    CHECK(atari8_rmt_track(&info,0,&t)==ATARI8_RMT_OK && t.address==0x4020 && t.size==8);
}

static void test_shared_track_suffix(void)
{
    uint8_t p[128], *m=p+6;
    size_t n=module(p,false,false);
    Atari8RmtInfo info; Atari8RmtTrack track; Atari8RmtSong song; Atari8RmtSongRow row;
    m[4]=2; m[0x14]=0x1a; m[0x15]=0x1c; m[0x16]=0;
    m[0x17]=m[0x18]=0x40; m[0x19]=0;
    { static const uint8_t tracks[]={0xc1,3,0xc2,3,0xc3,3};
      memcpy(m+0x1a,tracks,sizeof(tracks)); }
    { static const uint8_t sequence[]={0,1,255,255,0xfe,0,0x20,0x40};
      memcpy(m+0x20,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_track(&info,0,&track)==ATARI8_RMT_OK && track.size==2);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[0].event.note==1 && row.channel[1].event.note==2);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[0].event.note==2 && row.channel[1].event.note==3);
    m[0x1a]=0xbf; m[0x1b]=4;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
          row.channel[0].event.note==3 && row.channel[1].event.note==2);
    /* A track may continue into the sequence rather than ending at it. */
    m[0x14]=0x1e; m[0x15]=m[0x18]=0;
    m[0x1e]=0xc1; m[0x1f]=3;
    m[0x20]=m[0x21]=0; m[0x22]=m[0x23]=255;
    CHECK(atari8_rmt_track(&info,0,&track)==ATARI8_RMT_OK && track.size==2);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.channel[0].event.note==1);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.channel[0].event.note==0);
    /* An indexed jump still cannot escape the loaded segment. */
    m[0x1e]=0xbf; m[0x1f]=10;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_BAD_FORMAT);
    /* A track can also start inside the sequence itself. */
    m[0x14]=0x20;
    CHECK(atari8_rmt_track(&info,0,&track)==ATARI8_RMT_OK && track.address==0x4020 && track.size==8);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.channel[0].event.note==0);
    m[0x14]=0x28;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_BAD_FORMAT);
}

static void test_tracks_after_sequence(void)
{
    uint8_t p[128], *m=p+6;
    Atari8RmtInfo info; Atari8RmtTrack track; Atari8RmtEvent event;
    size_t offset;
    module(p,false,false); word(p+4,0x402f);
    m[0x14]=0x28; m[0x15]=0x2c; m[0x16]=0x28;
    m[0x17]=m[0x18]=m[0x19]=0x40;
    { static const uint8_t sequence[]={0,1,255,255,0xfe,0,0x20,0x40};
      static const uint8_t tracks[]={0xc1,3,0x3e,1,0xc2,3,0x3e,1};
      memcpy(m+0x20,sequence,sizeof(sequence)); memcpy(m+0x28,tracks,sizeof(tracks)); }
    CHECK(atari8_rmt_parse(p,6u+0x30u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_track(&info,0,&track)==ATARI8_RMT_OK && track.address==0x4028 && track.size==4);
    offset=0;
    CHECK(atari8_rmt_event(&track,&offset,&event)==ATARI8_RMT_OK && event.type==ATARI8_RMT_NOTE && event.note==1);
    CHECK(atari8_rmt_track(&info,1,&track)==ATARI8_RMT_OK && track.address==0x402c && track.size==4);
    offset=0;
    CHECK(atari8_rmt_event(&track,&offset,&event)==ATARI8_RMT_OK && event.type==ATARI8_RMT_NOTE && event.note==2);
    CHECK(atari8_rmt_track(&info,2,&track)==ATARI8_RMT_OK && track.address==0x4028 && track.size==4);
    m[0x14]=0x30; /* first byte beyond the load segment */
    CHECK(atari8_rmt_track(&info,0,&track)==ATARI8_RMT_BAD_FORMAT);
    m[0x14]=0x28; m[7]=0;
    CHECK(atari8_rmt_parse(p,6u+0x30u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_track(&info,0,&track)==ATARI8_RMT_OK && track.address==0x4028 && track.size==4);
}

static void test_sequence(void)
{
    uint8_t p[128];
    Atari8RmtInfo info;
    Atari8RmtSequenceLine line, before;
    size_t n=module(p,false,false);
    uint8_t *seq=p+6+0x20;
    seq[0]=0; seq[1]=1; seq[2]=0xff; seq[3]=2;
    seq[4]=0xfe; seq[5]=9; word(seq+6,0x4020);
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_sequence_line(&info,0,&line)==ATARI8_RMT_OK &&
          !line.is_jump && line.tracks[0]==0 && line.tracks[1]==1 &&
          line.tracks[2]==0xff && line.tracks[3]==2 && line.tracks[4]==0xff);
    CHECK(atari8_rmt_sequence_line(&info,1,&line)==ATARI8_RMT_OK &&
          line.is_jump && line.declared_line==9 && line.target_address==0x4020 &&
          line.target_line==0);
    memset(&before,0x5a,sizeof(before)); line=before;
    CHECK(atari8_rmt_sequence_line(&info,2,&line)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&line,&before,sizeof(line))==0);
    word(seq+6,0x4021);
    CHECK(atari8_rmt_sequence_line(&info,1,&line)==ATARI8_RMT_BAD_FORMAT);
    word(seq+6,0x4028);
    CHECK(atari8_rmt_sequence_line(&info,1,&line)==ATARI8_RMT_BAD_FORMAT);
    seq[0]=3;
    CHECK(atari8_rmt_sequence_line(&info,0,&line)==ATARI8_RMT_BAD_FORMAT);

    /* Stereo goto at the end occupies only four bytes. */
    n=module(p,true,false);
    word(p+4,0x402b);
    n+=4; memset(p+6+0x20,0xff,12);
    seq=p+6+0x20;
    seq[8]=0xfe; seq[9]=0; word(seq+10,0x4020);
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_sequence_line(&info,0,&line)==ATARI8_RMT_OK && !line.is_jump);
    CHECK(atari8_rmt_sequence_line(&info,1,&line)==ATARI8_RMT_OK &&
          line.is_jump && line.target_line==0);
    info.sequence_size=11;
    CHECK(atari8_rmt_sequence_line(&info,1,&line)==ATARI8_RMT_BAD_FORMAT);
}

static void test_instruments(void)
{
    uint8_t p[128];
    Atari8RmtInfo info;
    Atari8RmtInstrument instrument, before;
    size_t n=module(p,false,false);
    word(p+4,0x403f); word(p+20,0x4038); n+=24;
    memset(p+6+0x28,0,24);
    word(p+6+0x10,0x401a); word(p+6+0x12,0);
    p[6+0x14]=0x30; p[6+0x17]=0x40;
    for (unsigned i=0;i<12u;++i) p[6+0x1a+i]=(uint8_t)(i+1u);
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&info,0,&instrument)==ATARI8_RMT_OK &&
          instrument.data==p+6+0x1a && instrument.size==22 &&
          instrument.address==0x401a && instrument.table_end==1 &&
          instrument.table_loop==2 && instrument.envelope_end==3 &&
          instrument.envelope_loop==4 && instrument.table_control==5 &&
          instrument.audctl==6 && instrument.frequency_shift==11);
    CHECK(atari8_rmt_instrument(&info,1,&instrument)==ATARI8_RMT_OK &&
          !instrument.data && !instrument.size);
    memset(&before,0x5a,sizeof(before)); instrument=before;
    CHECK(atari8_rmt_instrument(&info,2,&instrument)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&before,&instrument,sizeof(before))==0);
    word(p+6+0x10,0x4032);
    CHECK(atari8_rmt_instrument(&info,0,&instrument)==ATARI8_RMT_BAD_FORMAT);
    word(p+6+0x10,0x4018);
    CHECK(atari8_rmt_instrument(&info,0,&instrument)==ATARI8_RMT_BAD_FORMAT);
}

static void test_shared_instrument_data(void)
{
    uint8_t p[128],*m=p+6; Atari8RmtInfo info;
    Atari8RmtInstrument bounded,playable; Atari8RmtEnvelopeCursor cursor;
    Atari8RmtEnvelopeStep step;
    module(p,false,false); word(p+4,0x4047); word(m+14,0x4040);
    word(m+0x10,0x401a); word(m+0x12,0x402a);
    m[0x14]=0x3d; m[0x15]=m[0x16]=0; m[0x17]=0x40; m[0x18]=m[0x19]=0;
    { static const uint8_t first[]={12,12,25,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0};
      static const uint8_t second[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      memcpy(m+0x1a,first,sizeof(first)); memcpy(m+0x2a,second,sizeof(second)); }
    m[0x3d]=0xd8; m[0x3e]=3; m[0x3f]=0xff;
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x40,0x40};
      memcpy(m+0x40,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,6u+0x48u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&info,0,&bounded)==ATARI8_RMT_OK && bounded.size==16);
    CHECK(atari8_rmt_envelope_init(&cursor,&bounded)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_OK && playable.size==46);
    CHECK(atari8_rmt_envelope_init(&cursor,&playable)==ATARI8_RMT_OK);
    for (unsigned i=0;i<5;++i) CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK);
    CHECK(cursor.looped);
    word(m+0x12,0x401b); /* second pointer overlaps even the first header */
    CHECK(atari8_rmt_instrument(&info,0,&bounded)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_OK && playable.size==46);
    { static const uint8_t names[]="Song\0First\0Second"; Atari8RmtText text;
      size_t end=6u+0x48u;
      word(p+end,0x4048); word(p+end+2,0x4048+sizeof(names)-1u);
      memcpy(p+end+4,names,sizeof(names));
      CHECK(atari8_rmt_parse(p,end+4+sizeof(names),&info)==ATARI8_RMT_OK);
      CHECK(atari8_rmt_instrument_name(&info,0,&text)==ATARI8_RMT_OK && text.size==5 && !memcmp(text.data,"First",5));
      CHECK(atari8_rmt_instrument_name(&info,1,&text)==ATARI8_RMT_OK && text.size==6 && !memcmp(text.data,"Second",6)); }
    /* Envelope bytes can overlap the following sequence inside the segment. */
    module(p,false,false); word(m+0x10,0x401a); word(m+0x12,0);
    word(m+14,0x4028); word(p+4,0x402f);
    { static const uint8_t header[]={13,12,14,14,0,0,0,0,0,0,0,0,0,0};
      static const uint8_t sequence[]={1,1,1,1,0xfe,0,0x28,0x40};
      memcpy(m+0x1a,header,sizeof(header)); memcpy(m+0x28,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(p,6u+0x30u,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&info,0,&bounded)==ATARI8_RMT_OK && bounded.size==14);
    CHECK(atari8_rmt_envelope_init(&cursor,&bounded)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_OK && playable.size==22);
    CHECK(atari8_rmt_envelope_init(&cursor,&playable)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
          step.volume_left==1 && step.portamento && step.parameter==1);
    info.segment_size=0x29; /* only the first envelope byte is available */
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_OK && playable.size==15);
    CHECK(atari8_rmt_envelope_init(&cursor,&playable)==ATARI8_RMT_BAD_FORMAT);
    /* A complete instrument can start after a sequence loop, within the
     * first segment. Inspection is bounded by later data or the segment. */
    module(p,false,false); word(m+14,0x4020); word(p+4,0x403a);
    word(m+0x10,0x4028); word(m+0x12,0);
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x20,0x40};
      static const uint8_t ins[]={12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0};
      memcpy(m+0x20,sequence,sizeof(sequence)); memcpy(m+0x28,ins,sizeof(ins)); }
    CHECK(atari8_rmt_parse(p,6u+0x3bu,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&info,0,&bounded)==ATARI8_RMT_OK && bounded.size==19);
    CHECK(atari8_rmt_envelope_init(&cursor,&bounded)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_OK && playable.size==19);
    CHECK(atari8_rmt_envelope_init(&cursor,&playable)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK && step.volume_left==15);
    { Atari8RmtSubsongs songs;
      CHECK(atari8_rmt_subsongs(&info,&songs)==ATARI8_RMT_OK && songs.count==1 && songs.start_lines[0]==0); }
    m[0x14]=0x38; m[0x17]=0x40; /* a later track bounds inspection */
    CHECK(atari8_rmt_instrument(&info,0,&bounded)==ATARI8_RMT_OK && bounded.size==16);
    CHECK(atari8_rmt_envelope_init(&cursor,&bounded)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_OK && playable.size==19);
    info.segment_size=0x33; /* fewer than twelve bytes remain */
    CHECK(atari8_rmt_instrument_playback(&info,0,&playable)==ATARI8_RMT_BAD_FORMAT);
    /* The same post-sequence inspection works for the legacy layout. */
    module(p,false,false); word(m+14,0x4020); word(p+4,0x403d);
    word(m+0x10,0x4028); word(m+0x12,0); m[7]=0;
    { static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x20,0x40};
      uint8_t *old=m+0x28;
      memcpy(m+0x20,sequence,sizeof(sequence)); memset(old,0,22);
      old[8]=8; old[16]=old[19]=0xff; old[17]=old[20]=0x0a; }
    CHECK(atari8_rmt_parse(p,6u+0x3eu,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_instrument(&info,0,&bounded)==ATARI8_RMT_OK && bounded.legacy_v0 && bounded.size==22);
    CHECK(atari8_rmt_envelope_init(&cursor,&bounded)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK && step.volume_left==15);
}

static void test_envelope(void)
{
    uint8_t bytes[22]={0};
    Atari8RmtInstrument ins={0};
    Atari8RmtEnvelopeCursor cursor,before;
    Atari8RmtEnvelopeStep step,untouched;
    ins.data=bytes; ins.size=sizeof(bytes);
    ins.table_end=12; ins.envelope_end=19; ins.envelope_loop=16;
    bytes[13]=0xa3; bytes[14]=0xd7; bytes[15]=0x52;
    bytes[16]=0x41; bytes[17]=0x2a; bytes[18]=0x15;
    bytes[19]=0x00; bytes[20]=0x70; bytes[21]=0x80;
    CHECK(atari8_rmt_envelope_init(&cursor,&ins)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
          step.volume_left==3 && step.volume_right==10 && step.distortion==6 &&
          step.command==5 && step.filter && step.portamento && step.parameter==0x52 &&
          cursor.offset==16 && !cursor.looped);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
          step.volume_left==1 && step.volume_right==4 && step.command==2 &&
          step.distortion==10 && !step.filter && !step.portamento && cursor.offset==19);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
          step.command==7 && step.parameter==0x80 && cursor.offset==16 && cursor.looped);
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
          step.command==2 && cursor.offset==19 && cursor.looped);
    before=cursor; memset(&untouched,0x5a,sizeof(untouched)); step=untouched;
    cursor.offset=20; before=cursor;
    CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&cursor,&before,sizeof(cursor))==0 &&
          memcmp(&step,&untouched,sizeof(step))==0);
    ins.envelope_loop=17;
    CHECK(atari8_rmt_envelope_init(&cursor,&ins)==ATARI8_RMT_BAD_FORMAT);
    ins.envelope_loop=16; ins.size=21;
    CHECK(atari8_rmt_envelope_init(&cursor,&ins)==ATARI8_RMT_BAD_FORMAT);
    {
        uint8_t full[256]={0};
        Atari8RmtInstrument long_ins={0};
        long_ins.data=full; long_ins.size=sizeof(full);
        long_ins.table_end=252; long_ins.envelope_end=253; long_ins.envelope_loop=253;
        full[0]=0x65; full[1]=0x72; full[2]=0x34;
        CHECK(atari8_rmt_envelope_init(&cursor,&long_ins)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
              cursor.offset==0 && !cursor.looped);
        CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
              step.volume_left==5 && step.command==7 && step.parameter==0x34 && cursor.offset==3);
        for (unsigned offset=3;offset<=252;offset+=3)
            CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK);
        CHECK(cursor.offset==253 && cursor.looped);
        long_ins.table_end=253; long_ins.envelope_end=254; long_ins.envelope_loop=254;
        full[254]=0x21; full[255]=0x32; full[0]=0x76;
        CHECK(atari8_rmt_envelope_init(&cursor,&long_ins)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
              step.volume_left==1 && step.command==3 && step.parameter==0x76 && cursor.offset==1);
        for (unsigned i=0;i<170;++i)
            CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK);
        CHECK(cursor.offset==254 && cursor.looped);
        long_ins.table_end=254; long_ins.envelope_end=255; long_ins.envelope_loop=255;
        full[255]=0x43; full[0]=0x54; full[1]=0x87;
        CHECK(atari8_rmt_envelope_init(&cursor,&long_ins)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK &&
              step.volume_left==3 && step.command==5 && step.parameter==0x87 && cursor.offset==2);
        for (unsigned i=0;i<512;++i)
            CHECK(atari8_rmt_envelope_next(&cursor,&step)==ATARI8_RMT_OK);
        CHECK(cursor.offset==2 && !cursor.looped);
    }
}

static void test_song(void)
{
    uint8_t p[128];
    Atari8RmtInfo info;
    Atari8RmtSong song, before;
    Atari8RmtSongRow row, untouched;
    size_t n=module(p,false,false);
    uint8_t *m=p+6;
    m[4]=4;
    m[0x14]=0x1a; m[0x15]=0x1d; m[0x16]=0;
    m[0x17]=m[0x18]=0x40; m[0x19]=0;
    m[0x1a]=0xc5; m[0x1b]=4; m[0x1c]=0xff;
    m[0x1d]=0xc6; m[0x1e]=4; m[0x1f]=0xff;
    m[0x20]=0; m[0x21]=1; m[0x22]=m[0x23]=0xff;
    m[0x24]=0xfe; m[0x25]=0; word(m+0x26,0x4020);
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    for (unsigned i=0;i<3;++i) {
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK);
        CHECK(row.sequence_line==0 && row.pattern_row==0 && row.speed==6 &&
              row.channels==4 && row.channel[0].has_event &&
              row.channel[0].event.note==5 && row.channel[1].has_event &&
              row.channel[1].event.note==6 && !row.channel[2].has_event);
    }
    /* An empty pattern consumes its full declared length before the jump. */
    memset(m+0x20,0xff,4);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    for (unsigned i=0;i<9;++i) {
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK &&
              row.sequence_line==0 && row.pattern_row==i%4 &&
              !row.channel[0].has_event);
    }
    /* A goto-only sequence is bounded and does not modify state on error. */
    m[0x20]=0xfe; m[0x21]=0; word(m+0x22,0x4020);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    before=song; memset(&untouched,0x5a,sizeof(untouched)); row=untouched;
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&before,&song,sizeof(song))==0 &&
          memcmp(&untouched,&row,sizeof(row))==0);
    /* A pattern ending immediately and jumping back also makes no progress. */
    m[0x1a]=0xff; m[0x20]=0; m[0x21]=m[0x22]=m[0x23]=0xff;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    before=song; row=untouched;
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&before,&song,sizeof(song))==0 && memcmp(&untouched,&row,sizeof(row))==0);
    info.song_speed=0;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK && song.speed==0);
}

static void test_simultaneous_tempo(void)
{
    uint8_t p[128]; size_t n=module(p,false,false);
    uint8_t *m=p+6; Atari8RmtInfo info; Atari8RmtSong song; Atari8RmtSongRow row;
    word(p+4,0x402b); n=6u+0x2cu; m[4]=1;
    m[0x14]=0x1a; m[0x15]=0x1f; m[0x16]=0;
    m[0x17]=m[0x18]=0x40; m[0x19]=0;
    { static const uint8_t tracks[]={0x3f,2,0xc5,3,0xff,0x3f,3,0xc6,7,0xff};
      memcpy(m+0x1a,tracks,sizeof(tracks)); }
    word(m+14,0x4024);
    m[0x24]=0; m[0x25]=1; m[0x26]=m[0x27]=0xff;
    m[0x28]=0xfe; m[0x29]=0; word(m+0x2a,0x4024);
    CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.speed==3 &&
          row.channel[0].has_speed && row.channel[1].has_speed);
    m[0x24]=1; m[0x25]=0;
    CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.speed==2);
}

static void test_early_end_volume(void)
{
    uint8_t p[128]; size_t n=module(p,false,false);
    uint8_t *m=p+6; Atari8RmtInfo info; Atari8RmtSong song; Atari8RmtSongRow row;
    word(p+4,0x402d); n=6u+0x2eu; word(m+14,0x4022); m[4]=4;
    m[0x14]=0x1a; m[0x15]=0x1f; m[0x16]=0;
    m[0x17]=m[0x18]=0x40; m[0x19]=0;
    { static const uint8_t tracks[]={0xc5,3,0x7d,0,0xff,0xc6,3,0xff};
      memcpy(m+0x1a,tracks,sizeof(tracks)); }
    { static const uint8_t sequence[]={0,1,255,255, 255,255,255,255, 0xfe,1,0x26,0x40};
      memcpy(m+0x22,sequence,sizeof(sequence)); }
    for (unsigned note=0;note<2;++note) {
        if (note) { m[0x1c]=0x05; m[0x1d]=3; }
        CHECK(atari8_rmt_parse(p,n,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_init(&song,&info,0)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.channel[0].event.type==ATARI8_RMT_NOTE);
        CHECK(atari8_rmt_song_next_row(&song,&row)==ATARI8_RMT_OK && row.sequence_line==1 &&
              row.channel[0].has_event && row.channel[0].event.type==ATARI8_RMT_VOLUME &&
              row.channel[0].event.volume==(note ? 12u : 1u) &&
              row.channel[0].has_pending_note==(note!=0) &&
              (!note || row.channel[0].pending_note==5));
    }
}

int main(int argc, char **argv)
{
    uint8_t p[128];
    Atari8RmtInfo i;
    test_events();
    test_track_cursor();
    test_tracks();
    test_shared_track_suffix();
    test_sequence();
    test_sequence_address_bounds();
    test_empty_track_resume();
    test_subsongs(); test_extended_subsongs(); test_recovered_subsongs();
    test_silent_subsong_loop(); test_null_prefix_subsongs(); test_silent_channel_association();
    test_silent_multi_pattern_loop();
    test_leading_silent_loop();
    test_instruments();
    test_shared_instrument_data();
    test_instrument_names();
    test_high_track_table();
    test_full_track_table();
    test_v2_inspection();
    test_v2_fastplay();
    test_v2_structural_song_map();
    test_v2_span_song_map();
    test_v2_finite_song_end();
    test_v2_goto_entry();
    test_v2_shared_loop();
    test_v2_silent_prefix();
    test_v2_join_audible();
    test_v2_channel_split();
    test_v2_placeholder();
    test_v2_long_pattern();
    test_song_time();
    test_v2_song_declarations();
    test_v2_metadata_fields();
    test_v2_segments();
    test_v2_atascii();
    test_legacy_instrument();
    test_tracks_after_sequence();
    test_envelope();
    test_song();
    test_simultaneous_tempo();
    test_early_end_volume();
    size_t n=module(p,false,false);
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_OK);
    CHECK(i.channels==4 && i.track_length==256 && i.song_speed==6 &&
          i.engine_speed==1 && i.instrument_count==2 && i.track_count==3 &&
          i.sequence_size==8 && !i.name);
    n=module(p,true,true);
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_OK);
    CHECK(i.channels==8 && i.name_size==4 && !memcmp(i.name,"Song",4));
    p[13]=2;
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_BAD_FORMAT);
    n=module(p,false,false); p[13]=2;
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_OK && i.version==2 && i.channels==4);
    p[13]=0;
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_OK && i.version==0);
    p[13]=1; p[6]='X';
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_BAD_FORMAT);
    n=module(p,false,false);
    word(p+18,0x4021);
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_BAD_FORMAT);
    n=module(p,false,true); p[n-1]='x';
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_parse(p,5,&i)==ATARI8_RMT_BAD_FORMAT);
    puts("PASS: Atari8 RMT v1 parser");
    for (int arg=1;arg<argc;++arg) external_file(argv[arg]);
    return 0;
}
