#include "../src/decoders/retro/atari8/atari8_rmt.h"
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
    size_t events=0, present=0;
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
    }
    printf("PASS: %s (%u channels, %zu present tracks, %zu events)\n",
           path,info.channels,present,events);
    free(data);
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
          e.type==ATARI8_RMT_VOLUME && e.volume==6 && pos==4);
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
    CHECK(atari8_rmt_track(&info,0,&t)==ATARI8_RMT_BAD_FORMAT);
}

int main(int argc, char **argv)
{
    uint8_t p[128];
    Atari8RmtInfo i;
    test_events();
    test_tracks();
    size_t n=module(p,false,false);
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_OK);
    CHECK(i.channels==4 && i.track_length==256 && i.song_speed==6 &&
          i.engine_speed==1 && i.instrument_count==2 && i.track_count==3 &&
          i.sequence_size==8 && !i.name);
    n=module(p,true,true);
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_OK);
    CHECK(i.channels==8 && i.name_size==4 && !memcmp(i.name,"Song",4));
    p[13]=2;
    CHECK(atari8_rmt_parse(p,n,&i)==ATARI8_RMT_UNSUPPORTED);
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
