#include "../src/decoders/retro/atari8/atari8_mpt_md1_stream.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_resident.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define CAPACITY 200000u
static bool guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{(void)context;*out=(uint8_t)(address^(cycle>>5)^0x9bu);return address<256u;}
static bool reject_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{(void)context;(void)address;(void)cycle;(void)out;return false;}
typedef struct {unsigned calls,fail,live;} Alloc;
static void *allocate(void *context,size_t size)
{Alloc *a=context;if(++a->calls==a->fail)return NULL;void *p=malloc(size);if(p)++a->live;return p;}
static void release(void *context,void *p){Alloc *a=context;CHECK(p&&a->live);--a->live;free(p);}
static Atari8MptMd1StreamConfig config(void)
{
    static uint8_t low[256],high[256];for(unsigned i=0;i<256;++i){low[i]=(uint8_t)(i+1u);high[i]=(uint8_t)(255u-i);}
    Atari8MptMd1StreamConfig c={0};c.bass=(Atari8MptBassTable){low,high,256};
    c.call_limit=64;c.first_play_delay=17;c.rate=48000;c.scanlines=312;c.init_address=0xbcd;
    c.play_address=0x503;c.wrapper_address=0x200;c.bass_low_address=0x9ff;c.bass_high_address=0xaff;c.dc_block=true;c.guest_read=guest;return c;
}
static size_t render(Atari8MptMd1Stream *s,int16_t (*pcm)[2],size_t chunk,Atari8MptResult expected)
{
    size_t count=0,n;Atari8MptResult r;
    do{CHECK(count+chunk<=CAPACITY);r=atari8_mpt_md1_stream_read(s,pcm+count,chunk,&n);count+=n;
        CHECK(atari8_mpt_md1_stream_tell(s)==count);}while(r==ATARI8_MPT_OK);
    if(r!=expected)fprintf(stderr,"stream result=%u expected=%u frames=%zu\n",(unsigned)r,(unsigned)expected,count);
    CHECK(r==expected);CHECK(atari8_mpt_md1_stream_read(s,pcm,0,&n)==ATARI8_MPT_OK&&n==0);
    CHECK(atari8_mpt_md1_stream_read(s,pcm,1,&n)==expected&&n==0);return count;
}
static void compare_seek(Atari8MptMd1Stream *s,const int16_t (*pcm)[2],size_t length,size_t target)
{
    int16_t out[17][2];size_t n;
    CHECK(atari8_mpt_md1_stream_seek(s,target)==ATARI8_MPT_OK&&atari8_mpt_md1_stream_tell(s)==target);
    size_t want=length-target;if(want>17u)want=17u;
    Atari8MptResult r=atari8_mpt_md1_stream_read(s,out,17,&n);
    CHECK(n==want&&r==(want<17?ATARI8_MPT_EOF:ATARI8_MPT_OK)&&!memcmp(out,pcm+target,n*sizeof out[0]));
}
int main(void)
{
    uint8_t music[4096],bytes[8224];Atari8Mpt module;Atari8MptBank bank;
    int16_t (*a)[2]=malloc(CAPACITY*sizeof *a),(*b)[2]=malloc(CAPACITY*sizeof *b);CHECK(a&&b);
    unsigned cases=0;uint64_t frames=0;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)for(unsigned fast=0;fast<2;++fast){
        size_t ms=mpt_md1_control_music(music,false),bs=mpt_md1_fixture_bank(bytes,2);
        unsigned instrument=(music[6]|(unsigned)music[7]<<8)-0x4000u+6u;music[instrument+35u]=0x10;
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        Atari8MptMd1StreamConfig c=config();uint8_t low[256],high[256];
        memcpy(low,c.bass.low,256);memcpy(high,c.bass.high,256);c.bass.low=low;c.bass.high=high;
        c.ntsc=ntsc!=0;c.refresh=refresh!=0;c.scanlines=fast?37:312;c.nonlinear=(ntsc!=refresh);c.first_play_delay=fast?111:17;
        Atari8MptMd1Stream *s=NULL,*other=NULL;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_stream_open(&other,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        size_t length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>100);
        memset(music,0xa5,sizeof music);memset(bytes,0x5a,sizeof bytes);memset(low,0,256);memset(high,0,256);
        CHECK(render(other,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        compare_seek(s,(const int16_t (*)[2])a,length,0);compare_seek(s,(const int16_t (*)[2])a,length,1);
        compare_seek(s,(const int16_t (*)[2])a,length,length/2);compare_seek(s,(const int16_t (*)[2])a,length,length-1);
        compare_seek(s,(const int16_t (*)[2])a,length,length);
        CHECK(atari8_mpt_md1_stream_seek(s,length+1)==ATARI8_MPT_OUT_OF_RANGE&&atari8_mpt_md1_stream_tell(s)==length);
        CHECK(atari8_mpt_md1_stream_seek(s,31)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_stream_seek(s,UINT64_MAX)==ATARI8_MPT_OUT_OF_RANGE&&atari8_mpt_md1_stream_tell(s)==31);
        size_t n;CHECK(atari8_mpt_md1_stream_read(s,b,17,&n)==ATARI8_MPT_OK&&n==17&&!memcmp(b,a+31,17*sizeof *a));
        CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&atari8_mpt_md1_stream_tell(s)==0);
        CHECK(render(s,b,37,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        atari8_mpt_md1_stream_close(s);atari8_mpt_md1_stream_close(other);++cases;frames+=length;
    }
    size_t ms=mpt_md1_control_music(music,false),bs=mpt_md1_fixture_bank(bytes,1);
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    Atari8MptMd1StreamConfig c=config();
    for(unsigned fail=1;fail<=4;++fail){Alloc counters={0,fail,0};Atari8MptMd1Allocator allocator={&counters,allocate,release};
        Atari8MptMd1Stream *s=NULL;Atari8MptResult r=atari8_mpt_md1_stream_open(&s,&module,&bank,&c,&allocator);
        if(fail<=3)CHECK(r==ATARI8_MPT_LIMIT&&!s&&!counters.live);
        else{CHECK(r==ATARI8_MPT_OK&&s&&counters.live==3);atari8_mpt_md1_stream_close(s);CHECK(!counters.live);}}
    Atari8MptMd1Stream *s=NULL;c.call_limit=2;
    CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    size_t length=render(s,a,37,ATARI8_MPT_LIMIT);CHECK(length>0);
    CHECK(atari8_mpt_md1_stream_seek(s,UINT64_MAX)==ATARI8_MPT_LIMIT&&atari8_mpt_md1_stream_tell(s)==length);
    CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,1,ATARI8_MPT_LIMIT)==length&&!memcmp(a,b,length*sizeof *a));
    atari8_mpt_md1_stream_close(s);c=config();c.start_position=1;
    CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length<100);
    CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
    atari8_mpt_md1_stream_close(s);c=config();c.guest_read=NULL;c.scanlines=37;c.first_play_delay=74;
    CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>0);
    CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
    atari8_mpt_md1_stream_close(s);c.guest_read=reject_guest;
    CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    length=render(s,a,37,ATARI8_MPT_UNSUPPORTED);
    CHECK(atari8_mpt_md1_stream_seek(s,UINT64_MAX)==ATARI8_MPT_UNSUPPORTED&&atari8_mpt_md1_stream_tell(s)==length);
    atari8_mpt_md1_stream_close(s);
    c=config();c.first_play_delay=UINT64_MAX;s=NULL;
    CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_LIMIT&&!s);
    c=config();c.init_address++;CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_UNSUPPORTED&&!s);
    const uint16_t bad_wrappers[]={0,0x1ff,0x4f2,0xffff};
    for(unsigned i=0;i<sizeof bad_wrappers/sizeof bad_wrappers[0];++i){
        c=config();c.wrapper_address=bad_wrappers[i];
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_UNSUPPORTED&&!s);
    }
    const uint8_t row[]={0x7f,1,0xfe},*patterns[]={row,row,row,row};
    const size_t sizes[]={sizeof row,sizeof row,sizeof row,sizeof row};
    const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
        {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    ms=mpt_sequence_fixture(music,patterns,sizes,tracks,1,2);
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    c=config();c.end_policy=ATARI8_MPT_END_TRACK0;c.call_limit=9;
    CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>0);
    CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
    compare_seek(s,(const int16_t (*)[2])a,length,length);
    atari8_mpt_md1_stream_close(s);
    const unsigned periods[]={37,250,256,266};unsigned owned_cases=0,seed_sensitive=0;uint64_t owned_frames=0;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)
    for(unsigned pi=0;pi<4;++pi){
        uint8_t seed[0xec];for(unsigned i=0;i<sizeof seed;++i)seed[i]=(uint8_t)(i*73u+19u);
        ms=mpt_md1_control_music(music,false);bs=mpt_md1_fixture_bank(bytes,2);
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        c=config();c.guest_read=NULL;c.initial_low_ram=seed;c.ntsc=ntsc!=0;c.refresh=refresh!=0;
        c.scanlines=periods[pi];c.first_play_delay=74;
        Atari8MptMd1Stream *other=NULL;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_stream_open(&other,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>0);
        memset(seed,0xa5,sizeof seed);
        CHECK(render(other,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,37,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        compare_seek(s,(const int16_t (*)[2])a,length,length/2);
        compare_seek(s,(const int16_t (*)[2])a,length,length);
        atari8_mpt_md1_stream_close(s);atari8_mpt_md1_stream_close(other);
        c.initial_low_ram=NULL;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        CHECK(render(s,b,37,ATARI8_MPT_EOF)==length);
        seed_sensitive+=memcmp(a,b,length*sizeof *a)!=0;
        atari8_mpt_md1_stream_close(s);++owned_cases;owned_frames+=length;
    }
    CHECK(seed_sensitive>0);
    printf("PASS: owned MD1 zero page: %u configurations, %llu frames; D8/D15, PAL/NTSC, raw/refresh, copied nonzero low RAM, live workspace, STOP, chunks/reset/seek/EOF; %u seed-sensitive cases\n",owned_cases,(unsigned long long)owned_frames,seed_sensitive);
    unsigned resident_cases=0;
    for(unsigned d15=0;d15<2;++d15)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh){
        uint8_t *cold=malloc(ATARI8_MPT_MD1_RESIDENT_SIZE);CHECK(cold);mpt_md1_fixture_resident(cold,0x503);
        ms=mpt_md1_control_music(music,false);bs=mpt_md1_fixture_bank(bytes,2);
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,d15?ATARI8_MPT_D15:ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        c=config();c.guest_read=NULL;c.ntsc=ntsc!=0;c.refresh=refresh!=0;c.scanlines=37;c.first_play_delay=74;
        c.resident=cold;c.resident_size=ATARI8_MPT_MD1_RESIDENT_SIZE;
        c.bass=(Atari8MptBassTable){cold+0x4c6,cold+0x505,256};c.bass_low_address=0x9c6;c.bass_high_address=0xa05;
        s=NULL;Atari8MptMd1StreamConfig bad=c;--bad.resident_size;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&bad,NULL)==ATARI8_MPT_BAD_FORMAT&&!s);
        bad=c;bad.resident=NULL;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&bad,NULL)==ATARI8_MPT_BAD_FORMAT&&!s);
        bad=c;bad.bass_low_address++;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&bad,NULL)==ATARI8_MPT_UNSUPPORTED&&!s);
        bad=c;bad.bass.low=c.bass.high;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&bad,NULL)==ATARI8_MPT_UNSUPPORTED&&!s);
        for(unsigned fail=1;fail<=3;++fail){Alloc counters={0,fail,0};Atari8MptMd1Allocator allocator={&counters,allocate,release};
            CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,&allocator)==ATARI8_MPT_LIMIT&&!s&&!counters.live);}
        Atari8MptMd1Stream *other=NULL;
        CHECK(atari8_mpt_md1_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_stream_open(&other,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        free(cold);memset(&c,0,sizeof c);
        length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>0);
        CHECK(render(other,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        CHECK(atari8_mpt_md1_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,37,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        compare_seek(s,(const int16_t (*)[2])a,length,length/2);compare_seek(s,(const int16_t (*)[2])a,length,length);
        CHECK(atari8_mpt_md1_stream_seek(s,length+1)==ATARI8_MPT_OUT_OF_RANGE&&atari8_mpt_md1_stream_tell(s)==length);
        atari8_mpt_md1_stream_close(s);atari8_mpt_md1_stream_close(other);++resident_cases;
    }
    printf("PASS: owned MD1 resident: %u configurations, freed cold/bass/config resources, two instances, reset/seek/EOF, shape/table/address and allocation failures\n",resident_cases);
    Atari8MptMd1ZeroPage page,previous;Atari8MptMd1Exec sampler={0};uint8_t marker=0x5a;
    CHECK(atari8_mpt_md1_zero_page_open(&page,NULL,0x8fe0)==ATARI8_MPT_OK);
    previous=page;
    CHECK(!atari8_mpt_md1_zero_page_read(&page,&sampler,256,&marker)&&marker==0x5a);
    CHECK(!atari8_mpt_md1_zero_page_read(&page,NULL,0,&marker)&&marker==0x5a);
    CHECK(!memcmp(&page,&previous,sizeof page));
    Atari8MptMd1Player player;Atari8MptMd1PlayerFrame bad_frame={0};
    CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,64)==ATARI8_MPT_OK);
    bad_frame.music.control.stopped=true;bad_frame.music.control.stop_channel=4;
    CHECK(atari8_mpt_md1_zero_page_play(&page,&player,&bad_frame)==ATARI8_MPT_BAD_FORMAT&&!memcmp(&page,&previous,sizeof page));
    atari8_mpt_md1_stream_close(NULL);free(a);free(b);
    printf("PASS: owning MD1 stream: %u configurations, %llu frames; copied images/tables, D8/D15, PAL/exact NTSC, raw/refresh, nonlinear, chunks 1/37, reset/seek/STOP/TRACK0 EOF, allocation failures, sticky LIMIT/missing RAM\n",cases,(unsigned long long)frames);
    return 0;
}
