/* Optional C012294 oracle; reference implementation is never bundled.
 * --golden derives waveform/filter/linear-level/IRQ fingerprints solely from
 * the reference. --regression requires matching four raw outputs, both
 * latches, the weighted level and selected timer IRQ status.
 * --diagnostic/--strict sweep both pairs and all neighboring phases, including still failing preambles.
 * No counters or pipeline fields are injected into either implementation. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_slow_unjoin_cases.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v))exit(2);}
static unsigned difference(ad_pokey *r,const Atari8Pokey *p,unsigned mask)
{
    unsigned d=0;uint8_t irq=0;
    for(unsigned ch=0;ch<4;++ch)if(r->out[ch]!=p->output[ch])d|=1u;
    for(unsigned ch=0;ch<2;++ch)if(r->highpass_latch[ch]!=p->filter_latch[ch])d|=2u;
    if(!atari8_pokey_read(p,14,&irq))exit(2);
    if((irq^ad_pokey_read(r,14))&mask)d|=4u;
    return d;
}
static void initialize(ad_pokey *r,Atari8Pokey *p,unsigned low,unsigned slow,
    unsigned mode,unsigned freq,unsigned high,bool ntsc)
{
    ad_pokey_init(r,ntsc?1789790u:1773447u,48000);atari8_pokey_reset(p,ntsc);p->experimental_stimer=true;
    wr(r,p,15,0);ad_pokey_advance(r,64);atari8_pokey_step(p,64);
    wr(r,p,8,(low?8u:16u)|slow|6u);
    for(unsigned ch=0;ch<4;++ch){
        wr(r,p,2u*ch,ch==low?freq:ch==low+1u?high:7u);
        wr(r,p,2u*ch+1u,ch==low||ch==low+1u?(mode<<5)|15u:0xafu);
    }
    wr(r,p,15,3);wr(r,p,9,0);
}
static unsigned reference_level(const ad_pokey *r)
{return 15u*((r->out[0]^r->highpass_latch[0])+(r->out[1]^r->highpass_latch[1])+r->out[2]+r->out[3]);}
static uint64_t hash_reference(uint64_t h,ad_pokey *r,unsigned mask)
{
    unsigned bits=0;for(unsigned ch=0;ch<4;++ch)bits|=r->out[ch]<<ch;
    bits|=r->highpass_latch[0]<<4;bits|=r->highpass_latch[1]<<5;
    h^=bits;h*=UINT64_C(1099511628211);
    h^=reference_level(r);h*=UINT64_C(1099511628211);
    h^=ad_pokey_read(r,14)&mask;h*=UINT64_C(1099511628211);
    return h;
}
static int regression(bool golden)
{
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<(golden?1u:2u);++ntsc)
    for(unsigned i=0;i<sizeof slow_unjoin_cases/sizeof slow_unjoin_cases[0];++i){
        const unsigned *c=slow_unjoin_cases[i];ad_pokey r;Atari8Pokey p;
        initialize(&r,&p,c[4],c[0],c[1],c[2],c[5],ntsc!=0);
        unsigned period=c[0]?114u:28u;
        unsigned pre=1000u+2u*((c[5]<<8)+c[2]+1u)*period+c[3]+1u;
        unsigned mask=c[4]?4u:3u;
        uint64_t h=UINT64_C(14695981039346656037);
        for(unsigned t=0;t<pre;++t){
            ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
            if(!golden&&(difference(&r,&p,0)||reference_level(&r)!=atari8_pokey_level(&p))){fprintf(stderr,"FAIL preamble case=%u t=%u\n",i,t);return 1;}
            h=hash_reference(h,&r,0);
        }
        wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,8,c[0]|6u);
        unsigned span=(c[2]+1u)*period+512u;
        for(unsigned t=0;t<span;++t){
            ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
            unsigned d=difference(&r,&p,mask);
            if(!golden&&(d||reference_level(&r)!=atari8_pokey_level(&p))){
                fprintf(stderr,"FAIL slow unjoin case=%u ntsc=%u t=%u raw/filter/irq=%u\n",i,ntsc,t+1u,d);return 1;
            }
            h=hash_reference(h,&r,mask);
        }
        ++cases;
        if(golden)printf("UINT64_C(0x%016llx),\n",(unsigned long long)h);
    }
    if(!golden)printf("PASS waveform/filter/level/selected IRQ: %u cases, %llu clocks\n",cases,(unsigned long long)clocks);
    return 0;
}
static int wide(bool strict)
{
    const unsigned frequencies[]={0,1,7,31,255};
    unsigned cases=0,bad[3]={0},preamble_bad=0;
    uint64_t clocks=0;
    for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)
    for(unsigned mode=0;mode<8;++mode)for(unsigned fi=0;fi<5;++fi)
    for(unsigned high=0;high<2;++high){
        ad_pokey br;Atari8Pokey bp;
        unsigned low=2u*pair,bit=pair?8u:16u,ctl=bit|slow|6u;
        unsigned period=slow?114u:28u,mask=pair?4u:3u;
        initialize(&br,&bp,low,slow,mode,frequencies[fi],high,false);
        unsigned base=1000u+2u*((high<<8)+frequencies[fi]+1u)*period;
        for(unsigned pre=0;pre<base+114u;++pre){
            ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
            unsigned before=difference(&br,&bp,0);
            if(before){
                printf("PREAMBLE pair=%u slow=%u mode=%u freq=%u high=%u t=%u raw/filter=%u\n",
                    pair,slow,mode,frequencies[fi],high,pre+1u,before);
                ++preamble_bad;break;
            }
            if(pre<base)continue;
            ad_pokey r=br;Atari8Pokey p=bp;
            wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,8,ctl^bit);
            unsigned seen=0,first[3]={0};
            unsigned span=(frequencies[fi]+1u)*period+512u;
            for(unsigned t=0;t<span;++t){
                ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
                unsigned d=difference(&r,&p,mask);
                for(unsigned k=0;k<3;++k)
                    if((d&(1u<<k))&&!(seen&(1u<<k)))first[k]=t+1u;
                seen|=d;
            }
            if(seen)printf("BAD %u %u %u %u %u %u mask %u first %u %u %u\n",
                pair,slow,mode,fi,high,pre-base,seen,first[0],first[1],first[2]);
            for(unsigned k=0;k<3;++k)if(seen&(1u<<k))++bad[k];
            ++cases;
        }
    }
    printf("%s TOTAL cases=%u raw=%u filter=%u irq=%u preamble_bad=%u clocks=%llu\n",
        strict?"STRICT":"DIAGNOSTIC",cases,bad[0],bad[1],bad[2],preamble_bad,
        (unsigned long long)clocks);
    return strict&&(bad[0]||bad[1]||bad[2]||preamble_bad)?1:0;
}

int main(int argc,char **argv)
{
    if(argc!=2)return 2;
    if(!strcmp(argv[1],"--golden"))return regression(true);
    if(!strcmp(argv[1],"--regression"))return regression(false);
    if(!strcmp(argv[1],"--diagnostic"))return wide(false);
    if(!strcmp(argv[1],"--strict"))return wide(true);
    return 2;
}
