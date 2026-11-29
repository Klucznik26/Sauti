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
    printf("PASS: %s (%u channels, %zu tracks)\n",path,info.channels,info.track_count);
    free(data);
}

int main(int argc, char **argv)
{
    uint8_t p[128];
    Atari8RmtInfo i;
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
