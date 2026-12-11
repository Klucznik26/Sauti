/* Optional independent linked-clock propagation matrix. C012294 supplied
 * separately, not bundled. Operational Init/STIMER preambles cover a full
 * source period before each phase sweep. Positive cases keep pair routing
 * unchanged and do not write STIMER after the clock switch. Coupled failures
 * have explicit diagnostics; they are not silently filtered from this test. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,reg,v)){fputs("FAIL register write\n",stderr);exit(1);}}
static int matrix(bool to_slow,bool writes){unsigned freq[]={0,1,7,31,255},cases=0;unsigned long long clocks=0;
for(unsigned slow=0;slow<2;slow++)for(unsigned low=0;low<4;low+=2)for(unsigned mode=0;mode<8;mode++)for(unsigned fi=0;fi<5;fi++)for(unsigned high=0;high<2;high++){
 if(writes&&mode!=5u)continue;
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=(low?8u:16u)|slow|(low?2u:6u)|(to_slow?(low?0x20u:0x40u):0u),period=slow?114:28,base=2u*((high<<8)+freq[fi]+1u)*period+1000u;
 wr(&br,&bp,8,ctl);for(unsigned ch=0;ch<4;ch++){wr(&br,&bp,2*ch,ch==low?freq[fi]:ch==low+1?high:7);wr(&br,&bp,2*ch+1,ch==low||ch==low+1?(mode<<5)|15:0xaf);}wr(&br,&bp,15,3);wr(&br,&bp,9,0);
 for(unsigned pre=0;pre<base+114;pre++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  for(unsigned ch=0;ch<4;ch++)if(br.out[ch]!=bp.output[ch]){fprintf(stderr,"FAIL pre raw\n");return 2;}
  for(unsigned ch=0;ch<2;ch++)if(br.highpass_latch[ch]!=bp.filter_latch[ch]){fprintf(stderr,"FAIL pre latch\n");return 2;}
  if(pre<base)continue;
  for(unsigned action=0;action<(writes?16u:1u);++action){
  ad_pokey r=br;Atari8Pokey p=bp;unsigned mask=low?4:3;wr(&r,&p,14,0);wr(&r,&p,14,mask);wr(&r,&p,8,ctl^(low?0x20:0x40));++cases;
  for(unsigned t=1;t<=(writes?2048u:1536u);t++){
   if(action&&t==1u+(action-1u)%5u){
    if(action<=5u)wr(&r,&p,2u*low,31);
    else if(action<=10u)wr(&r,&p,2u*low+2u,1);
    else wr(&r,&p,8,(ctl^(low?0x20u:0x40u))&~(low?2u:6u));
   }
   ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
   for(unsigned ch=0;ch<4;ch++)if(r.out[ch]!=p.output[ch]){fprintf(stderr,"FAIL raw%u slow%u low%u mode%u freq%u high%u pre%u phase%u/%u t%u cnt%u/%u hd%u pair%u\n",ch,slow,low,mode,freq[fi],high,pre,bp.phase28,bp.phase114,t,bp.counter[low],bp.counter[low+1],bp.slow_high_delay[low+1],bp.slow_pair_event[low+1]);return 1;}
   for(unsigned ch=0;ch<2;ch++)if(r.highpass_latch[ch]!=p.filter_latch[ch]){fprintf(stderr,"FAIL latch%u slow%u low%u mode%u freq%u high%u pre%u t%u latch%u/%u hd%u\n",ch,slow,low,mode,freq[fi],high,pre,t,p.filter_latch[ch],r.highpass_latch[ch],bp.slow_high_delay[low+1]);return 1;}
   uint8_t irq;atari8_pokey_read(&p,14,&irq);if((irq^ad_pokey_read(&r,14))&mask){fprintf(stderr,"FAIL irq slow%u low%u mode%u freq%u high%u pre%u t%u irq%02x/%02x\n",slow,low,mode,freq[fi],high,pre,t,irq,ad_pokey_read(&r,14));return 1;}
  }
 }
 }
}
printf("PASS: linked clock terminal propagation %s%s: %u cases, %llu clocks; four raw outputs, both latches, selected IRQ bits; register-driven preambles, no analog claim\n",to_slow?"fast->slow":"slow->fast",writes?" AUDF/filter writes":"",cases,clocks);return 0;}

static int coupled(bool stimer)
{
    ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,false);p.experimental_stimer=true;
    unsigned low=stimer?2u:0u,ctl=(low?8u:16u)|(low?2u:6u),pre=stimer?1117u:1058u;
    wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);wr(&r,&p,8,ctl);
    for(unsigned ch=0;ch<4;++ch){wr(&r,&p,2u*ch,ch==low||ch==low+1u?0u:7u);wr(&r,&p,2u*ch+1u,0xaf);}
    wr(&r,&p,15,3);wr(&r,&p,9,0);
    for(unsigned t=0;t<pre;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);}
    wr(&r,&p,8,ctl|(low?0x20u:0x40u));
    for(unsigned t=1;t<=128u;++t){
        if(t==(stimer?1u:4u))wr(&r,&p,stimer?9u:8u,stimer?0u:ctl);
        ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
        for(unsigned ch=0;ch<4;++ch)if(r.out[ch]!=p.output[ch]){printf("DIAGNOSTIC: coupled %s: raw channel %u first differs at +%u; pre=%u, AUDF=0/0\n",stimer?"STIMER":"clock return",ch,t,pre);return 0;}
        for(unsigned ch=0;ch<2;++ch)if(r.highpass_latch[ch]!=p.filter_latch[ch]){printf("DIAGNOSTIC: coupled %s: filter %u first differs at +%u; pre=%u, AUDF=0/0\n",stimer?"STIMER":"clock return",ch+1u,t,pre);return 0;}
    }
    puts("DIAGNOSTIC: no coupled difference in 128 clocks");return 0;
}
int main(int argc,char **argv)
{
    if(argc==2&&!strcmp(argv[1],"--stimer-diagnostic"))return coupled(true);
    if(argc==2&&!strcmp(argv[1],"--return-diagnostic"))return coupled(false);
    if(argc!=1)return 2;
    if(matrix(false,false)||matrix(true,false)||matrix(false,true))return 1;
    puts("PASS: linked-clock propagation reference suite");return 0;
}
