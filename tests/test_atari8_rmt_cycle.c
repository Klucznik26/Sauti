#include "../src/decoders/retro/atari8/atari8_rmt_cycle.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static size_t fixture(uint8_t *f)
{
    uint8_t *m=f+6;
    memset(f,0,6+0x33);
    f[0]=f[1]=0xff; f[3]=f[5]=0x40; f[4]=0x32;
    memcpy(m,"RMT4",4); m[4]=64; m[5]=4; m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x12; m[11]=0x40;
    m[12]=0x13; m[13]=0x40; m[14]=0x2b; m[15]=0x40;
    m[0x10]=0x14; m[0x11]=0x40; m[0x12]=0x27; m[0x13]=0x40;
    m[0x14]=12; m[0x15]=12; m[0x16]=16; m[0x17]=13;
    m[0x21]=m[0x24]=0xff; m[0x22]=m[0x25]=0x1a;
    m[0x23]=60; m[0x26]=100; m[0x27]=0xc0; m[0x28]=3;
    m[0x29]=0x3e; m[0x2a]=63;
    memset(m+0x2b,0xff,4); m[0x2b]=0;
    m[0x2f]=0xfe; m[0x31]=0x2b; m[0x32]=0x40;
    return 6+0x33;
}

int main(int argc, char **argv)
{
    uint8_t data[128];
    size_t size=fixture(data);
    Atari8RmtInfo info;
    Atari8RmtCycle cycle, before={1,2,3,4};
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,64,&cycle)==ATARI8_RMT_OK);
    CHECK(cycle.intro_rows==0 && cycle.loop_rows==64 && cycle.intro_ticks==0 && cycle.loop_ticks==256);
    cycle=before;
    CHECK(atari8_rmt_analyze_cycle(&info,0,1,&cycle)==ATARI8_RMT_LIMIT &&
          memcmp(&cycle,&before,sizeof(cycle))==0);
    CHECK(atari8_rmt_analyze_cycle(&info,0,0,&cycle)==ATARI8_RMT_BAD_FORMAT);
    data[6+6]=4; /* four calls per video frame */
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,64,&cycle)==ATARI8_RMT_OK && cycle.loop_ticks==1024);
    data[6+6]=8;
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,64,&cycle)==ATARI8_RMT_OK && cycle.loop_ticks==2048);
    data[6+6]=4;
    data[6+5]=0;
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,64,&cycle)==ATARI8_RMT_OK &&
          cycle.loop_ticks==64u*256u*4u);
    data[6+5]=4;
    data[6+0x27]=0x3f; data[6+0x28]=7; data[6+0x2a]=64; /* tempo change in row zero */
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,128,&cycle)==ATARI8_RMT_OK &&
          cycle.intro_rows==1 && cycle.intro_ticks==28 &&
          cycle.loop_rows==64 && cycle.loop_ticks==64u*7u*4u);
    data[6+0x28]=0;
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,128,&cycle)==ATARI8_RMT_OK &&
          cycle.intro_rows==1 && cycle.intro_ticks==256u*4u &&
          cycle.loop_rows==64 && cycle.loop_ticks==64u*256u*4u);
    /* A zero track-length byte denotes 256 rows, including a maximum
     * extended pause, rather than an empty pattern. */
    fixture(data); data[6+4]=0; data[6+0x2a]=255;
    memset(data+6+0x2b,0,4); /* all channels have a track */
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK && info.track_length==256);
    CHECK(atari8_rmt_analyze_cycle(&info,0,256,&cycle)==ATARI8_RMT_OK &&
          cycle.intro_rows==0 && cycle.loop_rows==256 && cycle.loop_ticks==1024);
    /* Initially empty channels retain their zero-page index over repeated
     * patterns; cycle analysis must not treat the first return as a loop. */
    memset(data+6+0x2c,0xff,3);
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,30000,&cycle)==ATARI8_RMT_OK &&
          cycle.intro_rows==102u*256u && cycle.loop_rows==256 && cycle.loop_ticks==1024);
    fixture(data); data[4]=0x37; size=6u+0x38u;
    { static const uint8_t sequence[]={0xfe,0,0x30,0x40,0xff,
                                       0,0xff,0xff,0xff,0xfe,0,0x30,0x40};
      memcpy(data+6+0x2b,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_analyze_cycle(&info,0,64,&cycle)==ATARI8_RMT_OK &&
          cycle.intro_rows==0 && cycle.loop_rows==64 && cycle.loop_ticks==256);
    size=fixture(data); data[6+5]=4;
    data[6+0x2b]=0xfe; data[6+0x2c]=0; data[6+0x2d]=0x2b; data[6+0x2e]=0x40;
    CHECK(atari8_rmt_parse(data,size,&info)==ATARI8_RMT_OK);
    cycle=before;
    CHECK(atari8_rmt_analyze_cycle(&info,0,128,&cycle)==ATARI8_RMT_BAD_FORMAT &&
          memcmp(&cycle,&before,sizeof(cycle))==0);
    CHECK(argc<=2);
    if (argc==2) {
        FILE *f=fopen(argv[1],"rb");
        CHECK(f && fseek(f,0,SEEK_END)==0);
        long len=ftell(f);
        CHECK(len>0 && len<8*1024*1024 && fseek(f,0,SEEK_SET)==0);
        uint8_t *bytes=malloc((size_t)len);
        CHECK(bytes && fread(bytes,1,(size_t)len,f)==(size_t)len && fclose(f)==0);
        CHECK(atari8_rmt_parse(bytes,(size_t)len,&info)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_analyze_cycle(&info,0,1000000,&cycle)==ATARI8_RMT_OK);
        printf("intro rows=%" PRIu64 " ticks=%" PRIu64 "; loop rows=%" PRIu64 " ticks=%" PRIu64 "\n",
               cycle.intro_rows,cycle.intro_ticks,cycle.loop_rows,cycle.loop_ticks);
        free(bytes);
    }
    puts("PASS: bounded RMT sequencer-cycle analysis");
    return 0;
}
