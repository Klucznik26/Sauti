/* C012294-only fingerprints for simultaneous slow-divider and independent
 * fast-clock transitions in both directions. No native state injection. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_fast_divider_cases.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef char GoldenCount[(sizeof fast_divider_gold/sizeof fast_divider_gold[0]==sizeof fast_divider_cases/sizeof fast_divider_cases[0])?1:-1];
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
 const unsigned oldfreq[]={0,7,64,192},newfreq[]={0,7,64},ages[]={0,1,3,7};
 unsigned cases=0;uint64_t clocks=0;
 for(unsigned ntsc=0;ntsc<2;++ntsc)
 for(unsigned i=0;i<sizeof fast_divider_cases/sizeof fast_divider_cases[0];++i){
  const unsigned *c=fast_divider_cases[i];Atari8Pokey p;
  atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
  wr(&p,15,0);atari8_pokey_step(&p,64);
  unsigned ch=c[1]*2,filters=c[3]?6u:0u,fast=c[1]?0x20u:0x40u;
  wr(&p,8,c[2]|filters|(c[0]?fast:0u));
  for(unsigned voice=0;voice<4;++voice){wr(&p,2*voice,voice==ch?oldfreq[c[5]]:7);wr(&p,2*voice+1,(c[4]<<5)|15);}
  wr(&p,15,3);wr(&p,9,0);uint64_t h=UINT64_C(14695981039346656037);
  for(unsigned t=0;t<c[6];++t){atari8_pokey_step(&p,1);h=hash_actual(h,&p,0);++clocks;}
  wr(&p,2*ch,newfreq[c[7]]);
  for(unsigned t=0;t<ages[c[8]];++t){atari8_pokey_step(&p,1);h=hash_actual(h,&p,0);++clocks;}
  wr(&p,8,(c[2]^1u)|filters|(c[0]?0u:fast));
  for(unsigned t=0;t<512;++t){atari8_pokey_step(&p,1);h=hash_actual(h,&p,0);++clocks;}
  if(h!=fast_divider_gold[i]){fprintf(stderr,"FAIL fast-divider case=%u ntsc=%u actual=%016llx expected=%016llx\n",i,ntsc,(unsigned long long)h,(unsigned long long)fast_divider_gold[i]);return 1;}
  ++cases;
 }
 printf("PASS: simultaneous divider/independent-clock: %u selected PAL/NTSC profiles, %llu clocks; raw outputs/both latches/digital level, C012294 fingerprints\n",cases,(unsigned long long)clocks);
 return 0;
}
