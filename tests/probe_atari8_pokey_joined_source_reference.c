/* Optional independent joined-source filter and slow-relink comparisons.
 * C012294 is supplied externally, never bundled. Steady traces cover two
 * source periods; routing windows cover 256 clocks, with a separate full
 * initial-countdown/two-reload sweep for both pairs. Event STIMER profiles
 * include all four AUDF=0/1 pairs; the former minimum-period failure is
 * also available as a strict standalone regression.
 * All positive paths compare four raw outputs and, where applicable, both
 * filter latches. They do not prove analog PCM or complete AUDCTL support. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,reg,v)){fputs("FAIL register write\n",stderr);exit(1);}}
static int raw(const ad_pokey *r,const Atari8Pokey *p)
{for(unsigned i=0;i<4;i++)if(r->out[i]!=p->output[i])return 0;return 1;}
static int steady(void){unsigned cases=0;unsigned long long clocks=0;unsigned lowfreq[]={0,1,7,31,255},clockfreq[]={0,1,7,31};
for(unsigned slow=0;slow<2;slow++)for(unsigned fastsource=0;fastsource<2;fastsource++)for(unsigned fastclock=0;fastclock<2;fastclock++)
for(unsigned mode=0;mode<8;mode++)for(unsigned lf=0;lf<5;lf++)for(unsigned high=0;high<2;high++)for(unsigned cf=0;cf<4;cf++){
 ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
 wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
 unsigned ctl=0x16|slow|(fastsource?0x40:0)|(fastclock?0x20:0);wr(&r,&p,8,ctl);
 unsigned f[]={lowfreq[lf],high,clockfreq[cf],clockfreq[cf]};
 for(unsigned c=0;c<4;c++){wr(&r,&p,2*c,f[c]);wr(&r,&p,2*c+1,c<2?(mode<<5)|15:0xaf);}wr(&r,&p,15,3);wr(&r,&p,9,0);
 unsigned length=2*((high<<8)+f[0]+(fastsource?7:1))*(fastsource?1:(slow?114:28))+1024;
 for(unsigned t=1;t<=length;t++){
  ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
  for(unsigned c=0;c<4;c++)if(r.out[c]!=p.output[c]){fprintf(stderr,"FAIL steady raw%u slow%u src%u clk%u mode%u low%u high%u clock%u t%u\n",c,slow,fastsource,fastclock,mode,f[0],high,f[2],t);return 1;}
  for(unsigned c=0;c<2;c++)if(r.highpass_latch[c]!=p.filter_latch[c]){fprintf(stderr,"FAIL steady latch%u slow%u src%u clk%u mode%u low%u high%u clock%u t%u latch%u/%u\n",c,slow,fastsource,fastclock,mode,f[0],high,f[2],t,p.filter_latch[c],r.highpass_latch[c]);return 2;}
 }
 ++cases;
}
printf("PASS steady %u cases %llu clocks\n",cases,clocks);return 0;}

static int routing(void){unsigned cases=0;unsigned lowfreq[]={1,7,31},highfreq[]={1,31},clockfreq[]={0,1,7};
for(unsigned slow=0;slow<2;slow++)for(unsigned join=0;join<2;join++)for(unsigned fastclock=0;fastclock<2;fastclock++)
for(unsigned mode=0;mode<8;mode++)for(unsigned lf=0;lf<3;lf++)for(unsigned hf=0;hf<2;hf++)for(unsigned cf=0;cf<3;cf++){
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=6|slow|(join?0x10:0)|(fastclock?0x20:0);wr(&br,&bp,8,ctl);
 unsigned f[]={lowfreq[lf],highfreq[hf],clockfreq[cf],clockfreq[cf]};
 for(unsigned c=0;c<4;c++){wr(&br,&bp,2*c,f[c]);wr(&br,&bp,2*c+1,c<2?(mode<<5)|15:0xaf);}wr(&br,&bp,15,3);wr(&br,&bp,9,0);
 for(unsigned pre=0;pre<1140;pre++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  if(!raw(&br,&bp)||bp.filter_latch[0]!=br.highpass_latch[0]||bp.filter_latch[1]!=br.highpass_latch[1]){fprintf(stderr,"FAIL preamble slow%u join%u fast%u mode%u low%u high%u clock%u t%u\n",slow,join,fastclock,mode,f[0],f[1],f[2],pre);return 1;}
  if(pre<1026||bp.counter[0]<=1||bp.counter[1]<=1||bp.slow_high_delay[1]||bp.slow_pair_event[1]||bp.borrow_skip_slow[0]||bp.borrow_skip_slow[1])continue;
  ad_pokey r=br;Atari8Pokey p=bp;wr(&r,&p,8,ctl^0x10);++cases;
  for(unsigned t=1;t<=256;t++){
   ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
   if(!raw(&r,&p)){fprintf(stderr,"FAIL routing raw slow%u join%u fast%u mode%u low%u high%u clock%u pre%u t%u\n",slow,join,fastclock,mode,f[0],f[1],f[2],pre,t);return 2;}
   for(unsigned latch=0;latch<2;latch++)if(p.filter_latch[latch]!=r.highpass_latch[latch]){fprintf(stderr,"FAIL routing latch%u slow%u join%u fast%u mode%u low%u high%u clock%u pre%u phase%u/%u t%u latch%u/%u\n",latch,slow,join,fastclock,mode,f[0],f[1],f[2],pre,bp.phase28,bp.phase114,t,p.filter_latch[latch],r.highpass_latch[latch]);return 3;}
  }
 }
}
printf("PASS routing %u\n",cases);return 0;}

static int events(void){unsigned cases=0;unsigned long long clocks=0;
for(unsigned slow=0;slow<2;slow++)for(unsigned fastsource=0;fastsource<2;fastsource++)for(unsigned fastclock=0;fastclock<2;fastclock++)
for(unsigned mode=0;mode<8;mode++)for(unsigned low=0;low<2;low++)for(unsigned high=0;high<2;high++)for(unsigned cf=0;cf<2;cf++){
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=0x16|slow|(fastsource?0x40:0)|(fastclock?0x20:0);wr(&br,&bp,8,ctl);
 unsigned f[]={low,high,cf,cf};
 for(unsigned c=0;c<4;c++){wr(&br,&bp,2*c,f[c]);wr(&br,&bp,2*c+1,c<2?(mode<<5)|15:0xaf);}wr(&br,&bp,15,3);wr(&br,&bp,9,0);
 for(unsigned pre=0;pre<1140;pre++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  if(!raw(&br,&bp)||bp.filter_latch[0]!=br.highpass_latch[0]||bp.filter_latch[1]!=br.highpass_latch[1]){fprintf(stderr,"FAIL preamble\n");return 1;}
  if(pre<1026)continue;
  for(unsigned action=0;action<15;action++){
   ad_pokey r=br;Atari8Pokey p=bp;unsigned off=action?1u<<(1u+(action-1u)/4u):0;
   if(action>0&&action<=12)wr(&r,&p,8,ctl&~(off==8?6:off));
   if(!action)wr(&r,&p,9,0);
   if(action==13)wr(&r,&p,4,0);
   if(action==14)wr(&r,&p,6,0);
   ++cases;
   for(unsigned t=1;t<=128;t++){
    const unsigned delay[]={1,2,4,7};
    if(action>0&&action<=12&&t==delay[(action-1)%4]+1)wr(&r,&p,8,ctl);
    ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
    if(!raw(&r,&p)){fprintf(stderr,"FAIL event raw slow%u src%u clk%u mode%u low%u high%u clock%u pre%u action%u t%u\n",slow,fastsource,fastclock,mode,low,high,cf,pre,action,t);return 2;}
    for(unsigned latch=0;latch<2;latch++)if(p.filter_latch[latch]!=r.highpass_latch[latch]){fprintf(stderr,"FAIL event latch%u slow%u src%u clk%u mode%u low%u high%u clock%u pre%u action%u t%u latch%u/%u\n",latch,slow,fastsource,fastclock,mode,low,high,cf,pre,action,t,p.filter_latch[latch],r.highpass_latch[latch]);return 3;}
   }
  }
 }
}
printf("PASS events %u cases %llu clocks\n",cases,clocks);return 0;}

static int long_relink(void){unsigned cases=0;unsigned long long clocks=0;
for(unsigned slow=0;slow<2;slow++)for(unsigned low=0;low<4;low+=2)for(unsigned join=0;join<2;join++)for(unsigned large=0;large<2;large++){
 ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
 wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
 unsigned ctl=slow|(join?(low?8:16):0),lofreq=large?7:1,hifreq=large?31:1;wr(&br,&bp,8,ctl);
 for(unsigned c=0;c<4;c++){wr(&br,&bp,2*c,c==low?lofreq:c==low+1?hifreq:7);wr(&br,&bp,2*c+1,0xaf);}wr(&br,&bp,15,3);wr(&br,&bp,9,0);
 for(unsigned pre=0;pre<1140;pre++){
  ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);
  for(unsigned c=0;c<4;c++)if(br.out[c]!=bp.output[c]){fprintf(stderr,"FAIL long preamble\n");return 1;}
  if(pre<1026||bp.counter[low]<=1||bp.counter[low+1]<=1||bp.slow_high_delay[low+1]||bp.slow_pair_event[low+1]||bp.borrow_skip_slow[low]||bp.borrow_skip_slow[low+1])continue;
  unsigned period=slow?114:28,phase=slow?bp.phase114:bp.phase28,d=(period-phase)%period;
  if(large&&(d<1||d>4))continue;
  ad_pokey r=br;Atari8Pokey p=bp;wr(&r,&p,8,ctl^(low?8:16));++cases;
  unsigned bound=(p.counter[low+1]+2u*((hifreq<<8)+lofreq+1u))*period+16u;
  for(unsigned t=1;t<=bound;t++){
   ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
   for(unsigned c=0;c<4;c++)if(r.out[c]!=p.output[c]){fprintf(stderr,"FAIL long raw%u slow%u low%u join%u large%u pre%u d%u t%u count%u/%u\n",c,slow,low,join,large,pre,d,t,bp.counter[low],bp.counter[low+1]);return 2;}
  }
 }
}
printf("PASS long %u cases %llu clocks\n",cases,clocks);return 0;}

static int minimum_stimer(bool strict)
{
    ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,false);p.experimental_stimer=true;
    wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);wr(&r,&p,8,0x16);
    for(unsigned ch=0;ch<4;++ch){wr(&r,&p,2u*ch,0);wr(&r,&p,2u*ch+1u,ch<2u?0x0f:0xaf);}
    wr(&r,&p,15,3);wr(&r,&p,9,0);
    for(unsigned i=0;i<1085u;++i){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(!raw(&r,&p))return 2;}
    wr(&r,&p,9,0);
    for(unsigned t=1;t<=128u;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
        if(!raw(&r,&p)){printf("DIAGNOSTIC: minimum joined slow source + STIMER: raw outputs first differ at +%u; Init 64, AUDCTL=16, all AUDF=0, source AUDC=0F, clock AUDC=AF, prelude 1085; not a filter acceptance test\n",t);return strict?1:0;}}
    puts("PASS: minimum joined slow source + STIMER: no raw differences in 128 clocks");return 0;
}
int main(int argc,char **argv)
{
    if(argc==2&&!strcmp(argv[1],"--minimum-stimer-diagnostic"))return minimum_stimer(false);
    if(argc==2&&!strcmp(argv[1],"--minimum-stimer-test"))return minimum_stimer(true);
    if(argc!=1)return 2;
    if(steady()||routing()||events()||long_relink())return 1;
    puts("PASS: joined-source filter and nonterminal slow-relink reference suites");return 0;
}
