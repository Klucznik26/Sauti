#include "../src/decoders/retro/atari8/atari8_rmt_stream.h"
#include "rmt_fault_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static size_t fixture(uint8_t *f, bool stereo)
{
    uint8_t *m=f+6;
    size_t length=6u+(stereo ? 0x37u : 0x33u), jump=stereo ? 0x33u : 0x2fu;
    memset(f,0,length);
    f[0]=f[1]=0xff; f[3]=0x40; f[4]=stereo ? 0x36 : 0x32; f[5]=0x40;
    memcpy(m,stereo ? "RMT8" : "RMT4",4);
    m[4]=64; m[5]=4; m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x12; m[11]=0x40;
    m[12]=0x13; m[13]=0x40; m[14]=0x2b; m[15]=0x40;
    m[0x10]=0x14; m[0x11]=0x40; m[0x12]=0x27; m[0x13]=0x40;
    m[0x14]=12; m[0x15]=12; m[0x16]=16; m[0x17]=13;
    m[0x21]=m[0x24]=0xff; m[0x22]=m[0x25]=0x1a;
    m[0x23]=60; m[0x26]=100; m[0x27]=0xc0; m[0x28]=3;
    m[0x29]=0x3e; m[0x2a]=63;
    memset(m+0x2b,0xff,stereo ? 8u : 4u); m[0x2b]=0;
    if (stereo) m[0x2f]=0;
    m[jump]=0xfe; m[jump+2]=0x2b; m[jump+3]=0x40;
    return length;
}

static void exercise(bool stereo)
{
    uint8_t data[128];
    size_t n=fixture(data,stereo), produced;
    int16_t reference[3000][2], sample[3000][2];
    Atari8RmtStream *a=NULL, *b=NULL;
    CHECK(atari8_rmt_stream_open(&a,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_info(a)->channels==(stereo ? 8u : 4u));
    memset(data,0,n); /* both streams own independent source bytes */
    CHECK(atari8_rmt_stream_read(a,reference,3000,&produced)==ATARI8_RMT_OK && produced==3000);
    size_t pos=0;
    while (pos<3000) {
        size_t count=3000-pos<137 ? 3000-pos : 137;
        CHECK(atari8_rmt_stream_read(b,sample+pos,count,&produced)==ATARI8_RMT_OK && produced==count);
        pos+=count;
    }
    CHECK(memcmp(reference,sample,sizeof(reference))==0 && atari8_rmt_stream_tell(b)==3000);
    CHECK(atari8_rmt_stream_seek(b,123)==ATARI8_RMT_OK && atari8_rmt_stream_tell(b)==123);
    CHECK(atari8_rmt_stream_read(b,sample,500,&produced)==ATARI8_RMT_OK && produced==500 &&
          memcmp(sample,reference+123,500*sizeof(sample[0]))==0);
    CHECK(atari8_rmt_stream_seek(b,2700)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(b,sample,200,&produced)==ATARI8_RMT_OK &&
          memcmp(sample,reference+2700,200*sizeof(sample[0]))==0);
    CHECK(atari8_rmt_stream_read(b,NULL,0,&produced)==ATARI8_RMT_OK && produced==0);
    CHECK(atari8_rmt_stream_read(b,NULL,1,&produced)==ATARI8_RMT_BAD_FORMAT && produced==0);
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static void wrapped_track_seek(bool stereo)
{
    uint8_t data[400], *m=data+6;
    const size_t sequence=0x27u+256u, length=6u+sequence+(stereo ? 12u : 8u);
    const uint32_t rate=8000;
    const size_t total=22000, seek_to=20390;
    int16_t (*reference)[2]=malloc(total*sizeof(*reference));
    int16_t actual[500][2]; size_t got; uint64_t frames;
    Atari8RmtStream *stream=NULL;
    CHECK(reference);
    fixture(data,stereo);
    data[4]=(uint8_t)((0x4000u+length-7u)&255u);
    data[5]=(uint8_t)((0x4000u+length-7u)>>8);
    m[4]=0; m[5]=1; m[6]=1;
    m[14]=(uint8_t)(0x4000u+sequence); m[15]=(uint8_t)((0x4000u+sequence)>>8);
    m[0x22]=m[0x25]=0x0a; m[0x23]=m[0x26]=0;
    for (unsigned i=0;i<128;++i) {
        m[0x27+2u*i]=(uint8_t)(0xc0u|(i%61u));
        m[0x28+2u*i]=3;
    }
    memset(m+sequence,0,stereo ? 8u : 4u);
    size_t jump=sequence+(stereo ? 8u : 4u);
    m[jump]=0xfe; m[jump+1]=0; m[jump+2]=m[14]; m[jump+3]=m[15];
    CHECK(atari8_rmt_stream_open(&stream,data,length,0,rate,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_cycle_limit(stream,1,256)==ATARI8_RMT_OK &&
          atari8_rmt_stream_length(stream,&frames) &&
          frames==(uint64_t)256u*312u*114u*rate/1773447u);
    CHECK(atari8_rmt_stream_read(stream,reference,total,&got)==ATARI8_RMT_OK && got==total);
    CHECK(atari8_rmt_stream_seek(stream,seek_to)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,actual,500,&got)==ATARI8_RMT_OK && got==500 &&
          !memcmp(actual,reference+seek_to,sizeof(actual)));
    atari8_rmt_stream_close(stream);
    free(reference);
}

static void declared_duration_test(void)
{
    uint8_t data[128]; size_t n=fixture(data,false),got;
    int16_t frames[50][2]; uint64_t length;
    Atari8RmtStream *stream=NULL;
    CHECK(atari8_rmt_stream_open(&stream,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_duration(stream,1)==ATARI8_RMT_OK &&
          atari8_rmt_stream_length(stream,&length) && length==48);
    CHECK(atari8_rmt_stream_read(stream,frames,50,&got)==ATARI8_RMT_EOF && got==48);
    CHECK(atari8_rmt_stream_set_duration(stream,0)==ATARI8_RMT_BAD_FORMAT &&
          atari8_rmt_stream_length(stream,&length) && length==48);
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_duration(stream,0)==ATARI8_RMT_OK &&
          atari8_rmt_stream_read(stream,frames,1,&got)==ATARI8_RMT_EOF && got==0);
    atari8_rmt_stream_close(stream);
}

static void tempo_cycle_duration(void)
{
    uint8_t data[128], *m=data+6; Atari8RmtStream *limited=NULL,*full=NULL;
    int16_t expected[1600][2],actual[1600][2]; size_t got;
    uint64_t length; fixture(data,false); data[4]=0x38;
    m[4]=2; m[5]=3; m[14]=0x31;
    { static const uint8_t track[]={0x3f,2,0xd8,3,0x3f,5,0xde,3,0xbf,0};
      static const uint8_t sequence[]={0,255,255,255,0xfe,0,0x31,0x40};
      memcpy(m+0x27,track,sizeof(track)); memcpy(m+0x31,sequence,sizeof(sequence)); }
    CHECK(atari8_rmt_stream_open(&limited,data,6u+0x39u,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&full,data,6u+0x39u,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_cycle_limit(limited,1,16)==ATARI8_RMT_OK);
    /* Initial tempo 3 changes to 2 on row one, then to 5 on row two.
     * The repeated scheduler state is after row one: 2 + (5 + 2). */
    CHECK(atari8_rmt_stream_length(limited,&length) &&
          length==(uint64_t)9u*312u*114u*8000u/1773447u && length<1600u);
    CHECK(atari8_rmt_stream_read(full,expected,(size_t)length,&got)==ATARI8_RMT_OK && got==length);
    CHECK(atari8_rmt_stream_read(limited,actual,(size_t)length+1u,&got)==ATARI8_RMT_EOF && got==length &&
          !memcmp(expected,actual,(size_t)length*sizeof(*actual)));
    CHECK(atari8_rmt_stream_seek(limited,length-32u)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(limited,actual,32,&got)==ATARI8_RMT_OK && got==32 &&
          !memcmp(expected+length-32u,actual,32u*sizeof(*actual)));
    atari8_rmt_stream_close(limited); atari8_rmt_stream_close(full);
}

static void failures(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false), produced;
    int16_t frames[5000][2];
    Atari8RmtStream *a=NULL;
    data[6+0x29]=0x3f; data[6+0x2a]=0; /* command followed by invalid track data */
    CHECK(atari8_rmt_stream_open(&a,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(a,5000)==ATARI8_RMT_BAD_FORMAT && atari8_rmt_stream_tell(a)==0);
    CHECK(atari8_rmt_stream_read(a,frames,5000,&produced)==ATARI8_RMT_BAD_FORMAT &&
          produced>0 && produced<5000 && atari8_rmt_stream_tell(a)==produced);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK);
    atari8_rmt_stream_close(a);
    a=(Atari8RmtStream *)data;
    CHECK(atari8_rmt_stream_open(&a,NULL,0,0,48000,false)==ATARI8_RMT_BAD_FORMAT && a==NULL);
    CHECK(atari8_rmt_stream_open(NULL,data,n,0,48000,false)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_seek(NULL,0)==ATARI8_RMT_BAD_FORMAT);
}

static void checkpoints(bool stereo, bool effects)
{
    const size_t total=160128;
    uint8_t data[128];
    size_t n=fixture(data,stereo), produced;
    int16_t (*reference)[2]=malloc(total*sizeof(*reference));
    int16_t out[64][2];
    Atari8RmtStream *stream=NULL;
    Atari8RmtTuning tuning={0};
    CHECK(reference!=NULL);
    data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    if (effects) {
        static const uint8_t instrument[]={
            0x0c,0x0c,0x10,0x0d,0x36,0x02,0x0f,0x10,0x01,0x01,
            0x66,0x00,0x38,0xa0,0xe7,0x6e,0x5f,0x96,0x1b
        };
        CHECK(stereo);
        memcpy(data+6+0x14,instrument,sizeof(instrument));
        data[6+0x27]=0xd8;
        data[6+0x2b]=data[6+0x2f]=0xff;
        data[6+0x2c]=data[6+0x30]=0;
    }
    tuning.present=ATARI8_RMT_TUNING_PURE; tuning.pure[0]=42;
    CHECK(atari8_rmt_stream_open(&stream,data,n,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_tuning(stream,&tuning)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,reference,total,&produced)==ATARI8_RMT_OK && produced==total);
    if (!stereo && !effects) {
        Atari8RmtStream *seek_only=NULL;
        CHECK(atari8_rmt_stream_open(&seek_only,data,n,0,8000,false)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_stream_set_tuning(seek_only,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_stream_seek(seek_only,160005)==ATARI8_RMT_OK &&
              atari8_rmt_stream_last_seek_replayed(seek_only)==160005);
        CHECK(atari8_rmt_stream_seek(seek_only,80017)==ATARI8_RMT_OK &&
              atari8_rmt_stream_last_seek_replayed(seek_only)==17);
        CHECK(atari8_rmt_stream_read(seek_only,out,64,&produced)==ATARI8_RMT_OK &&
              !memcmp(out,reference+80017,sizeof(out)));
        atari8_rmt_stream_close(seek_only);
    }
    CHECK(atari8_rmt_stream_seek(stream,80017)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==17);
    CHECK(atari8_rmt_stream_read(stream,out,64,&produced)==ATARI8_RMT_OK &&
          memcmp(out,reference+80017,sizeof(out))==0);
    CHECK(atari8_rmt_stream_seek(stream,160005)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==5);
    CHECK(atari8_rmt_stream_read(stream,out,64,&produced)==ATARI8_RMT_OK &&
          memcmp(out,reference+160005,sizeof(out))==0);
    CHECK(atari8_rmt_stream_seek(stream,123)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==123);
    CHECK(atari8_rmt_stream_read(stream,out,64,&produced)==ATARI8_RMT_OK &&
          memcmp(out,reference+123,sizeof(out))==0);
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK &&
          atari8_rmt_stream_set_tuning(stream,NULL)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(stream,80017)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==80017);
    atari8_rmt_stream_close(stream);
    free(reference);
}

static void failed_seek_checkpoints(void)
{
    uint8_t data[128]; size_t n=fixture(data,false),got;
    int16_t expected[64][2],actual[64][2];
    Atari8RmtStream *seeking=NULL,*reference=NULL;
    data[6+4]=0; /* 256 rows */
    data[6+0x2a]=253; /* eventually reads past the short track */
    CHECK(atari8_rmt_stream_open(&seeking,data,n,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&reference,data,n,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(seeking,170000)==ATARI8_RMT_BAD_FORMAT &&
          atari8_rmt_stream_tell(seeking)==0 && atari8_rmt_stream_last_seek_replayed(seeking)==0);
    CHECK(atari8_rmt_stream_seek(seeking,80017)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(seeking)==17);
    CHECK(atari8_rmt_stream_seek(reference,80017)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(seeking,actual,64,&got)==ATARI8_RMT_OK && got==64);
    CHECK(atari8_rmt_stream_read(reference,expected,64,&got)==ATARI8_RMT_OK && got==64 &&
          !memcmp(actual,expected,sizeof(actual)));
    atari8_rmt_stream_close(seeking);
    atari8_rmt_stream_close(reference);
}

static void fractional_checkpoints(bool ntsc, unsigned speed, bool timed, bool skctl, bool init_frame)
{
    uint8_t data[128]; size_t n=fixture(data,false), got;
    int16_t (*reference)[2]=malloc(80100u*sizeof(*reference));
    int16_t replay[64][2]; Atari8RmtStream *stream=NULL;
    CHECK(reference!=NULL);
    data[12]=(uint8_t)speed;
    CHECK(atari8_rmt_stream_open(&stream,data,n,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_timed_writes(stream,timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_startup(stream,skctl,init_frame)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,reference,80100,&got)==ATARI8_RMT_OK && got==80100);
    CHECK(atari8_rmt_stream_set_skctl_init(stream,!skctl)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_set_startup(stream,skctl,!init_frame)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_set_timed_writes(stream,!timed)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_seek(stream,80017)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==17);
    CHECK(atari8_rmt_stream_read(stream,replay,64,&got)==ATARI8_RMT_OK && got==64 &&
          !memcmp(replay,reference+80017,sizeof(replay)));
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,replay,64,&got)==ATARI8_RMT_OK && got==64 &&
          !memcmp(replay,reference,sizeof(replay)));
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    if (init_frame) CHECK(atari8_rmt_stream_set_startup(stream,skctl,false)==ATARI8_RMT_OK);
    else if (skctl) CHECK(atari8_rmt_stream_set_skctl_init(stream,false)==ATARI8_RMT_OK);
    else CHECK(atari8_rmt_stream_set_timed_writes(stream,!timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(stream,80017)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==80017);
    atari8_rmt_stream_close(stream); free(reference);
}

static void cycle_limit(bool stereo, bool ntsc, unsigned speed)
{
    uint8_t data[128];
    size_t size=fixture(data,stereo), produced;
    uint64_t length=999, expected;
    uint32_t clock=ntsc ? 3579545u : 1773447u;
    int16_t full[2000][2], finite[2000][2];
    Atari8RmtStream *a=NULL, *b=NULL;
    data[6+4]=1; data[6+6]=(uint8_t)speed;
    CHECK(atari8_rmt_stream_open(&a,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_cycle_limit(b,0,8)==ATARI8_RMT_OK &&
          atari8_rmt_stream_length(b,&length) && length==0);
    CHECK(atari8_rmt_stream_read(b,full,1,&produced)==ATARI8_RMT_EOF && produced==0);
    atari8_rmt_stream_clear_limit(b); length=999;
    CHECK(!atari8_rmt_stream_length(a,&length) && length==999);
    CHECK(atari8_rmt_stream_set_cycle_limit(a,2,8)==ATARI8_RMT_OK);
    expected=(uint64_t)2u*4u*(ntsc ? 262u : 312u)*114u*8000u*(ntsc ? 2u : 1u)/clock;
    CHECK(atari8_rmt_stream_length(a,&length) && length==expected && length<2000);
    CHECK(atari8_rmt_stream_set_cycle_limit(a,1,0)==ATARI8_RMT_BAD_FORMAT &&
          atari8_rmt_stream_length(a,&length) && length==expected);
    CHECK(atari8_rmt_stream_read(b,full,(size_t)length,&produced)==ATARI8_RMT_OK && produced==length);
    CHECK(atari8_rmt_stream_read(a,finite,(size_t)length+1u,&produced)==ATARI8_RMT_EOF &&
          produced==length && memcmp(full,finite,(size_t)length*sizeof(full[0]))==0);
    CHECK(atari8_rmt_stream_tell(a)==length);
    CHECK(atari8_rmt_stream_read(a,finite,1,&produced)==ATARI8_RMT_EOF && produced==0);
    CHECK(atari8_rmt_stream_seek(a,length+1)==ATARI8_RMT_BAD_FORMAT && atari8_rmt_stream_tell(a)==length);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(a,finite,(size_t)length,&produced)==ATARI8_RMT_OK && produced==length);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK && atari8_rmt_stream_seek(a,length)==ATARI8_RMT_OK &&
          atari8_rmt_stream_read(a,finite,1,&produced)==ATARI8_RMT_EOF && produced==0);
    CHECK(atari8_rmt_stream_set_cycle_limit(a,0,8)==ATARI8_RMT_BAD_FORMAT &&
          atari8_rmt_stream_length(a,&length) && length==expected);
    atari8_rmt_stream_clear_limit(a);
    CHECK(!atari8_rmt_stream_length(a,&length));
    CHECK(atari8_rmt_stream_read(a,finite,1,&produced)==ATARI8_RMT_OK && produced==1);
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static void control_cycle_limit(bool stereo, bool ntsc, unsigned speed, bool timed)
{
    uint8_t data[128];
    size_t size=fixture(data,stereo), produced;
    uint64_t length, expected, ticks=1u+8u*speed;
    uint64_t frame_cycles=(ntsc ? 262u : 312u)*114u;
    uint64_t cycles=ticks*(frame_cycles/speed)+(ticks*(frame_cycles%speed))/speed;
    uint32_t clock=ntsc ? 3579545u : 1773447u;
    int16_t full[2000][2], finite[2000][2];
    Atari8RmtStream *a=NULL, *b=NULL;
    Atari8RmtControlCycle cycle={77,88};
    data[6+4]=1; data[6+6]=(uint8_t)speed;
    CHECK(atari8_rmt_stream_open(&a,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    if (stereo) {
        Atari8RmtTuning tuning={0};
        tuning.present=ATARI8_RMT_TUNING_PURE;
        for (unsigned i=0;i<61u;++i) tuning.pure[i]=(uint8_t)(3u*i);
        CHECK(atari8_rmt_stream_set_tuning(a,&tuning)==ATARI8_RMT_OK);
        CHECK(atari8_rmt_stream_set_tuning(b,&tuning)==ATARI8_RMT_OK);
    }
    CHECK(atari8_rmt_stream_set_timed_writes(a,timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_timed_writes(b,timed)==ATARI8_RMT_OK);
    CHECK(!atari8_rmt_stream_control_cycle(a,&cycle) && cycle.intro_ticks==77 && cycle.loop_ticks==88);
    CHECK(atari8_rmt_stream_set_control_cycle_limit(a,2,1024)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_control_cycle(a,&cycle) && cycle.intro_ticks==1 && cycle.loop_ticks==4u*speed);
    expected=cycles*8000u*(ntsc ? 2u : 1u)/clock;
    CHECK(atari8_rmt_stream_length(a,&length) && length==expected && length<2000);
    CHECK(atari8_rmt_stream_set_control_cycle_limit(a,2,1)==ATARI8_RMT_LIMIT &&
          atari8_rmt_stream_length(a,&length) && length==expected);
    CHECK(atari8_rmt_stream_read(b,full,(size_t)length,&produced)==ATARI8_RMT_OK && produced==length);
    CHECK(atari8_rmt_stream_read(a,finite,(size_t)length+1u,&produced)==ATARI8_RMT_EOF &&
          produced==length && !memcmp(full,finite,(size_t)length*sizeof(full[0])));
    atari8_rmt_stream_clear_limit(a);
    CHECK(!atari8_rmt_stream_control_cycle(a,&cycle));
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static void fractional_cycle_length(bool ntsc, unsigned speed)
{
    uint8_t data[128]; size_t size=fixture(data,false);
    Atari8RmtStream *stream=NULL; uint64_t length;
    unsigned clock=ntsc ? 3579545u : 1773447u;
    uint64_t expected=(uint64_t)64u*4u*(ntsc ? 262u : 312u)*114u*48000u*(ntsc ? 2u : 1u)/clock;
    data[12]=(uint8_t)speed;
    CHECK(atari8_rmt_stream_open(&stream,data,size,0,48000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_cycle_limit(stream,1,128)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_length(stream,&length) && length==expected);
    CHECK(atari8_rmt_stream_set_cycle_limit(stream,10000u,128)==ATARI8_RMT_OK);
    expected=(uint64_t)64u*4u*(ntsc ? 262u : 312u)*114u*48000u*
             (ntsc ? 2u : 1u)*10000u/clock;
    CHECK(atari8_rmt_stream_length(stream,&length) && length==expected);
    atari8_rmt_stream_close(stream);
}

typedef struct { unsigned calls, frees, fail_at; } AllocatorTest;
static void *test_alloc(void *user, size_t size)
{
    AllocatorTest *a=user;
    ++a->calls;
    return a->calls==a->fail_at ? NULL : malloc(size);
}
static void test_free(void *user, void *ptr)
{
    AllocatorTest *a=user;
    CHECK(ptr!=NULL);
    ++a->frees;
    free(ptr);
}

static void allocator_test(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false), produced;
    int16_t output[512][2];
    Atari8RmtStream *stream=NULL;
    AllocatorTest context={0,0,1};
    Atari8RmtAllocator allocator={&context,test_alloc,test_free};
    CHECK(atari8_rmt_stream_open_alloc(&stream,data,n,0,8000,false,&allocator)==ATARI8_RMT_RUNTIME &&
          stream==NULL && context.frees==0);
    context=(AllocatorTest){0,0,2};
    CHECK(atari8_rmt_stream_open_alloc(&stream,data,n,0,8000,false,&allocator)==ATARI8_RMT_RUNTIME &&
          stream==NULL && context.frees==1);
    context=(AllocatorTest){0,0,3}; /* optional first checkpoint allocation fails */
    CHECK(atari8_rmt_stream_open_alloc(&stream,data,n,0,8000,false,&allocator)==ATARI8_RMT_OK);
    Atari8RmtStream *reference=NULL; int16_t expected[512][2];
    CHECK(atari8_rmt_stream_open(&reference,data,n,0,8000,false)==ATARI8_RMT_OK);
    for (unsigned i=0;i<157;++i) {
        CHECK(atari8_rmt_stream_read(stream,output,512,&produced)==ATARI8_RMT_OK && produced==512);
        CHECK(atari8_rmt_stream_read(reference,expected,512,&produced)==ATARI8_RMT_OK && produced==512 && !memcmp(output,expected,sizeof output));
    }
    CHECK(context.calls==3 && atari8_rmt_stream_seek(stream,80001)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==80001);
    CHECK(context.calls==4 && atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK &&
          atari8_rmt_stream_seek(stream,80002)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==2);
    CHECK(atari8_rmt_stream_seek(reference,80002)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,output,512,&produced)==ATARI8_RMT_OK && produced==512);
    CHECK(atari8_rmt_stream_read(reference,expected,512,&produced)==ATARI8_RMT_OK && produced==512 && !memcmp(output,expected,sizeof output));
    atari8_rmt_stream_close(reference);
    atari8_rmt_stream_close(stream);
    CHECK(context.frees==3);
    context=(AllocatorTest){0,0,0};
    CHECK(atari8_rmt_stream_open_alloc(&stream,data,n,0,8000,false,&allocator)==ATARI8_RMT_OK);
    for (unsigned i=0;i<157;++i)
        CHECK(atari8_rmt_stream_read(stream,output,512,&produced)==ATARI8_RMT_OK);
    CHECK(context.calls==3 && atari8_rmt_stream_seek(stream,80001)==ATARI8_RMT_OK &&
          atari8_rmt_stream_last_seek_replayed(stream)==1);
    atari8_rmt_stream_close(stream);
    CHECK(context.frees==3);
}

static void custom_tuning_test(void)
{
    uint8_t data[128];
    size_t n=fixture(data,false), got;
    int16_t custom[2048][2], repeated[2048][2], normal[2048][2];
    Atari8RmtTuning tuning={0};
    Atari8RmtStream *a=NULL, *b=NULL;
    data[6+0x27]=0xd8; data[6+0x22]=data[6+0x25]=0x0a;
    data[6+0x23]=data[6+0x26]=0;
    tuning.present=ATARI8_RMT_TUNING_PURE; tuning.pure[24]=4;
    CHECK(atari8_rmt_stream_open(&a,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,n,0,48000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_tuning(a,&tuning)==ATARI8_RMT_OK);
    tuning.pure[24]=90; /* stream owns its table */
    CHECK(atari8_rmt_stream_read(a,custom,2048,&got)==ATARI8_RMT_OK && got==2048);
    CHECK(atari8_rmt_stream_set_tuning(a,&tuning)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_read(b,normal,2048,&got)==ATARI8_RMT_OK &&
          memcmp(custom,normal,sizeof(custom))!=0);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(a,repeated,2048,&got)==ATARI8_RMT_OK &&
          memcmp(custom,repeated,sizeof(custom))==0);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK && atari8_rmt_stream_set_tuning(a,NULL)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(a,repeated,2048,&got)==ATARI8_RMT_OK &&
          memcmp(normal,repeated,sizeof(normal))==0);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK);
    tuning.present=ATARI8_RMT_TUNING_ALL+1u;
    CHECK(atari8_rmt_stream_set_tuning(a,&tuning)==ATARI8_RMT_BAD_FORMAT);
    tuning.present=ATARI8_RMT_TUNING_DISPATCH; tuning.dispatch[0]=0x50;
    CHECK(atari8_rmt_stream_set_tuning(a,&tuning)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_read(a,repeated,2048,&got)==ATARI8_RMT_OK &&
          memcmp(normal,repeated,sizeof(normal))==0);
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static void fastplay_checkpoint_test(void)
{
    uint8_t data[128]; size_t n=fixture(data,false),got;
    Atari8RmtStream *a=NULL,*b=NULL;
    int16_t block[256][2], expected[256][2];
    CHECK(atari8_rmt_stream_open(&a,data,n,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,n,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_fastplay(a,0)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_set_fastplay(a,100)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_fastplay(b,112)==ATARI8_RMT_OK);
    for (unsigned i=0;i<313u;++i)
        CHECK(atari8_rmt_stream_read(a,block,256,&got)==ATARI8_RMT_OK && got==256);
    CHECK(atari8_rmt_stream_set_fastplay(a,112)==ATARI8_RMT_BAD_FORMAT);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_fastplay(a,112)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(a,80001)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_last_seek_replayed(a)==80001);
    CHECK(atari8_rmt_stream_seek(b,80001)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(a,block,256,&got)==ATARI8_RMT_OK && got==256);
    CHECK(atari8_rmt_stream_read(b,expected,256,&got)==ATARI8_RMT_OK && got==256);
    CHECK(!memcmp(block,expected,sizeof(block)));
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static int cancel_replay(void *opaque)
{
    unsigned *polls=opaque;
    return --*polls==0;
}

static void interrupted_seek(bool stereo, bool ntsc, bool timed)
{
    uint8_t data[128]; size_t size=fixture(data,stereo),got;
    int16_t actual[32][2],expected[32][2];
    Atari8RmtStream *a=NULL,*b=NULL;
    CHECK(atari8_rmt_stream_open(&a,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_timed_writes(a,timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_timed_writes(b,timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(a,5000)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(b,5000)==ATARI8_RMT_OK);
    for (unsigned i=0;i<2;++i) {
        unsigned polls=3;
        CHECK(atari8_rmt_stream_seek_interruptible(a,i?4000:10000,cancel_replay,&polls)==ATARI8_RMT_LIMIT);
        CHECK(!polls && atari8_rmt_stream_tell(a)==5000+32*i && atari8_rmt_stream_last_seek_replayed(a)==5000);
        CHECK(atari8_rmt_stream_read(a,actual,32,&got)==ATARI8_RMT_OK && got==32);
        CHECK(atari8_rmt_stream_read(b,expected,32,&got)==ATARI8_RMT_OK && got==32 && !memcmp(actual,expected,sizeof actual));
    }
    unsigned polls=3;
    CHECK(atari8_rmt_stream_seek_interruptible(a,6000,cancel_replay,&polls)==ATARI8_RMT_OK);
    CHECK(polls==2 && atari8_rmt_stream_seek(b,6000)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(a,actual,32,&got)==ATARI8_RMT_OK && got==32);
    CHECK(atari8_rmt_stream_read(b,expected,32,&got)==ATARI8_RMT_OK && got==32 && !memcmp(actual,expected,sizeof actual));
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static void seek_limit_test(void)
{
    uint8_t data[128]; size_t size=fixture(data,false),got;
    int16_t actual[32][2],expected[32][2]; Atari8RmtStream *a=NULL,*b=NULL;
    CHECK(atari8_rmt_stream_open(&a,data,size,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&b,data,size,0,8000,false)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(a,100)==ATARI8_RMT_OK && atari8_rmt_stream_last_seek_replayed(a)==100);
    CHECK(atari8_rmt_stream_seek(b,100)==ATARI8_RMT_OK);
    atari8_rmt_stream_set_seek_limit(a,128);
    CHECK(atari8_rmt_stream_seek(a,129)==ATARI8_RMT_LIMIT && atari8_rmt_stream_tell(a)==100 && atari8_rmt_stream_last_seek_replayed(a)==100);
    CHECK(atari8_rmt_stream_read(a,actual,32,&got)==ATARI8_RMT_OK && got==32);
    CHECK(atari8_rmt_stream_read(b,expected,32,&got)==ATARI8_RMT_OK && got==32 && !memcmp(actual,expected,sizeof actual));
    CHECK(atari8_rmt_stream_seek(a,128)==ATARI8_RMT_OK);
    atari8_rmt_stream_set_seek_limit(a,0);
    CHECK(atari8_rmt_stream_seek(a,1)==ATARI8_RMT_LIMIT && atari8_rmt_stream_tell(a)==128);
    CHECK(atari8_rmt_stream_seek(a,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_duration(a,1)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_seek(a,9)==ATARI8_RMT_BAD_FORMAT);
    atari8_rmt_stream_clear_limit(a);
    atari8_rmt_stream_set_seek_limit(a,UINT64_MAX);
    CHECK(atari8_rmt_stream_seek(a,80001)==ATARI8_RMT_OK && atari8_rmt_stream_last_seek_replayed(a)==80001);
    uint64_t replayed=atari8_rmt_stream_last_seek_replayed(a);
    atari8_rmt_stream_set_seek_limit(a,80000);
    CHECK(atari8_rmt_stream_seek(a,80001)==ATARI8_RMT_LIMIT && atari8_rmt_stream_tell(a)==80001 && atari8_rmt_stream_last_seek_replayed(a)==replayed);
    CHECK(atari8_rmt_stream_seek(a,80000)==ATARI8_RMT_OK && atari8_rmt_stream_last_seek_replayed(a)==0);
    atari8_rmt_stream_close(a); atari8_rmt_stream_close(b);
}

static void reset_before_first_pcm(bool stereo,bool ntsc,bool timed)
{
    uint8_t data[128]; size_t size=rmt_fault_fixture(data,stereo),got;
    Atari8RmtStream *stream=NULL,*reference=NULL; int16_t pcm[32][2],expected[32][2];
    CHECK(atari8_rmt_stream_open(&stream,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_fastplay(stream,1)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(stream,pcm,1,&got)==ATARI8_RMT_UNSUPPORTED && got==0 && atari8_rmt_stream_tell(stream)==0);
    CHECK(atari8_rmt_stream_seek(stream,0)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_fastplay(stream,312)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_timed_writes(stream,timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_open(&reference,data,size,0,8000,ntsc)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_fastplay(reference,312)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_set_timed_writes(reference,timed)==ATARI8_RMT_OK);
    CHECK(atari8_rmt_stream_read(reference,expected,32,&got)==ATARI8_RMT_OK && got==32);
    CHECK(atari8_rmt_stream_read(stream,pcm,32,&got)==ATARI8_RMT_OK && got==32 && !memcmp(pcm,expected,sizeof pcm));
    atari8_rmt_stream_close(stream); atari8_rmt_stream_close(reference);
}

int main(void)
{
    for (unsigned s=0;s<2;++s) for (unsigned n=0;n<2;++n) for (unsigned t=0;t<2;++t)
    {
        reset_before_first_pcm(s!=0,n!=0,t!=0);
        interrupted_seek(s!=0,n!=0,t!=0);
    }
    seek_limit_test();
    exercise(false); exercise(true); wrapped_track_seek(false); wrapped_track_seek(true);
    declared_duration_test(); tempo_cycle_duration(); failures();
    checkpoints(false,false); checkpoints(true,false); checkpoints(true,true);
    failed_seek_checkpoints();
    fractional_checkpoints(false,5,false,false,false); fractional_checkpoints(true,8,true,false,false);
    fractional_checkpoints(false,7,true,true,false); fractional_checkpoints(true,5,false,true,false);
    fractional_checkpoints(false,7,true,true,true); fractional_checkpoints(true,5,true,false,true);
    for (unsigned speed=1;speed<=8;++speed) {
        cycle_limit(false,false,speed); cycle_limit(true,true,speed);
        fractional_cycle_length(false,speed); fractional_cycle_length(true,speed);
    }
    control_cycle_limit(false,false,1,false); control_cycle_limit(true,true,1,true);
    control_cycle_limit(false,false,5,true); control_cycle_limit(true,true,7,false);
    allocator_test();
    custom_tuning_test(); fastplay_checkpoint_test();
    puts("PASS: experimental RMT owned stream and transactional seek");
    return 0;
}
