/* Optional independent diagnostic, not a passing conformance gate.
 * Supply pinned c012294.c/.h externally (atari8_pokey_reference_sources.json).
 * --diagnostic reports all mismatches and exits 0; --strict exits 1 on any.
 * Optional --long selects 4224 input-derived tails rather than 229824 short cases.
 * Normal tails are 1200 clocks. No music or private counter injection is used.
 * BAD columns: pair, old divider, distortion, low/high AUDF indices,
 * mutation, phase, accumulated mismatch mask, first differing post clock.
 * Mask: 1 raw, 2 filters, 4 selected IRQST, 8 digital level, 16 bad preamble.
 */
#include "c012294.h"
#include "atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
int main(int argc,char **argv)
{
 bool strict=argc>=2&&!strcmp(argv[1],"--strict");
 if((argc!=2&&argc!=3)||(!strict&&strcmp(argv[1],"--diagnostic")))return 2;
 bool long_tail=argc==3&&!strcmp(argv[2],"--long");
 if(argc==3&&!long_tail)return 2;
 const unsigned lows[]={0,1,7,31,127,207,255},highs[]={0,1,7};
 unsigned cases=0,preamble_bad=0,bad=0;uint64_t clocks=0;
 for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)
 for(unsigned mode=0;mode<8;++mode)for(unsigned li=0;li<7;++li)
 for(unsigned hi=0;hi<3;++hi)for(unsigned delta=0;delta<3;++delta)for(unsigned phase=0;phase<114;++phase){
  const unsigned phases[]={0,1,2,3,4,5,28,56,64,112,113};
  bool chosen=false;for(unsigned i=0;i<sizeof phases/sizeof *phases;++i)if(phase==phases[i])chosen=true;
  if(long_tail&&(!chosen||(li!=0u&&li!=6u)||(hi!=0u&&hi!=2u)))continue;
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
  wr(&r,&p,8,(slow^1u)|6u);
  unsigned nextlo=delta==1u?255u-lows[li]:lows[li];
  unsigned nexthi=delta?(highs[hi]+20u)&255u:highs[hi];
  unsigned longest=nextlo>nexthi?nextlo:nexthi;
  unsigned tail=long_tail?(258u+2u*(longest+1u))*((slow^1u)?114u:28u)+32u:1200u;
  for(unsigned t=0;t<tail;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);++clocks;
   unsigned d=difference(&r,&p,mask);if(d&&!first)first=t+1;seen|=d;}
  if(seen){++bad;printf("BAD %u %u %u %u %u %u %u mask=%u first=%u\n",pair,slow,mode,li,hi,delta,phase,seen,first);}
  ++cases;
 }
 printf("SUMMARY: cases=%u clocks=%llu preamble_bad=%u bad=%u\n",cases,(unsigned long long)clocks,preamble_bad,bad);
 return strict&&bad?1:0;
}
