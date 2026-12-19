/* Optional independent simultaneous-divider/independent-clock regression.
 * Register-driven preambles only. Raw outputs, both filters and weighted
 * digital level are compared every clock; no IRQ or analog PCM claim. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_fast_divider_cases.h"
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
static uint64_t hash_reference(uint64_t h,ad_pokey *r,unsigned mask)
{
 unsigned bits=0,level=0;
 for(unsigned ch=0;ch<4;++ch){bits|=r->out[ch]<<ch;
  if((r->AUDC[ch]&16u)||(r->out[ch]^(ch<2?r->highpass_latch[ch]:0)))level+=r->AUDC[ch]&15u;}
 bits|=r->highpass_latch[0]<<4;bits|=r->highpass_latch[1]<<5;
 h^=bits;h*=UINT64_C(1099511628211);h^=level;h*=UINT64_C(1099511628211);
 h^=ad_pokey_read(r,R_IRQST)&mask;return h*UINT64_C(1099511628211);
}

int main(int argc,char **argv){
 bool golden=argc==2&&!strcmp(argv[1],"--golden");
 if(argc!=2||(!golden&&strcmp(argv[1],"--regression")))return 2;
 const unsigned oldfreq[]={0,7,64,192},newfreq[]={0,7,64},ages[]={0,1,3,7};unsigned cases=0;
 for(unsigned i=0;i<sizeof fast_divider_cases/sizeof fast_divider_cases[0];++i){
  const unsigned *c=fast_divider_cases[i];ad_pokey r;Atari8Pokey p;
  ad_pokey_init(&r,1773447,48000);atari8_pokey_reset(&p,0);p.experimental_stimer=1;
  wr(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
  unsigned ch=c[1]*2,filters=c[3]?6u:0u,fast=c[1]?0x20u:0x40u;
  wr(&r,&p,8,c[2]|filters|(c[0]?fast:0u));
  for(unsigned voice=0;voice<4;++voice){wr(&r,&p,2*voice,voice==ch?oldfreq[c[5]]:7);wr(&r,&p,2*voice+1,(c[4]<<5)|15);}
  wr(&r,&p,15,3);wr(&r,&p,9,0);uint64_t h=UINT64_C(14695981039346656037);
  for(unsigned t=0;t<c[6];++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(!golden&&difference(&r,&p,0)){fprintf(stderr,"FAIL preamble case=%u t=%u\n",i,t);return 1;}h=hash_reference(h,&r,0);}
  wr(&r,&p,2*ch,newfreq[c[7]]);
  for(unsigned t=0;t<ages[c[8]];++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(!golden&&difference(&r,&p,0)){fprintf(stderr,"FAIL AUDF age case=%u t=%u\n",i,t);return 1;}h=hash_reference(h,&r,0);}
  wr(&r,&p,8,(c[2]^1u)|filters|(c[0]?0u:fast));
  for(unsigned t=0;t<512;++t){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);if(!golden&&difference(&r,&p,0)){fprintf(stderr,"FAIL clock switch case=%u t=%u mask=%u\n",i,t,difference(&r,&p,0));return 1;}h=hash_reference(h,&r,0);}
  if(golden)printf("UINT64_C(0x%016llx),\n",(unsigned long long)h);
  ++cases;
 }
 if(!golden)printf("PASS: simultaneous divider/independent-clock: %u selected profiles, raw/filter/weighted level, register preambles only\n",cases);
 return 0;
}
