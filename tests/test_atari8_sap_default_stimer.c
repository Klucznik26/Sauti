/* Default SAP must keep physical STIMER across INIT, buffering and seek.
 * The authored player enables IRQEN before STIMER and exposes IRQST through
 * volume-only output. Independent physical timer deadlines are covered by
 * test_atari8_pokey_stimer_irq; this is the SAP routing regression. */
#include "../src/decoders/retro/atari8/atari8_sapb_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x); exit(1); } } while (0)
typedef struct { int16_t pcm[4096][2]; size_t count; } Capture;
static void capture(void *context,const int16_t pcm[2])
{
    Capture *c=context;
    if (c->count<4096) memcpy(c->pcm[c->count++],pcm,sizeof(c->pcm[0]));
}
static void store(uint8_t *code,size_t *n,unsigned reg,unsigned value)
{
    const uint8_t bytes[]={0xa9,(uint8_t)value,0x8d,(uint8_t)reg,0xd2};
    memcpy(code+*n,bytes,sizeof bytes); *n+=sizeof bytes;
}
static size_t fixture(uint8_t *data,bool stereo,bool ntsc)
{
    int h=snprintf((char *)data,256,"SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\n%s%s",stereo?"STEREO\r\n":"",ntsc?"NTSC\r\n":"");
    CHECK(h>0 && h<256);
    uint8_t code[512]={0}; size_t n=0;
    code[n++]=0x78; /* SEI: read IRQST without interrupt-vector dependencies. */
    for (unsigned chip=0;chip<(stereo?2u:1u);++chip) {
        unsigned base=16u*chip;
        store(code,&n,base+15,3); store(code,&n,base+8,0x40);
        store(code,&n,base,31); store(code,&n,base+1,0x1f);
        store(code,&n,base+9,0); store(code,&n,base+14,1);
    }
    code[n]=0x60; n=256;
    for (unsigned chip=0;chip<(stereo?2u:1u);++chip) {
        unsigned base=16u*chip;
        store(code,&n,base+14,0); store(code,&n,base+14,1); store(code,&n,base+9,0);
        code[n++]=0xa2; code[n++]=32; /* LDX #32 */
        size_t loop=n;
        const uint8_t body[]={0xad,(uint8_t)(base+14),0xd2,0x29,1,0x09,0x1e,0x8d,(uint8_t)(base+1),0xd2,0xca,0xd0,0};
        memcpy(code+n,body,sizeof body); n+=sizeof body;
        code[n-1]=(uint8_t)(loop-n);
    }
    code[n++]=0x60;
    const uint8_t segment[]={0xff,0xff,0,0x20,(uint8_t)(n-1),(uint8_t)(0x20+(n-1)/256u)};
    memcpy(data+h,segment,sizeof segment); memcpy(data+h+sizeof segment,code,n);
    return (size_t)h+sizeof segment+n;
}
static void render(Capture *out,const uint8_t *data,size_t size,uint32_t rate,bool restart,int model)
{
    Atari8Sapb *s=malloc(sizeof *s); CHECK(s); memset(out,0,sizeof *out);
    Atari8SapbResult r=model<0 ? atari8_sapb_open_mode(s,data,size,0,rate,capture,out,restart) :
        atari8_sapb_open_model(s,data,size,0,rate,capture,out,restart,(unsigned)model);
    CHECK(r==ATARI8_SAPB_OK);
    while (out->count<4096) CHECK(atari8_sapb_interval(s)==ATARI8_SAPB_OK);
    free(s);
}
int main(void)
{
    uint8_t data[1024]; Capture *physical=malloc(sizeof *physical),*legacy=malloc(sizeof *legacy),*normal=malloc(sizeof *normal);
    CHECK(physical && legacy && normal); unsigned cases=0,distinguished=0;
    const uint32_t rates[]={8000,48000};
    for (unsigned stereo=0;stereo<2;++stereo) for (unsigned ntsc=0;ntsc<2;++ntsc)
    for (unsigned mode=0;mode<2;++mode) for (unsigned rate=0;rate<2;++rate) {
        size_t size=fixture(data,stereo!=0,ntsc!=0);
        render(physical,data,size,rates[rate],mode!=0,ATARI8_TIMING_STIMER);
        render(legacy,data,size,rates[rate],mode!=0,0);
        render(normal,data,size,rates[rate],mode!=0,-1);
        CHECK(!memcmp(normal->pcm,physical->pcm,sizeof physical->pcm));
        bool differs=memcmp(legacy->pcm,physical->pcm,sizeof physical->pcm)!=0;
        /* This program exposes different deadlines in every PAL phase.
         * Some NTSC phases sample equal values, so they check routing and
         * replay consistency without claiming a legacy discriminator. */
        if (!ntsc) CHECK(differs);
        distinguished+=differs;
        Atari8SapbStream *stream=NULL;
        CHECK(atari8_sapb_stream_open(&stream,data,size,0,rates[rate],false,mode!=0)==ATARI8_SAPB_OK);
        memset(data,0,size); int16_t pcm[257][2]; size_t got;
        for (size_t pos=0;pos<4096;) {
            size_t count=4096-pos<257?4096-pos:257;
            CHECK(atari8_sapb_stream_read(stream,pcm,count,&got)==ATARI8_SAPB_OK && got==count);
            CHECK(!memcmp(pcm,physical->pcm+pos,count*sizeof *pcm)); pos+=count;
        }
        const unsigned targets[]={1,2039,0,3970};
        for (unsigned i=0;i<sizeof targets/sizeof *targets;++i) {
            CHECK(atari8_sapb_stream_seek(stream,targets[i])==ATARI8_SAPB_OK);
            CHECK(atari8_sapb_stream_read(stream,pcm,100,&got)==ATARI8_SAPB_OK && got==100);
            CHECK(!memcmp(pcm,physical->pcm+targets[i],100*sizeof *pcm));
        }
        atari8_sapb_stream_close(stream); ++cases;
    }
    CHECK(cases==16);
    printf("PASS: default SAP physical STIMER: %u configurations; %u distinguish legacy IRQEN-before-STIMER PCM, owned buffered chunks and fresh seek/reset\n",cases,distinguished);
    free(physical);free(legacy);free(normal);return 0;
}
