/* Diagnostic simultaneous slow-divider/linked-clock matrix. All state is
 * reached through register writes and elapsed clocks. The external C012294
 * model supplies expected outputs. Exit zero means the measurement finished,
 * not that every case agrees; inspect TOTAL and compare exact case keys.
 * --steady: both directions, 1200-clock tails; --long: 28->114, 34000 tails;
 * --long-both: both directions with the same long profiles;
 * --return: return to the initial source after 0..8 clocks. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned v)
{ad_pokey_write(r,reg,v);if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v))exit(2);}
static unsigned difference(ad_pokey *r,Atari8Pokey *p,unsigned mask)
{
 unsigned d=0,level=0;uint8_t irq;
 for(unsigned ch=0;ch<4;++ch){if(r->out[ch]!=p->output[ch])d|=1u;
  if((r->AUDC[ch]&16u)||(r->out[ch]^(ch<2?r->highpass_latch[ch]:0)))level+=r->AUDC[ch]&15u;}
 for(unsigned i=0;i<2;++i)if(r->highpass_latch[i]!=p->filter_latch[i])d|=2u;
 if(level!=atari8_pokey_level(p))d|=4u;
 if(!atari8_pokey_read(p,14,&irq))exit(2);
 if((irq^ad_pokey_read(r,R_IRQST))&mask)d|=8u;
 return d;
}

int main(int argc,char **argv)
{
 bool both=argc==2&&!strcmp(argv[1],"--long-both");
 bool extended=both||(argc==2&&!strcmp(argv[1],"--long"));
 bool returning=argc==2&&!strcmp(argv[1],"--return");
 if(argc!=2||(!extended&&!returning&&strcmp(argv[1],"--steady")))return 2;
 const unsigned short_lows[]={0,1,7,31,255},short_highs[]={0,1,3,255};
 const unsigned long_lows[]={0,7,31,255},long_highs[]={0,3};
 const unsigned return_lows[]={0,7,255};
 const unsigned times[]={0,4,272,276,512,65532};
 const unsigned *lows=returning?return_lows:extended?long_lows:short_lows;
 const unsigned *highs=extended||returning?long_highs:short_highs;
 unsigned low_count=returning?3u:extended?4u:5u,high_count=extended||returning?2u:4u;
 unsigned end=extended?65533u:370u,tail=extended?34000u:1200u;
 unsigned cases=0,bad=0,prebad=0;unsigned long long clocks=0;
 for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<(extended&&!both?1u:2u);++slow)
 for(unsigned filter=0;filter<2;++filter)for(unsigned mode=0;mode<8;mode+=returning?3u:1u)
 for(unsigned li=0;li<low_count;++li)for(unsigned hi=0;hi<high_count;++hi){
  ad_pokey br;Atari8Pokey bp;ad_pokey_init(&br,1773447,48000);atari8_pokey_reset(&bp,0);bp.experimental_stimer=1;
  wr(&br,&bp,15,0);ad_pokey_advance(&br,64);atari8_pokey_step(&bp,64);
  unsigned low=pair*2u,old=slow|(pair?0x28u:0x50u)|(filter?6u:0u),ctl=(slow^1u)|(pair?0x08u:0x10u)|(filter?6u:0u),mask=pair?4u:3u;
  wr(&br,&bp,8,old);
  for(unsigned ch=0;ch<4;++ch){wr(&br,&bp,ch*2u,ch==low?lows[li]:ch==low+1u?highs[hi]:7u);wr(&br,&bp,ch*2u+1u,(mode<<5)|15u);}
  wr(&br,&bp,15,3);wr(&br,&bp,9,0);wr(&br,&bp,14,mask);
  unsigned prefix_bad=0;
  for(unsigned t=0;t<end;++t){
   bool chosen=!extended&&t>=256;
   if(returning)chosen=chosen&&(t-256u)%4u==0u;
   if(extended)for(unsigned ti=0;ti<sizeof times/sizeof *times;++ti)if(t==times[ti])chosen=true;
   if(chosen)for(unsigned gap=0;gap<(returning?9u:1u);++gap){
    ad_pokey r=br;Atari8Pokey p=bp;unsigned seen=0,first=0;
    wr(&r,&p,8,ctl);
    if(returning){
     for(unsigned k=0;k<gap;++k){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;seen|=difference(&r,&p,mask);}
     wr(&r,&p,8,old);
    }
    for(unsigned k=0;k<tail;++k){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;unsigned delta=difference(&r,&p,mask);if(delta&&!seen)first=k;seen|=delta;}
    ++cases;if(seen)++bad;
    if(returning)printf("CASE %u %u %u %u %u %u %u %u %u %u\n",pair,slow,filter,mode,li,hi,t,gap,seen,first);
    else printf("CASE %u %u %u %u %u %u %u %u %u\n",pair,slow,filter,mode,li,hi,t,seen,first);
   }
   ad_pokey_advance(&br,1);atari8_pokey_step(&bp,1);prefix_bad|=difference(&br,&bp,mask);
  }
  if(prefix_bad)++prebad;
 }
 printf("TOTAL %u %llu %u %u\n",cases,clocks,prebad,bad);
 return 0;
}
