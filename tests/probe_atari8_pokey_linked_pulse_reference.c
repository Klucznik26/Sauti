/* Optional independent clock-only switch matrix. C012294 is supplied
 * separately, not bundled. Standard Init/STIMER preambles, no injected
 * counters. Covers nonterminal pulses in flight; terminal borrows remain
 * separate. Both filters are included for their respective pairs. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void write_both(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned value){ad_pokey_write(r,reg,value);if(!atari8_pokey_write(p,reg,value)){fputs("FAIL register write\n",stderr);exit(1);}}
static int equal(const ad_pokey *r,const Atari8Pokey *p,unsigned low,unsigned filter){return r->out[low]==p->output[low]&&r->out[low+1]==p->output[low+1]&&(!filter||r->highpass_latch[filter-1]==p->filter_latch[filter-1]);}
int main(int argc,char **argv){
int diagnostic=argc==2&&!strcmp(argv[1],"--joined-filter1-diagnostic");
int single=diagnostic||(argc==2&&!strcmp(argv[1],"--joined-filter1-test"));
if(argc!=1&&!single)return 2;
unsigned freq[]={0,1,7,31,255},changed[]={0,1,7,255},cases=0,bases=0;unsigned long long clocks=0;
for(unsigned slow=0;slow<2;slow++)for(unsigned low=0;low<4;low+=2)for(unsigned mode=0;mode<8;mode++)
for(unsigned f=0;f<5;f++)for(unsigned high=0;high<2;high++)for(unsigned filter=0;filter<2;filter++){
 if(single&&(slow||low||mode||f!=1u||high||!filter))continue;
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 write_both(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=(low?8:16)|slow|(filter?(low?2:4):0),latch=filter?(low?2:1):0;
 write_both(&br,&bp,8,ctl);
 for(unsigned ch=0;ch<4;ch++){write_both(&br,&bp,2*ch,ch==low?freq[f]:(ch==low+1?high:7));write_both(&br,&bp,2*ch+1,ch==low?(mode<<5)|15:0xaf);}
 write_both(&br,&bp,15,3);write_both(&br,&bp,9,0);
 for(unsigned t=0;t<1114;t++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  if(!equal(&br,&bp,low,latch)){
   if(diagnostic){printf("DIAGNOSTIC: joined-source filter 1 preamble: first mismatch at clock %u (no clock switch); Init 64, AUDF=1/0, AUDCTL=0x14, AUDC=0x0F/0xAF, source/clock AUDF=7; latch=%u/%u\n",t+1u,bp.filter_latch[0],br.highpass_latch[0]);return 0;}
   fprintf(stderr,"preamble fail low%u slow%u mode%u f%u high%u filter%u t%u\n",low,slow,mode,freq[f],high,filter,t);return 2;}
  if(single||t<1000)continue;
  unsigned period=slow?114:28,phase=slow?bp.phase114:bp.phase28,d=(period-phase)%period;
  if(d<1||d>4||bp.counter[low]<=1||bp.counter[low]>256||bp.counter[low+1]<bp.counter[low]||(bp.counter[low+1]-bp.counter[low])%256||bp.fast_borrow[low]||bp.fast_borrow[low+1]||bp.slow_high_delay[low+1]||bp.slow_pair_event[low+1])continue;
  ++bases;
  for(unsigned change=0;change<10;change++)for(unsigned when=0;when<5;when++){
   if(!change&&when)continue;
   ad_pokey r=br;Atari8Pokey p=bp;write_both(&r,&p,8,ctl|(low?0x20:0x40));++cases;
   if(p.counter[low]!=bp.counter[low]+3u||p.counter[low+1]!=bp.counter[low+1]+6u){fputs("FAIL converted counters\n",stderr);return 1;}
   for(unsigned step=0;step<1536;step++){
    if(change&&step==when){if(change==9)write_both(&r,&p,9,0);else write_both(&r,&p,2*(low+(change>4)),changed[(change-1)%4]);}
    ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
    if(!equal(&r,&p,low,latch)){fprintf(stderr,"FAIL low%u slow%u mode%u f%u high%u filter%u pre%u d%u lo%u hi%u change%u when%u step%u out%u%u/%u%u latch%u/%u\n",low,slow,mode,freq[f],high,filter,t,d,bp.counter[low],bp.counter[low+1],change,when,step,p.output[low],p.output[low+1],r.out[low],r.out[low+1],latch?p.filter_latch[latch-1]:0,latch?r.highpass_latch[latch-1]:0);return 1;}
   }
  }
 }
}
if(single){puts("PASS: former joined-source filter 1 preamble: 1114 clocks, exact waveform/latch comparison");return 0;}
if(!bases||!cases)return 2;
printf("PASS: linked slow-to-fast pulse preservation: %u preambles, %u cases, %llu waveform/latch clocks; both pairs/dividers, eight distortions, AUDF writes and STIMER; terminal low borrows excluded\n",bases,cases,clocks);return 0;}
