/* Optional diagnostic of a clock-only switch followed by a rapid return.
 * C012294 is supplied externally, never bundled. Register-driven preambles;
 * no injected counters. --diagnostic reports differences; --strict
 * fails on any raw/latch/selected-IRQ difference. --extended is strict and
 * also checks selected delays at and beyond both divider boundaries. Neither infers analog PCM.
 * --zero-delay strictly checks only the operational no-clock return.
 * Return delay 0 means no intervening master clock. The window is bounded,
 * not complete playback of a long slow high-byte period. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{
    ad_pokey_write(r,reg,v);
    if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v)){
        fputs("FAIL register write\n",stderr);exit(2);
    }
}
static unsigned difference(ad_pokey *r,const Atari8Pokey *p,unsigned mask)
{
    unsigned result=0;uint8_t irq;
    for(unsigned ch=0;ch<4;++ch)if(r->out[ch]!=p->output[ch])result|=1u;
    for(unsigned ch=0;ch<2;++ch)if(r->highpass_latch[ch]!=p->filter_latch[ch])result|=2u;
    if(!atari8_pokey_read(p,14,&irq))exit(2);
    if((irq^ad_pokey_read(r,14))&mask)result|=4u;
    return result;
}
int main(int argc,char **argv)
{
    bool zero=argc==2&&!strcmp(argv[1],"--zero-delay");
    bool extended=argc==2&&!strcmp(argv[1],"--extended");
    bool strict=zero||extended||(argc==2&&!strcmp(argv[1],"--strict"));
    if(argc!=2||(!strict&&strcmp(argv[1],"--diagnostic")))return 2;
    const unsigned frequencies[]={0,1,7,31,255};
    uint64_t cases[2]={0},bad[2][3]={{0}},zero_delay[2][3]={{0}},clocks=0;
    for(unsigned direction=0;direction<2;++direction)
    for(unsigned slow=0;slow<2;++slow)for(unsigned low=0;low<4;low+=2)
    for(unsigned mode=0;mode<8;++mode)for(unsigned fi=0;fi<5;++fi)for(unsigned high=0;high<2;++high){
        ad_pokey br;Atari8Pokey bp;
        ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,false);bp.experimental_stimer=true;
        wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
        unsigned bit=low?0x20u:0x40u,ctl=(low?8u:16u)|slow|(low?2u:6u)|(direction?bit:0u);
        unsigned period=slow?114u:28u,base=1000u+2u*((high<<8)+frequencies[fi]+1u)*period;
        unsigned mask=low?4u:3u;
        wr(&br,&bp,8,ctl);
        for(unsigned ch=0;ch<4;++ch){
            wr(&br,&bp,2u*ch,ch==low?frequencies[fi]:ch==low+1u?high:7u);
            wr(&br,&bp,2u*ch+1u,ch==low||ch==low+1u?(mode<<5)|15u:0xafu);
        }
        wr(&br,&bp,15,3);wr(&br,&bp,9,0);
        for(unsigned pre=0;pre<base+114u;++pre){
            ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
            if(difference(&br,&bp,0)){
                fprintf(stderr,"FAIL preamble dir=%u slow=%u low=%u mode=%u freq=%u high=%u pre=%u\n",
                    direction,slow,low,mode,frequencies[fi],high,pre);return 2;
            }
            if(pre<base)continue;
            const unsigned delays[]={0,1,2,3,4,5,6,7,8,16,27,28,29,113,114,115,228};
            for(unsigned index=0;index<(zero?1u:extended?17u:9u);++index){
                unsigned delay=delays[index];
                ad_pokey r=br;Atari8Pokey p=bp;unsigned seen=0;
                wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,8,ctl^bit);++cases[direction];
                for(unsigned t=0;t<512u;++t){
                    if(t==delay)wr(&r,&p,8,ctl);
                    ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
                    unsigned delta=difference(&r,&p,mask);
                    for(unsigned kind=0;kind<3;++kind)if((delta&(1u<<kind))&&!(seen&(1u<<kind))){
                        if(!bad[direction][kind]){
                            printf("FIRST dir=%u kind=%s slow=%u low=%u mode=%u freq=%u high=%u prelude=%u delay=%u cycle=%u\n",
                                direction,kind==0?"raw":kind==1?"filter":"irq",slow,low,mode,frequencies[fi],high,pre+1u,delay,t+1u);
                        }
                        ++bad[direction][kind];if(!delay)++zero_delay[direction][kind];
                    }
                    seen|=delta;
                }
            }
        }
    }
    bool failed=false;
    for(unsigned direction=0;direction<2;++direction){
        printf("%s: clock return %s->%s->%s: %llu cases, raw=%llu filter=%llu irq=%llu; zero-delay raw=%llu filter=%llu irq=%llu\n",
            strict?((bad[direction][0]||bad[direction][1]||bad[direction][2])?"FAIL":"PASS"):"DIAGNOSTIC",
            direction?"fast":"slow",direction?"slow":"fast",direction?"fast":"slow",
            (unsigned long long)cases[direction],(unsigned long long)bad[direction][0],
            (unsigned long long)bad[direction][1],(unsigned long long)bad[direction][2],
            (unsigned long long)zero_delay[direction][0],(unsigned long long)zero_delay[direction][1],
            (unsigned long long)zero_delay[direction][2]);
        failed|=!cases[direction]||bad[direction][0]||bad[direction][1]||bad[direction][2];
    }
    printf("Compared %llu clocks; every case runs 512 clocks, independent of the first difference; no analog/whole-song claim\n",(unsigned long long)clocks);
    return strict&&failed?1:0;
}
