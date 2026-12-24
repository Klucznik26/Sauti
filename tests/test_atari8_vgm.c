#include "atari8_dac_reference.h"
#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "vgm_reserved_fixture.h"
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
    Atari8Pcm pcm; CHECK(atari8_pcm_init_clock(&pcm,clock,rate,1,true)); atari8_pcm_set_band_limited(&pcm,true);
    CHECK(atari8_core_write(&core,0xd201,0x11));
    uint64_t change=(37u*(uint64_t)clock+44099)/44100;
    uint64_t end=(1037u*(uint64_t)clock+44099)/44100, count=0;
    bool audible=false;
    for (uint64_t cycle=0;cycle<end && count<s.length;++cycle) {
        if (cycle==change) CHECK(atari8_core_write(&core,0xd201,0x1f));
        uint8_t level[2]; atari8_core_levels(&core,level);
        uint16_t analog[2]={atari8_test_dac(&core.pokey[0]),0}; int16_t expected[2],actual[2];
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
        if (i==1) put32(p+0xb0,0x80000000u|1789772u);
        if (i==2) put32(p+0x0c,3579545);
        if (i==3) { put32(p+0xbc,4); expected=ATARI8_VGM_BAD_FORMAT; }
        if (i==4) put32(p+0x38,1);
        if (i==5) { p[256]=0x67; expected=ATARI8_VGM_BAD_FORMAT; }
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
static void native_loops(void)
{
    const uint8_t intro[]={0xbb,0,9,0xbb,1,0xaf,0x61,17,0};
    const uint8_t loop[]={0xbb,0,13,0x61,37,0,0xbb,0,7,0x61,101,0};
    const unsigned counts[]={0,1,3,17},clocks[]={1512000,1789772},rates[]={44100,48000};
    uint8_t body[512],expanded[512],packed[1024],flat[1024];
    memcpy(body,intro,sizeof intro); memcpy(body+sizeof intro,loop,sizeof loop);
    body[sizeof intro+sizeof loop]=0x66;
    for (unsigned c=0;c<2;++c) for (unsigned r=0;r<2;++r) for (unsigned k=0;k<4;++k) {
        size_t n=image(packed,body,sizeof intro+sizeof loop+1,clocks[c]);
        put32(packed+0x1c,256+sizeof intro-0x1c); put32(packed+0x20,138);
        put32(packed+0x18,155);
        size_t m=sizeof intro; memcpy(expanded,intro,m);
        for (unsigned pass=0;pass<=counts[k];++pass) {
            memcpy(expanded+m,loop,sizeof loop); m+=sizeof loop;
        }
        expanded[m++]=0x66; m=image(flat,expanded,m,clocks[c]);
        Atari8Vgm x={0},y={0};
        CHECK(atari8_vgm_open(&x,packed,n,rates[r])==ATARI8_VGM_OK);
        CHECK(x.info.loop_ticks==138 && x.info.loop==256+sizeof intro);
        CHECK(atari8_vgm_set_loops(&x,counts[k])==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&y,flat,m,rates[r])==ATARI8_VGM_OK);
        CHECK(x.length==y.length);
        uint64_t count=0;
        for (;;) {
            int16_t a[2],b[2]; Atari8VgmResult ra=atari8_vgm_next(&x,a),rb=atari8_vgm_next(&y,b);
            CHECK(ra==rb);
            if (ra!=ATARI8_VGM_OK) { CHECK(ra==ATARI8_VGM_EOF); break; }
            CHECK(a[0]==b[0] && a[1]==b[1]); ++count;
        }
        CHECK(count==x.length && !x.loops_left);
        uint64_t target=x.length/2;
        CHECK(atari8_vgm_seek(&x,target)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_seek(&y,target)==ATARI8_VGM_OK);
        for (unsigned j=0;j<16;++j) {
            int16_t a[2],b[2];
            CHECK(atari8_vgm_next(&x,a)==ATARI8_VGM_OK && atari8_vgm_next(&y,b)==ATARI8_VGM_OK);
            CHECK(!memcmp(a,b,sizeof a));
        }
        Atari8Vgm before=x;
        CHECK(atari8_vgm_set_loops(&x,1)==ATARI8_VGM_BAD_FORMAT);
        CHECK(!memcmp(&x,&before,sizeof x));
        CHECK(atari8_vgm_seek(&x,0)==ATARI8_VGM_OK && x.extra_loops==counts[k]);
        before=x;
        CHECK(atari8_vgm_set_loops(&x,400000)==ATARI8_VGM_LIMIT); /* expanded command cap */
        CHECK(!memcmp(&x,&before,sizeof x));
        CHECK(atari8_vgm_set_loops(&y,1)==ATARI8_VGM_BAD_FORMAT);
    }
    /* Infinite replay must match a finite expansion across several loops,
     * and backward seek/reset must preserve both its mode and exact PCM. */
    size_t infinite_size=image(packed,body,sizeof intro+sizeof loop+1,1789772);
    put32(packed+0x1c,256+sizeof intro-0x1c); put32(packed+0x20,138);
    Atari8Vgm forever={0}, finite={0};
    CHECK(atari8_vgm_open(&forever,packed,infinite_size,48000)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_open(&finite,packed,infinite_size,48000)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_set_infinite(&forever)==ATARI8_VGM_OK && forever.length==UINT64_MAX);
    CHECK(atari8_vgm_set_loops(&finite,17)==ATARI8_VGM_OK);
    for (unsigned i=0;i<2000;++i) {
        int16_t a[2],b[2];
        CHECK(atari8_vgm_next(&forever,a)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_next(&finite,b)==ATARI8_VGM_OK);
        CHECK(!memcmp(a,b,sizeof a));
    }
    CHECK(atari8_vgm_seek(&forever,123)==ATARI8_VGM_OK && forever.infinite);
    CHECK(atari8_vgm_seek(&finite,123)==ATARI8_VGM_OK);
    for (unsigned i=0;i<200;++i) {
        int16_t a[2],b[2]; CHECK(atari8_vgm_next(&forever,a)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_next(&finite,b)==ATARI8_VGM_OK && !memcmp(a,b,sizeof a));
    }
    CHECK(atari8_vgm_seek(&forever,0)==ATARI8_VGM_OK && forever.infinite && forever.length==UINT64_MAX);
    size_t n=image(packed,body,sizeof intro+sizeof loop+1,1789772);
    Atari8VgmInfo info;
    put32(packed+0x1c,256+1-0x1c); /* operand, not command boundary */
    CHECK(atari8_vgm_parse(packed,n,&info)==ATARI8_VGM_BAD_FORMAT);
    put32(packed+0x1c,UINT32_MAX);
    CHECK(atari8_vgm_parse(packed,n,&info)==ATARI8_VGM_BAD_FORMAT);
    put32(packed+0x1c,256+sizeof intro-0x1c); put32(packed+0x20,137);
    CHECK(atari8_vgm_parse(packed,n,&info)==ATARI8_VGM_BAD_FORMAT);
    put32(packed+0x1c,0); put32(packed+0x20,0);
    Atari8Vgm x={0}; CHECK(atari8_vgm_open(&x,packed,n,44100)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_set_loops(&x,1)==ATARI8_VGM_UNSUPPORTED);
    CHECK(atari8_vgm_set_infinite(&x)==ATARI8_VGM_UNSUPPORTED);
    put32(packed+0x1c,(uint32_t)(n-1-0x1c)); /* loop at END: no temporal progress */
    CHECK(atari8_vgm_open(&x,packed,n,44100)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_set_loops(&x,1)==ATARI8_VGM_UNSUPPORTED);
    CHECK(atari8_vgm_set_infinite(&x)==ATARI8_VGM_UNSUPPORTED);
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
    put32(data+0x1c,256-0x1c);
    Atari8Vgm s={0}; CHECK(atari8_vgm_open(&s,data,size,8000)==ATARI8_VGM_OK);
    Atari8Vgm before=s;
    CHECK(atari8_vgm_set_loops(&s,6)==ATARI8_VGM_LIMIT); /* expanded duration cap */
    CHECK(!memcmp(&s,&before,sizeof s));
    CHECK(atari8_vgm_seek(&s,600u*8000u+1)==ATARI8_VGM_LIMIT);
    CHECK(!memcmp(&s,&before,sizeof s));
    n=3;
    for (unsigned i=0;i<2500;++i) { body[n++]=0x61; body[n++]=255; body[n++]=255; }
    body[n++]=0x66; size=image(data,body,n,1789772);
    Atari8VgmInfo info;
    CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_LIMIT);
}
static void sub_sample_loops(void)
{
    const uint8_t body[]={0xbb,0,9,0xbb,1,0xaf,0x70,0x66};
    uint8_t packed[512],flat[2048],expanded[1200];
    size_t n=image(packed,body,sizeof body,1789772);
    put32(packed+0x1c,262-0x1c);
    memcpy(expanded,body,6); memset(expanded+6,0x70,1001); expanded[1007]=0x66;
    size_t m=image(flat,expanded,1008,1789772);
    const unsigned rates[]={8000,44100,192000};
    for (unsigned r=0;r<3;++r) {
        Atari8Vgm x={0},y={0};
        CHECK(atari8_vgm_open(&x,packed,n,rates[r])==ATARI8_VGM_OK);
        CHECK(atari8_vgm_set_loops(&x,1000)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&y,flat,m,rates[r])==ATARI8_VGM_OK);
        CHECK(x.length==1001u*(uint64_t)rates[r]/44100u);
        uint64_t count=0;
        for (;;) {
            int16_t a[2],b[2]; Atari8VgmResult ra=atari8_vgm_next(&x,a),rb=atari8_vgm_next(&y,b);
            CHECK(ra==rb);
            if (ra!=ATARI8_VGM_OK) { CHECK(ra==ATARI8_VGM_EOF); break; }
            CHECK(!memcmp(a,b,sizeof a)); ++count;
        }
        CHECK(count==x.length);
    }
}
static void dual_pokey(uint32_t clock,uint32_t rate)
{
    const uint8_t body[]={0xbb,0,7,0xbb,1,0xaf,0xbb,0x80,13,0xbb,0x81,0xa7,0x61,17,0,
        0xbb,0,11,0xbb,0x80,19,0x61,37,0,0xbb,0x81,0x1f,0xbb,1,0x17,0x61,101,0,0x66};
    uint8_t data[512],lanes[2][512]; size_t size=image(data,body,sizeof body,clock|0x40000000u);
    put32(data+0x1c,256+15-0x1c);
    Atari8Vgm dual={0},mono[2]; memset(mono,0,sizeof mono);
    CHECK(atari8_vgm_open(&dual,data,size,rate)==ATARI8_VGM_OK && dual.info.dual_pokey && dual.info.clock_hz==clock && dual.pcm.channels==2);
    CHECK(atari8_vgm_set_loops(&dual,2)==ATARI8_VGM_OK);
    for (unsigned chip=0;chip<2;++chip) {
        uint8_t lane[128]; size_t n=0,loop=0;
        for (size_t j=0;j<sizeof body;) {
            if (j==15) loop=n;
            uint8_t op=body[j++];
            if (op==0xbb) {
                uint8_t address=body[j++],value=body[j++];
                if ((address>>7)==chip) { lane[n++]=op; lane[n++]=address&15u; lane[n++]=value; }
            } else {
                lane[n++]=op;
                if (op==0x61) { lane[n++]=body[j++]; lane[n++]=body[j++]; }
            }
        }
        size_t bytes=image(lanes[chip],lane,n,clock); put32(lanes[chip]+0x1c,(uint32_t)(256+loop-0x1c));
        CHECK(atari8_vgm_open(&mono[chip],lanes[chip],bytes,rate)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_set_loops(&mono[chip],2)==ATARI8_VGM_OK && mono[chip].length==dual.length);
    }
    int16_t expected[2048][2]; uint64_t count=0; bool different=false;
    for (;;) {
        int16_t actual[2],left[2],right[2];
        Atari8VgmResult r=atari8_vgm_next(&dual,actual);
        CHECK(atari8_vgm_next(&mono[0],left)==r && atari8_vgm_next(&mono[1],right)==r);
        if (r!=ATARI8_VGM_OK) { CHECK(r==ATARI8_VGM_EOF); break; }
        CHECK(count<2048 && actual[0]==left[0] && actual[1]==right[0]);
        memcpy(expected[count++],actual,sizeof actual); different|=actual[0]!=actual[1];
    }
    CHECK(count==dual.length && different);
    uint64_t target=count/2;
    CHECK(atari8_vgm_seek(&dual,target)==ATARI8_VGM_OK && dual.info.dual_pokey && dual.extra_loops==2);
    for (uint64_t j=target;j<count;++j) { int16_t actual[2]; CHECK(atari8_vgm_next(&dual,actual)==ATARI8_VGM_OK && !memcmp(actual,expected[j],sizeof actual)); }
    CHECK(atari8_vgm_seek(&dual,0)==ATARI8_VGM_OK);
    int16_t first[2]; CHECK(atari8_vgm_next(&dual,first)==ATARI8_VGM_OK && !memcmp(first,expected[0],sizeof first));
    Atari8VgmInfo parsed;
    const unsigned versions[]={0x161,0x170,0x171};
    for (unsigned j=0;j<3;++j) { put32(data+8,versions[j]); CHECK(atari8_vgm_parse(data,size,&parsed)==ATARI8_VGM_OK && parsed.dual_pokey); }
    data[257]=0x90; CHECK(atari8_vgm_parse(data,size,&parsed)==ATARI8_VGM_BAD_FORMAT);
    data[257]=0x80; put32(data+0xb0,clock);
    CHECK(atari8_vgm_parse(data,size,&parsed)==ATARI8_VGM_UNSUPPORTED);
    put32(data+0xb0,0x40000000u); CHECK(atari8_vgm_parse(data,size,&parsed)==ATARI8_VGM_UNSUPPORTED);
}

static int16_t volume_sample(double value)
{
    if(value>=32767)return 32767;
    if(value<=-32768)return -32768;
    return (int16_t)(value<0?ceil(value-0.5):floor(value+0.5));
}
static void volume_modifiers(void)
{
    const uint8_t body[]={0xbb,1,0x1f,0xbb,0x81,0x17,0x61,37,0,
        0xbb,1,0x10,0xbb,0x81,0x1f,0x61,19,0,0x66};
    const unsigned rates[]={8000,44100,48000,192000};
    unsigned cases=0,clips=0;uint64_t frames=0;
    for(unsigned dual=0;dual<2;++dual)for(unsigned r=0;r<4;++r)for(unsigned modifier=0;modifier<256;++modifier){
        uint8_t data[512],plain[512],code[sizeof body];memcpy(code,body,sizeof code);
        if(!dual){code[4]=1;code[13]=1;}
        uint32_t clock=dual?1789773u:1773447u;
        size_t n=image(data,code,sizeof code,clock|(dual?0x40000000u:0));
        put32(data+0x1c,256-0x1c);memcpy(plain,data,n);data[0x7c]=(uint8_t)modifier;
        Atari8Vgm s,unity;CHECK(atari8_vgm_open(&s,data,n,rates[r])==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&unity,plain,n,rates[r])==ATARI8_VGM_OK);
        CHECK(s.info.volume_modifier==modifier&&atari8_vgm_set_loops(&s,2)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_set_loops(&unity,2)==ATARI8_VGM_OK&&s.length==unity.length);
        /* Independent formula and rounding, using the unrounded unity DC
         * output, so a post-S16 gain would fail on fractional/clip cases. */
        int exponent=modifier<=192?(int)modifier:(int)modifier-256;
        double gain=pow(2.0,(exponent==-63?-64:exponent)/32.0);
        CHECK(fabs(s.gain-gain)<1e-12);
        int16_t expected[1024][2];uint64_t count=0;
        for(;;){
            int16_t actual[2],base[2];Atari8VgmResult result=atari8_vgm_next(&s,actual);
            CHECK(atari8_vgm_next(&unity,base)==result);
            if(result!=ATARI8_VGM_OK){CHECK(result==ATARI8_VGM_EOF);break;}
            CHECK(count<1024);
            for(unsigned ch=0;ch<2;++ch){
                int16_t value=ch>=(dual?2u:1u)?0:volume_sample(unity.pcm.dc_state[ch]*gain);
                CHECK(actual[ch]==value);expected[count][ch]=value;
                if(modifier==0)CHECK(actual[ch]==base[ch]);
                clips+=value==32767||value==-32768;
            }
            CHECK(!memcmp(&s.pcm,&unity.pcm,sizeof s.pcm)&&!memcmp(&s.core,&unity.core,sizeof s.core));
            ++count;
        }
        CHECK(count==s.length);
        uint64_t target=count/2;CHECK(atari8_vgm_seek(&s,target)==ATARI8_VGM_OK);
        for(uint64_t j=target;j<count;++j){int16_t out[2];CHECK(atari8_vgm_next(&s,out)==ATARI8_VGM_OK&&!memcmp(out,expected[j],sizeof out));}
        CHECK(atari8_vgm_seek(&s,0)==ATARI8_VGM_OK&&s.gain==unity.gain*gain);
        int16_t out[2];CHECK(atari8_vgm_next(&s,out)==ATARI8_VGM_OK&&!memcmp(out,expected[0],sizeof out));
        frames+=count;++cases;
    }
    CHECK(clips);
    printf("PASS: VGM header volume: %u configurations, %llu frames, %u clipped samples; all 256 modifiers, pre-S16 rounding, unity hardware/filter invariance, mono/dual, loops, seek/reset\n",cases,(unsigned long long)frames,clips);
}

/* BB commands without a wait share one timestamp. Inverse AUDCTL writes
 * must retain PCM, including after seek/reset and on either dual chip. */
static void inverse_clock_commands(void)
{
    const uint32_t clocks[]={1773447,1789772},rates[]={44100,48000};
    unsigned cases=0;uint64_t total=0;
    for(unsigned ci=0;ci<2;++ci)for(unsigned ri=0;ri<2;++ri)
    for(unsigned routing=0;routing<3;++routing)for(unsigned low=0;low<4;low+=2)
    for(unsigned fast=0;fast<2;++fast)for(unsigned slow=0;slow<2;++slow)
    for(unsigned mixed=0;mixed<2;++mixed)for(unsigned filters=0;filters<2;++filters)
    for(unsigned phase=0;phase<24;++phase){
        uint8_t chip=routing==2u?0x80u:0u;
        uint8_t ctl=(uint8_t)(slow|(filters?6u:0u)|(low?8u:16u)|(fast?(low?0x20u:0x40u):0u));
        uint8_t body[]={0xbb,(uint8_t)(chip|15u),0,0x61,8,0,
            0xbb,(uint8_t)(chip|8u),ctl,0xbb,(uint8_t)(chip|2u*low),(uint8_t)(phase&1u),
            0xbb,(uint8_t)(chip|(2u*low+2u)),0,
            0xbb,(uint8_t)(chip|(2u*low+1u)),0xaf,
            0xbb,(uint8_t)(chip|(2u*low+3u)),0xaf,
            0xbb,(uint8_t)(chip|15u),3,0xbb,(uint8_t)(chip|9u),0,0x61,(uint8_t)(27u+phase),0};
        uint8_t a[512],b[512],control[128],changed[128];
        size_t n=sizeof body;memcpy(control,body,n);memcpy(changed,body,n);
        uint8_t tail[]={0x61,0xe8,3,0x66};
        memcpy(control+n,tail,sizeof tail);
        uint8_t inverse[]={0xbb,(uint8_t)(chip|8u),(uint8_t)(ctl^(low?0x20u:0x40u)^(mixed?1u:0u)),
            0xbb,(uint8_t)(chip|8u),ctl};
        memcpy(changed+n,inverse,sizeof inverse);memcpy(changed+n+sizeof inverse,tail,sizeof tail);
        uint32_t clock=clocks[ci]|(routing?0x40000000u:0u);
        size_t na=image(a,control,n+sizeof tail,clock),nb=image(b,changed,n+sizeof inverse+sizeof tail,clock);
        Atari8Vgm x={0},y={0};CHECK(atari8_vgm_open(&x,a,na,rates[ri])==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&y,b,nb,rates[ri])==ATARI8_VGM_OK&&x.length==y.length&&x.length<2048u);
        int16_t expected[2048][2];uint64_t count=0;
        while(count<x.length){int16_t actual[2];
            CHECK(atari8_vgm_next(&x,expected[count])==ATARI8_VGM_OK);
            CHECK(atari8_vgm_next(&y,actual)==ATARI8_VGM_OK&&!memcmp(actual,expected[count],sizeof actual));++count;}
        int16_t out[2];CHECK(atari8_vgm_next(&y,out)==ATARI8_VGM_EOF);
        CHECK(atari8_vgm_seek(&y,count/2u)==ATARI8_VGM_OK);
        for(uint64_t j=count/2u;j<count;++j)CHECK(atari8_vgm_next(&y,out)==ATARI8_VGM_OK&&!memcmp(out,expected[j],sizeof out));
        CHECK(atari8_vgm_seek(&y,0)==ATARI8_VGM_OK);
        for(uint64_t j=0;j<count;++j)CHECK(atari8_vgm_next(&y,out)==ATARI8_VGM_OK&&!memcmp(out,expected[j],sizeof out));
        total+=count;++cases;
    }
    printf("PASS: VGM zero-wait inverse AUDCTL: %u configurations, %llu frames; mono/dual chips, both pairs/directions/dividers, clock-only/compound, filters, PAL/NTSC clocks, PCM/seek/reset/EOF\n",cases,(unsigned long long)total);
}

static void reserved_validation(void)
{
    unsigned cases=0,truncations=0;
    const unsigned versions[]={0x161,0x170,0x171};
    for(unsigned version=0;version<3;++version)
    for(unsigned range=0;range<5;++range)for(unsigned op=vgm_reserved_ranges[range][0];op<=vgm_reserved_ranges[range][1];++op){
        unsigned operands=vgm_reserved_ranges[range][2];uint8_t body[16]={0xbb,1,0x1f},data[512];
        body[3]=(uint8_t)op;const uint8_t payload[]={0x66,0xbb,0x61,0xff};memcpy(body+4,payload,operands);
        body[4+operands]=0x70;body[5+operands]=0x66;
        size_t size=image(data,body,6+operands,1773447);put32(data+8,versions[version]);
        put32(data+0x1c,259-0x1c);put32(data+0x18,1);put32(data+0x20,1);
        Atari8Vgm player;CHECK(atari8_vgm_open(&player,data,size,8000)==ATARI8_VGM_OK);
        CHECK(player.info.ticks==1&&player.info.loop_ticks==1&&player.info.commands==4&&player.info.loop_commands==3);
        CHECK(atari8_vgm_set_loops(&player,666665)==ATARI8_VGM_OK);
        Atari8Vgm saved=player;CHECK(atari8_vgm_set_loops(&player,666666)==ATARI8_VGM_LIMIT&&!memcmp(&saved,&player,sizeof player));
        for(unsigned byte=0;byte<operands;++byte){put32(data+0x1c,260+byte-0x1c);Atari8VgmInfo info;
            CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_BAD_FORMAT);}
        put32(data+0x1c,0);put32(data+0x18,0);put32(data+0x20,0);
        for(unsigned present=0;present<operands;++present){put32(data+4,256+4+present-4);Atari8VgmInfo info;
            CHECK(atari8_vgm_parse(data,256+4+present,&info)==ATARI8_VGM_BAD_FORMAT);++truncations;}
        ++cases;
    }
    const uint8_t unsupported[]={0x30,0x31,0x3f,0x4f,0x64,0xc8,0xd6,0xe1};
    for(unsigned i=0;i<sizeof unsupported;++i){uint8_t body[16]={0xbb,1,0x1f},data[512];body[3]=unsupported[i];body[8]=0x70;body[9]=0x66;
        size_t size=image(data,body,10,1773447);Atari8VgmInfo info;CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_UNSUPPORTED);}
    printf("PASS: VGM reserved commands: %u opcode/version cases, %u truncated operands; control bytes in payload, loop boundaries and command budgets\n",cases,truncations);
}
static size_t padding_bytes(uint8_t *p,bool nop)
{if(!nop)return vgm_reserved_bytes(p);memset(p,0,128);return 128;}
static void nop_validation(void)
{
    const uint8_t body[]={0,0xbb,0,71,0,0xbb,1,0xaf,0,0x61,0,0,0,0x70,0,0x66};
    const unsigned versions[]={0x161,0x170,0x171};
    for(unsigned version=0;version<3;++version){
        uint8_t data[512];size_t size=image(data,body,sizeof body,1773447);put32(data+8,versions[version]);
        put32(data+0x1c,256+12-0x1c);put32(data+0x18,1);put32(data+0x20,1);
        Atari8Vgm player;CHECK(atari8_vgm_open(&player,data,size,44100)==ATARI8_VGM_OK);
        CHECK(player.info.commands==10&&player.info.loop_commands==4&&player.info.ticks==1&&player.info.loop_ticks==1);
        Atari8Vgm saved=player;data[256]=0x01;
        CHECK(atari8_vgm_open(&player,data,size,44100)==ATARI8_VGM_UNSUPPORTED&&!memcmp(&saved,&player,sizeof saved));
    }
    /* NOPs count towards the command budget even though they advance no time. */
    uint8_t *data=calloc(2000260u,1);CHECK(data);const uint8_t first[]={0xbb,1,0x1f};
    size_t size=image(data,first,sizeof first,1773447);size+=1999998u;data[size++]=0x66;put32(data+4,(uint32_t)size-4);
    Atari8VgmInfo info;CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_OK&&info.commands==2000000u);
    data[size-1]=0;data[size++]=0x66;put32(data+4,(uint32_t)size-4);
    CHECK(atari8_vgm_parse(data,size,&info)==ATARI8_VGM_LIMIT);free(data);
    puts("PASS: VGM NOP validation: three versions, zero waits, loop on NOP, atomic undefined-command refusal and exact 2M-command budget");
}
static void reserved_pcm(void)
{
    const unsigned versions[]={0x161,0x170,0x171},clocks[]={1512000,1789773},rates[]={8000,44100,48000,192000};
    unsigned cases=0;uint64_t total=0;
    for(unsigned version=0;version<3;++version)for(unsigned dual=0;dual<2;++dual)
    for(unsigned clock=0;clock<2;++clock)for(unsigned rate=0;rate<4;++rate)for(unsigned mode=0;mode<3;++mode)for(unsigned nop=0;nop<2;++nop){
        uint8_t a[2048],b[2048],plain[64],decorated[1600];size_t na=0,nb=0;
        const uint8_t intro[]={0xbb,0,71,0xbb,1,0xaf,0x61,17,0};
        const uint8_t loop[]={0xbb,0,93,0x61,37,0,0xbb,1,0xa7,0x61,41,0};
        memcpy(plain,intro,sizeof intro);na+=sizeof intro;
        nb+=padding_bytes(decorated+nb,nop!=0);memcpy(decorated+nb,intro,sizeof intro);nb+=sizeof intro;
        if(dual){const uint8_t right[]={0xbb,0x80,39,0xbb,0x81,0xa9};memcpy(plain+na,right,sizeof right);na+=sizeof right;memcpy(decorated+nb,right,sizeof right);nb+=sizeof right;}
        size_t la=na,lb=nb;nb+=padding_bytes(decorated+nb,nop!=0);
        memcpy(plain+na,loop,sizeof loop);na+=sizeof loop;
        memcpy(decorated+nb,loop,sizeof loop);nb+=sizeof loop;nb+=padding_bytes(decorated+nb,nop!=0);
        plain[na++]=0x66;decorated[nb++]=0x66;
        na=image(a,plain,na,clocks[clock]|(dual?0x40000000u:0u));nb=image(b,decorated,nb,clocks[clock]|(dual?0x40000000u:0u));
        put32(a+8,versions[version]);put32(b+8,versions[version]);put32(a+0x1c,(uint32_t)(256+la-0x1c));put32(b+0x1c,(uint32_t)(256+lb-0x1c));
        put32(a+0x18,95);put32(b+0x18,95);put32(a+0x20,78);put32(b+0x20,78);
        Atari8Vgm x,y;CHECK(atari8_vgm_open(&x,a,na,rates[rate])==ATARI8_VGM_OK&&atari8_vgm_open(&y,b,nb,rates[rate])==ATARI8_VGM_OK);
        CHECK(x.info.ticks==y.info.ticks&&x.info.loop_ticks==y.info.loop_ticks);
        if(mode==2){CHECK(atari8_vgm_set_infinite(&x)==ATARI8_VGM_OK&&atari8_vgm_set_infinite(&y)==ATARI8_VGM_OK);}
        else CHECK(atari8_vgm_set_loops(&x,mode?2:0)==ATARI8_VGM_OK&&atari8_vgm_set_loops(&y,mode?2:0)==ATARI8_VGM_OK);
        size_t frames=mode==2?1024u:(size_t)x.length;CHECK(frames&&frames<2048);int16_t expected[2048][2],out[2];
        for(size_t i=0;i<frames;++i){CHECK(atari8_vgm_next(&x,expected[i])==ATARI8_VGM_OK&&atari8_vgm_next(&y,out)==ATARI8_VGM_OK);
            CHECK(!memcmp(out,expected[i],sizeof out)&&!memcmp(&x.core,&y.core,sizeof x.core)&&x.ticks==y.ticks&&x.cycle==y.cycle);}
        if(mode!=2)CHECK(atari8_vgm_next(&x,out)==ATARI8_VGM_EOF&&atari8_vgm_next(&y,out)==ATARI8_VGM_EOF);
        uint64_t targets[]={frames/2u,0,frames-1u};for(unsigned t=0;t<3;++t){CHECK(atari8_vgm_seek(&y,targets[t])==ATARI8_VGM_OK);
            size_t count=frames-targets[t];if(count>17)count=17;for(size_t i=0;i<count;++i)CHECK(atari8_vgm_next(&y,out)==ATARI8_VGM_OK&&!memcmp(out,expected[targets[t]+i],sizeof out));}
        ++cases;total+=frames;
    }
    printf("PASS: VGM reserved/NOP command neutrality: %u configurations, %llu frames; exact PCM/core/timeline, mono/dual, finite/infinite loops, seek/reset\n",cases,(unsigned long long)total);
}

int main(void)
{
    const unsigned clocks[]={1773447,1789772,1789773,1512000};
    const unsigned rates[]={8000,44100,48000,192000};
    for (unsigned c=0;c<4;++c) for (unsigned r=0;r<4;++r) { timeline(clocks[c],rates[r]); dual_pokey(clocks[c],rates[r]); }
    reserved_validation(); nop_validation(); reserved_pcm(); inverse_clock_commands(); volume_modifiers(); clock_api(); waits(); invalid(); budgets(); native_loops(); sub_sample_loops();
    puts("PASS: VGM POKEY parse, rational timing, shared PCM, seek and malformed input"); return 0;
}
