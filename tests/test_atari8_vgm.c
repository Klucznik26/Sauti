#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static void put32(uint8_t *p,uint32_t v)
{ for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(v>>(i*8)); }
static size_t image(uint8_t *p,const uint8_t *body,size_t n,uint32_t clock)
{
    memset(p,0,256); memcpy(p,"Vgm ",4); put32(p+4,(uint32_t)(256+n-4));
    put32(p+8,0x171); put32(p+0x34,256-0x34); put32(p+0xb0,clock);
    memcpy(p+256,body,n); return 256+n;
}
static void timeline(uint32_t clock,uint32_t rate)
{
    const uint8_t body[]={0xbb,1,0x11,0x61,37,0,0xbb,1,0x1f,0x61,0xe8,3,0x66};
    uint8_t data[512]; size_t size=image(data,body,sizeof body,clock);
    Atari8Vgm s={0}; CHECK(atari8_vgm_open(&s,data,size,rate)==ATARI8_VGM_OK);
    CHECK(s.length==1037u*(uint64_t)rate/44100u && s.info.clock_hz==clock);
    Atari8Core core; atari8_core_reset(&core,false,false);
    core.pokey[0].clock_hz=clock;
    Atari8Pcm pcm; CHECK(atari8_pcm_init_clock(&pcm,clock,rate,1,true));
    CHECK(atari8_core_write(&core,0xd201,0x11));
    uint64_t change=(37u*(uint64_t)clock+44099)/44100;
    uint64_t end=(1037u*(uint64_t)clock+44099)/44100, count=0;
    bool audible=false;
    for (uint64_t cycle=0;cycle<end && count<s.length;++cycle) {
        if (cycle==change) CHECK(atari8_core_write(&core,0xd201,0x1f));
        uint8_t level[2]; atari8_core_levels(&core,level);
        uint16_t analog[2]={atari8_pokey_curve[level[0]],0}; int16_t expected[2],actual[2];
        bool ready=atari8_pcm_feed_u16(&pcm,analog,expected);
        atari8_core_step(&core,1);
        if (ready) {
            CHECK(atari8_vgm_next(&s,actual)==ATARI8_VGM_OK);
            CHECK(actual[0]==expected[0] && actual[1]==0);
            audible |= actual[0]!=0; ++count;
        }
    }
    CHECK(audible && count==s.length);
    int16_t out[2]={123,456};
    CHECK(atari8_vgm_next(&s,out)==ATARI8_VGM_EOF && out[0]==123 && out[1]==456);
    CHECK(atari8_vgm_next(&s,out)==ATARI8_VGM_EOF);
    CHECK(atari8_vgm_seek(&s,17)==ATARI8_VGM_OK && s.position==17);
    Atari8Vgm copy=s;
    CHECK(atari8_vgm_seek(&s,s.length+1)==ATARI8_VGM_BAD_FORMAT);
    CHECK(!memcmp(&s,&copy,sizeof s));
    CHECK(atari8_vgm_seek(&s,0)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_next(&s,out)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_seek(&copy,0)==ATARI8_VGM_OK);
    int16_t again[2]; CHECK(atari8_vgm_next(&copy,again)==ATARI8_VGM_OK);
    CHECK(!memcmp(out,again,sizeof out));
}
static void waits(void)
{
    uint8_t long_body[]={0xbb,0,71,0xbb,1,0xaf,0x61,0xe8,3,0x66};
    uint8_t short_body[1007]; memcpy(short_body,long_body,6);
    memset(short_body+6,0x70,1000); short_body[1006]=0x66;
    uint8_t a[2048],b[2048]; size_t na=image(a,long_body,sizeof long_body,1789772);
    size_t nb=image(b,short_body,sizeof short_body,1789772);
    Atari8Vgm x={0},y={0};
    for (unsigned rate=44100;rate<=48000;rate+=3900) {
        CHECK(atari8_vgm_open(&x,a,na,rate)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&y,b,nb,rate)==ATARI8_VGM_OK);
        uint64_t n=0;
        for (;;) {
            int16_t p[2],q[2]; Atari8VgmResult rx=atari8_vgm_next(&x,p),ry=atari8_vgm_next(&y,q);
            CHECK(rx==ry);
            if (rx!=ATARI8_VGM_OK) { CHECK(rx==ATARI8_VGM_EOF); break; }
            CHECK(p[0]==q[0]); ++n;
        }
        CHECK(n==1000u*(uint64_t)rate/44100u);
    }
    const uint8_t combined[]={0xbb,1,0x1f,0x61,0,0,0x62,0x63,0x70,0x7f,0x66};
    na=image(a,combined,sizeof combined,1773447);
    CHECK(atari8_vgm_open(&x,a,na,44100)==ATARI8_VGM_OK);
    CHECK(x.info.ticks==735+882+1+16);
}
static void invalid(void)
{
    const uint8_t body[]={0xbb,1,0x1f,0x63,0x66};
    uint8_t p[512]; size_t n=image(p,body,sizeof body,1789772);
    Atari8VgmInfo info;
    for (size_t size=0;size<n;++size) {
        if (size>=256) put32(p+4,(uint32_t)size-4);
        CHECK(atari8_vgm_parse(p,size,&info)!=ATARI8_VGM_OK);
    }
    for (unsigned i=0;i<13;++i) {
        image(p,body,sizeof body,1789772);
        Atari8VgmResult expected=ATARI8_VGM_UNSUPPORTED;
        if (i==0) put32(p+8,0x172);
        if (i==1) put32(p+0xb0,0x40000000u|1789772u);
        if (i==2) put32(p+0x0c,3579545);
        if (i==3) put32(p+0xbc,4);
        if (i==4) p[0x7c]=1;
        if (i==5) p[256]=0x67;
        if (i==6) p[257]=0x81;
        if (i==7) p[256]=0x64;
        if (i==8) { p[257]=0x20; expected=ATARI8_VGM_BAD_FORMAT; }
        if (i==9) { put32(p+0x18,1); expected=ATARI8_VGM_BAD_FORMAT; }
        if (i==10) { put32(p+0x34,UINT32_MAX); expected=ATARI8_VGM_BAD_FORMAT; }
        if (i==11) { put32(p+4,UINT32_MAX); expected=ATARI8_VGM_BAD_FORMAT; }
        if (i==12) put32(p+0xb0,0);
        CHECK(atari8_vgm_parse(p,n,&info)==expected);
    }
    image(p,body,sizeof body,1789772);
    Atari8Vgm s={0},before=s;
    CHECK(atari8_vgm_open(&s,p,n,7999)==ATARI8_VGM_UNSUPPORTED);
    CHECK(!memcmp(&s,&before,sizeof s));
    CHECK(atari8_vgm_parse(p,8u*1024u*1024u+1,&info)==ATARI8_VGM_LIMIT);
    uint32_t random=0x76676d;
    for (unsigned trial=0;trial<4096;++trial) {
        uint8_t data[80]; size_t length=1+trial%80;
        for (size_t j=0;j<length;++j) { random=random*1664525u+1013904223u; data[j]=(uint8_t)(random>>24); }
        n=image(p,data,length,1789772);
        Atari8VgmResult r=atari8_vgm_parse(p,n,&info);
        CHECK(r==ATARI8_VGM_OK || r==ATARI8_VGM_BAD_FORMAT || r==ATARI8_VGM_UNSUPPORTED);
    }
}
static void clock_api(void)
{
    Atari8Pcm old,new_clock;
    CHECK(!atari8_pcm_init(&old,1789772,48000,1,true));
    CHECK(!atari8_pcm_init_clock(&new_clock,10000,48000,1,true));
    CHECK(atari8_pcm_init(&old,1773447,48000,1,true));
    CHECK(atari8_pcm_init_clock(&new_clock,1773447,48000,1,true));
    for (unsigned n=0;n<100000;++n) {
        uint8_t levels[2]={(uint8_t)(n%61),0}; int16_t a[2],b[2];
        bool x=atari8_pcm_feed(&old,levels,a),y=atari8_pcm_feed(&new_clock,levels,b);
        CHECK(x==y); if (x) CHECK(a[0]==b[0] && a[1]==b[1]);
    }
}
static void budgets(void)
{
    uint8_t body[8000],data[8300];
    body[0]=0xbb; body[1]=1; body[2]=0x1f;
    size_t n=3; uint32_t ticks=601u*44100u;
    while (ticks) {
        uint32_t wait=ticks>65535 ? 65535 : ticks;
        body[n++]=0x61; body[n++]=(uint8_t)wait; body[n++]=(uint8_t)(wait>>8);
        ticks-=wait;
    }
    body[n++]=0x66;
    size_t size=image(data,body,n,1789772);
    Atari8Vgm s={0}; CHECK(atari8_vgm_open(&s,data,size,8000)==ATARI8_VGM_OK);
    Atari8Vgm before=s;
    CHECK(atari8_vgm_seek(&s,600u*8000u+1)==ATARI8_VGM_LIMIT);
    CHECK(!memcmp(&s,&before,sizeof s));
    n=3;
    for (unsigned i=0;i<2500;++i) { body[n++]=0x61; body[n++]=255; body[n++]=255; }
    body[n++]=0x66; size=image(data,body,n,1789772);
    Atari8VgmInfo info;
    CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_LIMIT);
}
int main(void)
{
    const unsigned clocks[]={1773447,1789772,1789773,1512000};
    const unsigned rates[]={8000,44100,48000,192000};
    for (unsigned c=0;c<4;++c) for (unsigned r=0;r<4;++r) timeline(clocks[c],rates[r]);
    clock_api(); waits(); invalid(); budgets();
    puts("PASS: VGM POKEY parse, rational timing, shared PCM, seek and malformed input"); return 0;
}
