/* Optional independent proof that the final clock of a high borrow uses
 * already sampled AUDF. Both registers change before the clock-mode write.
 * C012294 is supplied externally; no reference code is bundled. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdlib.h>
#include <stdio.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v){ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,reg,v)){fputs("FAIL register write\n",stderr);exit(1);}}
int main(void){unsigned freq[]={0,1,7,31,255},cases=0;unsigned long long clocks=0;
for(unsigned slow=0;slow<2;slow++)for(unsigned low=0;low<4;low+=2)for(unsigned mode=0;mode<8;mode++)for(unsigned fi=0;fi<5;fi++)for(unsigned high=0;high<2;high++){
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=(low?0x28u:0x50u)|slow|(low?2u:6u),period=slow?114:28,base=2u*((high<<8)+freq[fi]+1u)*period+1000u;
 wr(&br,&bp,8,ctl);for(unsigned ch=0;ch<4;ch++){wr(&br,&bp,2*ch,ch==low?freq[fi]:ch==low+1?high:7);wr(&br,&bp,2*ch+1,ch==low||ch==low+1?(mode<<5)|15:0xaf);}wr(&br,&bp,15,3);wr(&br,&bp,9,0);
 for(unsigned pre=0;pre<base+114;pre++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  for(unsigned ch=0;ch<4;ch++)if(br.out[ch]!=bp.output[ch]){fprintf(stderr,"FAIL pre raw\n");return 2;}
  for(unsigned ch=0;ch<2;ch++)if(br.highpass_latch[ch]!=bp.filter_latch[ch]){fprintf(stderr,"FAIL pre latch\n");return 2;}
  if(pre<base||bp.counter[low+1u]!=1u||!bp.fast_reload_valid[low+1u])continue;
  ad_pokey r=br;Atari8Pokey p=bp;unsigned mask=low?4:3;wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,2u*low,31);wr(&r,&p,2u*low+2u,1);wr(&r,&p,8,ctl^(low?0x20:0x40));++cases;
  for(unsigned t=1;t<=1536;t++){
   ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
   for(unsigned ch=0;ch<4;ch++)if(r.out[ch]!=p.output[ch]){fprintf(stderr,"FAIL raw%u slow%u low%u mode%u freq%u high%u pre%u phase%u/%u t%u cnt%u/%u hd%u pair%u\n",ch,slow,low,mode,freq[fi],high,pre,bp.phase28,bp.phase114,t,bp.counter[low],bp.counter[low+1],bp.slow_high_delay[low+1],bp.slow_pair_event[low+1]);return 1;}
   for(unsigned ch=0;ch<2;ch++)if(r.highpass_latch[ch]!=p.filter_latch[ch]){fprintf(stderr,"FAIL latch%u slow%u low%u mode%u freq%u high%u pre%u t%u latch%u/%u hd%u\n",ch,slow,low,mode,freq[fi],high,pre,t,p.filter_latch[ch],r.highpass_latch[ch],bp.slow_high_delay[low+1]);return 1;}
   uint8_t irq;atari8_pokey_read(&p,14,&irq);if((irq^ad_pokey_read(&r,14))&mask){fprintf(stderr,"FAIL irq slow%u low%u mode%u freq%u high%u pre%u t%u irq%02x/%02x\n",slow,low,mode,freq[fi],high,pre,t,irq,ad_pokey_read(&r,14));return 1;}
  }
 }
}
if(!cases)return 2;
printf("PASS: captured linked-pair AUDF before fast->slow: %u cases, %llu clocks; AUDF changed after sampling, four outputs, both latches and selected IRQ bits\n",cases,clocks);return 0;}
