/* Optional independent long high-byte countdowns after a clock return.
 * C012294 supplied externally, not bundled. Fixed input-derived windows
 * include initial partial time plus at least two subsequent high reloads.
 * Pure tones expose every output edge; no analog/IRQEN pin claim. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v))exit(2);}
int main(void)
{
    const unsigned lows[]={0,255},highs[]={7,255},delays[]={1,4,8};
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned dir=0;dir<2;++dir)for(unsigned slow=0;slow<2;++slow)
    for(unsigned low=0;low<4;low+=2)for(unsigned li=0;li<2;++li)
    for(unsigned hi=0;hi<2;++hi)for(unsigned di=0;di<3;++di){
        ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,false);p.experimental_stimer=true;
        wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
        unsigned bit=low?0x20u:0x40u,ctl=(low?8u:16u)|slow|(low?2u:6u)|(dir?bit:0u),mask=low?4u:3u;
        wr(&r,&p,8,ctl);
        for(unsigned ch=0;ch<4;++ch){wr(&r,&p,2u*ch,ch==low?lows[li]:ch==low+1u?highs[hi]:7u);wr(&r,&p,2u*ch+1u,0xaf);}
        wr(&r,&p,15,3);wr(&r,&p,9,0);
        for(unsigned t=0;t<1085u;++t){
            ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
            for(unsigned ch=0;ch<4;++ch)if(r.out[ch]!=p.output[ch]){fputs("FAIL preamble\n",stderr);return 2;}
        }
        wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,8,ctl^bit);
        unsigned period=slow?114u:28u;
        uint64_t bound=3u*((highs[hi]<<8)+lows[li]+1u)*(dir?1u:period)+1024u;
        for(uint64_t t=0;t<bound;++t){
            if(t==delays[di])wr(&r,&p,8,ctl);
            ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
            unsigned difference=0;uint8_t irq;
            for(unsigned ch=0;ch<4;++ch)if(r.out[ch]!=p.output[ch])difference|=1u;
            for(unsigned ch=0;ch<2;++ch)if(r.highpass_latch[ch]!=p.filter_latch[ch])difference|=2u;
            if(!atari8_pokey_read(&p,14,&irq))return 2;
            if((irq^ad_pokey_read(&r,14))&mask)difference|=4u;
            if(difference){fprintf(stderr,"FAIL long return dir=%u slow=%u low=%u AUDF=%u/%u delay=%u cycle=%llu kind=%u\n",
                dir,slow,low,lows[li],highs[hi],delays[di],(unsigned long long)t+1u,difference);return 1;}
        }
        ++cases;
    }
    printf("PASS: long clock-return tails: %u configurations, %llu clocks; AUDF low 0/255, high 7/255, both pairs/directions/dividers, four outputs/both latches/selected IRQ, initial tail and two high reloads\n",cases,(unsigned long long)clocks);
    return cases?0:2;
}
