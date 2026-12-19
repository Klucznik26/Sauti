/* External C012294 oracle: captured reload and pending output on pair split.
 * Includes high AUDF zero and same-clock low/high AUDF mutations.
 * Input-driven preambles only. Strict means all raw outputs, both filter
 * latches, weighted digital level and selected timer IRQST agree throughout.
 * --diagnostic preserves every failing configuration rather than dropping it. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "atari8_pokey_split_reload_cases.h"
static void wr(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned value)
{ad_pokey_write(r,reg,value);if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value))exit(2);}
static unsigned difference(ad_pokey *r,const Atari8Pokey *p,unsigned mask)
{
 unsigned d=0,level=0;uint8_t irq;
 for(unsigned ch=0;ch<4;++ch){if(r->out[ch]!=p->output[ch])d|=1u;
  unsigned bit=r->out[ch]^(ch<2?r->highpass_latch[ch]:0);
  if((r->AUDC[ch]&16u)||bit)level+=r->AUDC[ch]&15u;}
 for(unsigned ch=0;ch<2;++ch)if(r->highpass_latch[ch]!=p->filter_latch[ch])d|=2u;
 if(!atari8_pokey_read(p,14,&irq))exit(2);
 if((irq^ad_pokey_read(r,R_IRQST))&mask)d|=4u;
 if(level!=atari8_pokey_level(p))d|=8u;
 return d;
}
static uint64_t hash_reference(uint64_t h,ad_pokey *r,unsigned mask)
{
 unsigned bits=0,level=0;
 for(unsigned ch=0;ch<4;++ch){bits|=r->out[ch]<<ch;
  if((r->AUDC[ch]&16u)||(r->out[ch]^(ch<2?r->highpass_latch[ch]:0)))level+=r->AUDC[ch]&15u;}
 bits|=r->highpass_latch[0]<<4;bits|=r->highpass_latch[1]<<5;
 h^=bits;h*=UINT64_C(1099511628211);h^=level;h*=UINT64_C(1099511628211);
 h^=ad_pokey_read(r,R_IRQST)&mask;return h*UINT64_C(1099511628211);
}
static int regression(bool golden)
{
 const unsigned lows[]={0,1,7,31,127,207,255},highs[]={0,1,7};unsigned cases=0;
 for(unsigned i=0;i<sizeof split_reload_cases/sizeof split_reload_cases[0];++i){
  const unsigned *c=split_reload_cases[i];ad_pokey r;Atari8Pokey p;
  ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,false);p.experimental_stimer=true;
  wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
  unsigned low=2*c[0],mask=c[0]?4:3;
  wr(&r,&p,8,(c[0]?0x28u:0x50u)|c[1]|6u);
  for(unsigned ch=0;ch<4;++ch){wr(&r,&p,2*ch,ch==low?lows[c[3]]:ch==low+1?highs[c[4]]:7);wr(&r,&p,2*ch+1,(c[2]<<5)|15u);}
  wr(&r,&p,15,3);wr(&r,&p,9,0);wr(&r,&p,14,mask);
  uint64_t h=UINT64_C(14695981039346656037);
  for(unsigned t=0;t<2*((highs[c[4]]<<8)+lows[c[3]]+7)+c[6];++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
   if(!golden&&difference(&r,&p,0)){fprintf(stderr,"FAIL regression preamble case=%u t=%u\n",i,t);return 1;}
   h=hash_reference(h,&r,0);}
  if(c[5]){wr(&r,&p,2*low,c[5]==1?255-lows[c[3]]:lows[c[3]]);wr(&r,&p,2*(low+1),(highs[c[4]]+20u)&255u);}
  wr(&r,&p,8,c[1]|6u);
  for(unsigned t=0;t<1200;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);
   if(!golden&&difference(&r,&p,mask)){fprintf(stderr,"FAIL regression case=%u t=%u mask=%u\n",i,t,difference(&r,&p,mask));return 1;}
   h=hash_reference(h,&r,mask);}
  if(golden)printf("UINT64_C(0x%016llx),\n",(unsigned long long)h);
  ++cases;
 }
 if(!golden)printf("PASS: selected captured-reload split boundaries: %u configurations, raw/filter/weighted level/selected IRQST, register preambles only\n",cases);
 return 0;
}
int main(int argc,char **argv)
{
 if(argc==2&&!strcmp(argv[1],"--golden"))return regression(true);
 if(argc==2&&!strcmp(argv[1],"--regression"))return regression(false);
 bool strict=argc==2&&!strcmp(argv[1],"--strict");
 if(argc!=2||(!strict&&strcmp(argv[1],"--diagnostic")))return 2;
 const unsigned lows[]={0,1,7,31,127,207,255},highs[]={0,1,7};
 unsigned cases=0,preamble_bad=0,bad=0;uint64_t clocks=0;
 for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)
 for(unsigned mode=0;mode<8;++mode)for(unsigned li=0;li<7;++li)
 for(unsigned hi=0;hi<3;++hi)for(unsigned delta=0;delta<3;++delta)for(unsigned phase=0;phase<114;++phase){
  ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,false);p.experimental_stimer=true;
  wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
  unsigned low=pair*2,fast_join=pair?0x28:0x50,mask=pair?4:3;
  wr(&r,&p,8,fast_join|slow|6u);
  for(unsigned ch=0;ch<4;++ch){wr(&r,&p,2*ch,ch==low?lows[li]:ch==low+1?highs[hi]:7);wr(&r,&p,2*ch+1,(mode<<5)|15u);}
  wr(&r,&p,15,3);wr(&r,&p,9,0);wr(&r,&p,14,mask);
  unsigned pre=2*((highs[hi]<<8)+lows[li]+7)+phase,seen=0,first=0;
  for(unsigned t=0;t<pre;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(difference(&r,&p,0))seen=16u;}
  if(seen){++preamble_bad;printf("PRE %u %u %u %u %u %u %u\n",pair,slow,mode,li,hi,delta,phase);}
  if(delta){wr(&r,&p,2*low,delta==1?255-lows[li]:lows[li]);wr(&r,&p,2*(low+1),(highs[hi]+20u)&255u);}
  wr(&r,&p,8,slow|6u);
  for(unsigned t=0;t<1200;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
   unsigned d=difference(&r,&p,mask);if(d&&!first)first=t+1;seen|=d;}
  if(seen){++bad;printf("BAD %u %u %u %u %u %u %u mask=%u first=%u\n",pair,slow,mode,li,hi,delta,phase,seen,first);}
  ++cases;
 }
 printf("SUMMARY: cases=%u clocks=%llu preamble_bad=%u bad=%u\n",cases,(unsigned long long)clocks,preamble_bad,bad);
 return strict&&bad?1:0;
}
