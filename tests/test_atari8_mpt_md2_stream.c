#include "../src/decoders/retro/atari8/atari8_mpt_md2_stream.h"
#include "mpt_md2_run_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define CAPACITY 80000u
/* Own synthetic profile data; actual original-image conformance is checked
 * by the optional external CPU probe, never by these arbitrary code bytes. */
static void cold_profile(uint8_t *cold,unsigned play)
{
    memset(cold,0xea,ATARI8_MPT_MD2_RESIDENT_SIZE);unsigned init=play+0x6ca;
    cold[0]=0x4c;cold[1]=(uint8_t)init;cold[2]=(uint8_t)(init>>8);cold[3]=0xad;
    uint8_t low[60],high[60],dac[256];md2_run_tables(low,high,dac);
    memcpy(cold+0x645,low,60);memcpy(cold+0x681,high,60);memcpy(cold+0x545,dac,256);
}
static Atari8MptMd2StreamConfig config(uint8_t *cold)
{
    Atari8MptMd2StreamConfig c={0};c.resident=cold;c.resident_size=ATARI8_MPT_MD2_RESIDENT_SIZE;
    c.call_limit=64;c.first_play_delay=17;c.rate=48000;c.scanlines=37;c.play_address=0x503;
    c.wrapper_address=0x200;c.dc_block=true;return c;
}
static size_t render(Atari8MptMd2Stream *s,int16_t (*pcm)[2],unsigned chunk,Atari8MptResult end)
{
    size_t count=0;
    for(;;){CHECK(count+chunk<CAPACITY);size_t n;Atari8MptResult r=atari8_mpt_md2_stream_read(s,pcm+count,chunk,&n);count+=n;
        CHECK(atari8_mpt_md2_stream_tell(s)==count);
        if(r!=ATARI8_MPT_OK){CHECK(r==end);break;}}
    size_t n=99;CHECK(atari8_mpt_md2_stream_read(s,NULL,0,&n)==ATARI8_MPT_OK&&!n);
    CHECK(atari8_mpt_md2_stream_read(s,pcm,1,&n)==end&&!n);return count;
}
static void seek_slice(Atari8MptMd2Stream *s,const int16_t (*pcm)[2],size_t length,size_t target)
{
    CHECK(atari8_mpt_md2_stream_seek(s,target)==ATARI8_MPT_OK&&atari8_mpt_md2_stream_tell(s)==target);
    int16_t tail[37][2];size_t n;Atari8MptResult r=atari8_mpt_md2_stream_read(s,tail,37,&n);
    size_t expected=length-target;if(expected>37)expected=37;
    CHECK(n==expected&&!memcmp(tail,pcm+target,n*sizeof *tail));CHECK(r==(expected<37?ATARI8_MPT_EOF:ATARI8_MPT_OK));
}
typedef struct {unsigned calls,fail,live;} Alloc;
static void *allocate(void *context,size_t size)
{Alloc *a=context;if(++a->calls==a->fail)return NULL;void *p=malloc(size);if(p)++a->live;return p;}
static void release(void *context,void *pointer)
{Alloc *a=context;CHECK(pointer&&a->live);--a->live;free(pointer);}
int main(void)
{
    uint8_t music[4096],bytes[8224],cold[ATARI8_MPT_MD2_RESIDENT_SIZE];
    int16_t (*a)[2]=malloc(CAPACITY*sizeof *a),(*b)[2]=malloc(CAPACITY*sizeof *b);CHECK(a&&b);
    unsigned cases=0;uint64_t total=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)
    for(unsigned mix=0;mix<2;++mix)for(unsigned period=0;period<2;++period){
        size_t ms=mpt_md2_control_music(music),bs=mpt_md1_fixture_bank(bytes,2);Atari8Mpt module;Atari8MptBank bank;
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        cold_profile(cold,0x503);Atari8MptMd2StreamConfig c=config(cold);c.ntsc=ntsc!=0;c.refresh=refresh!=0;c.nonlinear=mix!=0;c.scanlines=period?312:37;
        Atari8MptMd2Stream *s=NULL,*other=NULL;
        CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_stream_open(&other,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        size_t length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>0);
        memset(music,0xa5,sizeof music);memset(bytes,0xa5,sizeof bytes);memset(cold,0xa5,sizeof cold);
        CHECK(render(other,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        CHECK(atari8_mpt_md2_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,37,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));
        const size_t targets[]={0,1,36,37,length/2,length-1,length};
        for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i)seek_slice(s,(const int16_t (*)[2])a,length,targets[i]);
        CHECK(atari8_mpt_md2_stream_seek(s,length/2)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_stream_seek(s,length+1)==ATARI8_MPT_OUT_OF_RANGE&&atari8_mpt_md2_stream_tell(s)==length/2);
        size_t n;CHECK(atari8_mpt_md2_stream_read(s,b,37,&n)==ATARI8_MPT_OK&&n==37&&!memcmp(b,a+length/2,n*sizeof *a));
        atari8_mpt_md2_stream_close(s);atari8_mpt_md2_stream_close(other);++cases;total+=length;
    }
    /* Stretch the gap between PLAY calls so the disabled drum walks through
     * the entire 16-bit address space, including the first byte at $D000. */
    {
        size_t ms=md2_run_finite_music(music),bs=mpt_md1_fixture_bank(bytes,2);
        Atari8Mpt module;Atari8MptBank bank;
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        cold_profile(cold,0x503);
        Atari8MptMd2StreamConfig c=config(cold);
        c.framed_startup=true;c.refresh=true;c.first_play_delay=0;c.wrapper_address=0xd200;
        c.scanlines=65535;c.rate=8000;
        Atari8MptMd2Stream *s=NULL;
        CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        for(unsigned i=0;i<120;++i){
            size_t n;
            CHECK(atari8_mpt_md2_stream_read(s,a,1000,&n)==ATARI8_MPT_OK&&n==1000);
        }
        CHECK(atari8_mpt_md2_stream_tell(s)==120000);
        atari8_mpt_md2_stream_close(s);
    }
    /* Empty melodic slots read the declared low RAM; check copied ownership
     * with a nonzero seed, not merely two identical zero-filled streams. */
    {
        uint8_t seed[0xec];memset(seed,0xf5,sizeof seed);size_t ms=mpt_md2_control_music(music),bs=mpt_md1_fixture_bank(bytes,2);
        Atari8Mpt module;Atari8MptBank bank;CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
        cold_profile(cold,0x503);Atari8MptMd2StreamConfig c=config(cold);c.initial_low_ram=seed;c.scanlines=312;
        Atari8MptMd2Stream *s=NULL,*other=NULL;CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK&&atari8_mpt_md2_stream_open(&other,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        size_t length=render(s,a,37,ATARI8_MPT_EOF);memset(seed,0,sizeof seed);
        CHECK(render(other,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));atari8_mpt_md2_stream_close(other);
        c.initial_low_ram=NULL;CHECK(atari8_mpt_md2_stream_open(&other,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        CHECK(render(other,b,37,ATARI8_MPT_EOF)==length&&memcmp(a,b,length*sizeof *a));atari8_mpt_md2_stream_close(other);atari8_mpt_md2_stream_close(s);
        c.start_position=1;CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
        length=render(s,a,37,ATARI8_MPT_EOF);CHECK(length>0&&length<100);
        CHECK(atari8_mpt_md2_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,1,ATARI8_MPT_EOF)==length&&!memcmp(a,b,length*sizeof *a));atari8_mpt_md2_stream_close(s);
        c.start_position=128;s=NULL;CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OUT_OF_RANGE&&!s);
        c=config(cold);c.play_address=0x4503;c.wrapper_address=0x4100;cold_profile(cold,c.play_address);
        CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_UNSUPPORTED&&!s);
        c.play_address=0x9503;c.wrapper_address=0x9100;cold_profile(cold,c.play_address);
        CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_UNSUPPORTED&&!s);
    }
    size_t ms=md2_run_finite_music(music),bs=mpt_md1_fixture_bank(bytes,2);Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    cold_profile(cold,0x503);Atari8MptMd2StreamConfig c=config(cold);c.end_policy=ATARI8_MPT_END_TRACK0;
    Atari8MptMd2Stream *s=NULL;CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    size_t finite=render(s,a,37,ATARI8_MPT_EOF);seek_slice(s,(const int16_t (*)[2])a,finite,finite);atari8_mpt_md2_stream_close(s);
    for(unsigned fail=1;fail<=4;++fail){Alloc allocation={0,fail,0};Atari8MptMd2Allocator allocator={&allocation,allocate,release};s=NULL;
        Atari8MptResult r=atari8_mpt_md2_stream_open(&s,&module,&bank,&c,&allocator);
        CHECK(r==(fail<=3?ATARI8_MPT_LIMIT:ATARI8_MPT_OK));if(s)atari8_mpt_md2_stream_close(s);CHECK(!allocation.live);}
    c.call_limit=1;CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_OK);
    size_t limited=render(s,a,37,ATARI8_MPT_LIMIT);
    CHECK(atari8_mpt_md2_stream_seek(s,UINT64_MAX)==ATARI8_MPT_LIMIT&&atari8_mpt_md2_stream_tell(s)==limited);
    CHECK(atari8_mpt_md2_stream_reset(s)==ATARI8_MPT_OK&&render(s,b,1,ATARI8_MPT_LIMIT)==limited&&!memcmp(a,b,limited*sizeof *a));atari8_mpt_md2_stream_close(s);
    c=config(cold);c.first_play_delay=UINT64_MAX;s=NULL;
    CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_LIMIT&&!s);
    c=config(cold);c.wrapper_address=0x500;
    CHECK(atari8_mpt_md2_stream_open(&s,&module,&bank,&c,NULL)==ATARI8_MPT_BAD_FORMAT&&!s);
    size_t n=99;CHECK(atari8_mpt_md2_stream_read(NULL,NULL,0,&n)==ATARI8_MPT_BAD_FORMAT&&!n);
    CHECK(atari8_mpt_md2_stream_reset(NULL)==ATARI8_MPT_BAD_FORMAT&&atari8_mpt_md2_stream_seek(NULL,0)==ATARI8_MPT_BAD_FORMAT);
    atari8_mpt_md2_stream_close(NULL);free(a);free(b);
    printf("PASS: owning MD2 stream: %u configurations, %llu frames; copied images/profile, chunks 1/37, reset/seek/STOP/TRACK0, atomic failed seek, allocation failures and sticky LIMIT\n",cases,(unsigned long long)total);
    return 0;
}
