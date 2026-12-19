/* Selected independent C012294 fingerprints, not native-derived values.
 * A fast linked pair becomes two slow timers in one AUDCTL write. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_split_reload_cases.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef char GoldenCount[(sizeof split_reload_gold/sizeof split_reload_gold[0]==sizeof split_reload_cases/sizeof split_reload_cases[0])?1:-1];
static void wr(Atari8Pokey *p,unsigned r,unsigned v)
{CHECK(atari8_pokey_write(p,(uint8_t)r,(uint8_t)v));}
static uint64_t hash_actual(uint64_t h,const Atari8Pokey *p,unsigned mask)
{
 unsigned bits=0;uint8_t status;
 for(unsigned ch=0;ch<4;++ch)bits|=p->output[ch]<<ch;
 bits|=p->filter_latch[0]<<4;bits|=p->filter_latch[1]<<5;
 h^=bits;h*=UINT64_C(1099511628211);h^=atari8_pokey_level(p);h*=UINT64_C(1099511628211);
 CHECK(atari8_pokey_read(p,14,&status));h^=status&mask;return h*UINT64_C(1099511628211);
}
int main(void)
{
 const unsigned lows[]={0,1,7,31,127,207,255},highs[]={0,1,7};unsigned cases=0;uint64_t clocks=0;
 for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned i=0;i<sizeof split_reload_cases/sizeof split_reload_cases[0];++i){
  const unsigned *c=split_reload_cases[i];Atari8Pokey p;
  atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
  wr(&p,15,0);atari8_pokey_step(&p,64);unsigned low=2*c[0],mask=c[0]?4:3;
  wr(&p,8,(c[0]?0x28u:0x50u)|c[1]|6u);
  for(unsigned ch=0;ch<4;++ch){wr(&p,2*ch,ch==low?lows[c[3]]:ch==low+1?highs[c[4]]:7);wr(&p,2*ch+1,(c[2]<<5)|15u);}
  wr(&p,15,3);wr(&p,9,0);wr(&p,14,mask);
  uint64_t h=UINT64_C(14695981039346656037);
  for(unsigned t=0;t<2*((highs[c[4]]<<8)+lows[c[3]]+7)+c[6];++t){atari8_pokey_step(&p,1);h=hash_actual(h,&p,0);++clocks;}
  if(c[5]){wr(&p,2*low,c[5]==1?255-lows[c[3]]:lows[c[3]]);wr(&p,2*(low+1),(highs[c[4]]+20u)&255u);}
  wr(&p,8,c[1]|6u);
  for(unsigned t=0;t<1200;++t){atari8_pokey_step(&p,1);h=hash_actual(h,&p,mask);++clocks;}
  if(h!=split_reload_gold[i]){fprintf(stderr,"FAIL split-reload case=%u ntsc=%u actual=%016llx expected=%016llx\n",i,ntsc,(unsigned long long)h,(unsigned long long)split_reload_gold[i]);return 1;}
  ++cases;
 }
 printf("PASS: captured reload and pending high output on split: %u selected PAL/NTSC profiles, %llu clocks, four outputs/both latches/digital level/selected IRQST, C012294 fingerprints\n",cases,(unsigned long long)clocks);
 return 0;
}
