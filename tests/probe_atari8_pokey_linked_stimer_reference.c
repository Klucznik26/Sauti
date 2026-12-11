/* Optional independent linked-timer STIMER regression. C012294 is supplied
 * separately, not bundled. Register-driven Init/STIMER preambles only.
 * All profiles compare four raw outputs and the selected high timer IRQST
 * bit every clock; filter profiles also compare both latches. Other IRQ
 * sources, pin-level IRQEN latency and analog PCM are outside this test. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,reg,v)){fputs("FAIL register write\n",stderr);exit(1);}}
static int matrix(bool fast,bool writes,bool filters){unsigned freq[]={0,1,7,31,255},cases=0;unsigned long long clocks=0;
for(unsigned slow=0;slow<2;slow++)for(unsigned low=0;low<4;low+=2)for(unsigned mode=0;mode<8;mode++)for(unsigned lf=0;lf<5;lf++)for(unsigned high=0;high<2;high++){
 if(writes&&mode!=5u)continue;
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=(low?8u:16u)|slow|(fast?(low?0x20u:0x40u):0u)|(filters?(low?2u:6u):0u);wr(&br,&bp,8,ctl);
 for(unsigned ch=0;ch<4;ch++){wr(&br,&bp,2*ch,ch==low?freq[lf]:ch==low+1?high:7);wr(&br,&bp,2*ch+1,(mode<<5)|15);}
 wr(&br,&bp,15,3);wr(&br,&bp,9,0);
 for(unsigned pre=0;pre<1140;pre++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  for(unsigned ch=0;ch<4;ch++)if(br.out[ch]!=bp.output[ch]){fprintf(stderr,"FAIL preamble\n");return 2;}
  if(pre<1026)continue;
  for(unsigned again=0;again<8;again++)for(unsigned change=0;change<(writes?16u:1u);change++){
   const int at[]={-1,0,1,2,3,4,7,8};ad_pokey r=br;Atari8Pokey p=bp;unsigned mask=low?4:2;wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,9,0);++cases;
   for(unsigned t=0;t<128;t++){
    if(at[again]>=0&&t==(unsigned)at[again])wr(&r,&p,9,0);
    if(change&&t==(change-1u)%5u){if(change<=5u)wr(&r,&p,2u*low,31);else if(change<=10u)wr(&r,&p,2u*low+2u,1);else{wr(&r,&p,2u*low,7);wr(&r,&p,2u*low+2u,1);}}
    ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
    uint8_t irq;atari8_pokey_read(&p,14,&irq);if((irq^ad_pokey_read(&r,14))&mask){fprintf(stderr,"FAIL irq slow%u low%u mode%u f%u high%u pre%u repeat%d t%u irq%02x/%02x\n",slow,low,mode,freq[lf],high,pre,at[again],t+1,irq,ad_pokey_read(&r,14));return 3;}
    if(filters)for(unsigned ch=0;ch<2;ch++)if(r.highpass_latch[ch]!=p.filter_latch[ch]){fprintf(stderr,"FAIL linked STIMER filter %u\n",ch);return 4;}
    for(unsigned ch=0;ch<4;ch++)if(r.out[ch]!=p.output[ch]){fprintf(stderr,"FAIL raw%u slow%u low%u mode%u freq%u high%u pre%u phase%u/%u repeat%d t%u cnt%u/%u hd%u sd%u\n",ch,slow,low,mode,freq[lf],high,pre,bp.phase28,bp.phase114,at[again],t+1,p.counter[low],p.counter[low+1],p.slow_high_delay[low+1],p.stimer_delay);return 1;}
   }
  }
 }
}
printf("PASS: linked %s STIMER%s%s: %u cases, %llu clocks; both pairs/dividers, waveform/high IRQ, 114 phases, accepted/absorbed/repeated strobes\n",fast?"fast":"slow",writes?" AUDF writes":"",filters?" filters":"",cases,clocks);return 0;}

int main(void)
{
    if(matrix(false,false,false)||matrix(true,false,false)||
       matrix(false,true,false)||matrix(false,false,true))return 1;
    puts("PASS: linked STIMER repeated-reset reference suite");return 0;
}
