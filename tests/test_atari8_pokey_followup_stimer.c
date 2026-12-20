/* Register-driven split source-mux pulse regression.
 * Golden mode hashes only the external C012294 model, never Sauti state. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_followup_stimer_cases.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_followup_stimer_goldens.h"
typedef char GoldenCount[(sizeof followup_stimer_goldens/sizeof *followup_stimer_goldens == 2u*(sizeof followup_stimer_cases/sizeof *followup_stimer_cases))?1:-1];
#endif
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(2); } } while(0)
typedef struct {
    Atari8Pokey native;
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
    ad_pokey reference;
#endif
} Run;

static void wr(Run *r,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(&r->native,(uint8_t)reg,(uint8_t)value));
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
    ad_pokey_write(&r->reference,reg,value);
#endif
}

static uint64_t step(Run *r,uint64_t hash,unsigned mask,bool golden,unsigned index,unsigned clock)
{
    unsigned bits=0,level;
    uint8_t irq;
    atari8_pokey_step(&r->native,1);
    for(unsigned ch=0;ch<4;++ch)bits|=r->native.output[ch]<<ch;
    bits|=r->native.filter_latch[0]<<4;bits|=r->native.filter_latch[1]<<5;
    level=atari8_pokey_level(&r->native);
    CHECK(atari8_pokey_read(&r->native,14,&irq));
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
    unsigned reference_bits=0,reference_level=0;
    ad_pokey_advance(&r->reference,1);
    for(unsigned ch=0;ch<4;++ch){
        reference_bits|=r->reference.out[ch]<<ch;
        if((r->reference.AUDC[ch]&16u)||(r->reference.out[ch]^
           (ch<2?r->reference.highpass_latch[ch]:0)))reference_level+=r->reference.AUDC[ch]&15u;
    }
    reference_bits|=r->reference.highpass_latch[0]<<4;reference_bits|=r->reference.highpass_latch[1]<<5;
    unsigned reference_irq=ad_pokey_read(&r->reference,R_IRQST);
    if(!golden&&(bits!=reference_bits||level!=reference_level||((irq^reference_irq)&mask)!=0)){
        fprintf(stderr,"FAIL compound split case=%u clock=%u bits=%u/%u level=%u/%u IRQ=%u/%u\n",
                index,clock,bits,reference_bits,level,reference_level,irq&mask,reference_irq&mask);
        exit(1);
    }
    bits=reference_bits;level=reference_level;irq=(uint8_t)reference_irq;
#else
    (void)golden;(void)index;(void)clock;
#endif
    hash^=bits;hash*=UINT64_C(1099511628211);
    hash^=level;hash*=UINT64_C(1099511628211);
    hash^=irq&mask;return hash*UINT64_C(1099511628211);
}

#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
int main(int argc,char **argv)
#else
int main(void)
#endif
{
 bool golden=false;
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
 if(argc!=2)return 2;
 golden=!strcmp(argv[1],"--golden");
 if(!golden&&strcmp(argv[1],"--regression"))return 2;
#endif
 unsigned cases=0;uint64_t clocks=0;
 for(unsigned ntsc=0;ntsc<(golden?1u:2u);++ntsc){
 unsigned index=0;
 for(unsigned i=0;i<sizeof followup_stimer_cases/sizeof *followup_stimer_cases;++i)
 for(unsigned acknowledge=0;acknowledge<2;++acknowledge){
  const unsigned *c=followup_stimer_cases[i];Run r;unsigned low=2*c[0],mask=c[0]?4u:3u;
  atari8_pokey_reset(&r.native,ntsc!=0);r.native.experimental_stimer=true;
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
  ad_pokey_init(&r.reference,ntsc?1789773:1773447,48000);
#endif
  wr(&r,15,0);atari8_pokey_step(&r.native,64);
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
  ad_pokey_advance(&r.reference,64);
#endif
  unsigned ctl=c[1]|(c[2]?6u:0u);
  wr(&r,8,ctl);
  for(unsigned ch=0;ch<4;++ch){wr(&r,2*ch,ch==low?c[4]:ch==low+1?c[5]:7u);wr(&r,2*ch+1,(c[3]<<5)|15u);}
  wr(&r,15,3);wr(&r,9,0);wr(&r,14,mask);
  uint64_t hash=UINT64_C(14695981039346656037);unsigned pre=c[6];
  for(unsigned t=0;t<pre;++t){hash=step(&r,hash,0,golden,index,t);++clocks;}
  unsigned nl=c[7]==1u?255u-c[4]:c[4],nh=c[7]?(c[5]+20u)&255u:c[5];
  if(c[7]){wr(&r,2*low,nl);wr(&r,2*(low+1),nh);}
  wr(&r,8,ctl|(c[0]?0x28u:0x50u));
  for(unsigned t=0;t<c[8];++t){hash=step(&r,hash,mask,golden,index,pre+t);++clocks;}
  unsigned final=(ctl^((c[9]&4u)?1u:0u))|((c[9]&1u)?(c[0]?8u:16u):0u)|((c[9]&2u)?(c[0]?32u:64u):0u);
  if(c[10]==1u)wr(&r,9,0);
  wr(&r,8,final);
  if(c[10]==2u)wr(&r,9,0);
  unsigned period=(final&1u)?114u:28u,longest=8u*period;
  unsigned lowperiod=(c[9]&2u)?nl+4u:(nl+1u)*period;
  unsigned highperiod=(c[9]&1u)?(((nh<<8)+nl)+((c[9]&2u)?7u:1u))*((c[9]&2u)?1u:period):(nh+1u)*period;
  if(lowperiod>longest)longest=lowperiod;
  if(highperiod>longest)longest=highperiod;
  unsigned tail=8u+2u*longest;
  for(unsigned t=0;t<tail;++t){
   if(acknowledge&&t%64u==0u)wr(&r,14,0);
   if(acknowledge&&t%64u==1u)wr(&r,14,mask);
   hash=step(&r,hash,mask,golden,index,pre+c[8]+t);++clocks;
  }
#ifdef POKEY_FOLLOWUP_STIMER_REFERENCE
  if(golden)printf(" UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
  CHECK(index<sizeof followup_stimer_goldens/sizeof *followup_stimer_goldens);
  if(hash!=followup_stimer_goldens[index]){fprintf(stderr,"FAIL followup STIMER index=%u ntsc=%u\n",index,ntsc);return 1;}
#endif
  ++index;++cases;
 }
 CHECK(index==2u*(sizeof followup_stimer_cases/sizeof *followup_stimer_cases));
 }
 if(!golden)printf("PASS: followup STIMER carry: %u PAL/NTSC profiles, %llu clocks; two complete longest timer periods after reset, plain/periodic IRQEN ACK, C012294 fingerprints\n",cases,(unsigned long long)clocks);
 return 0;
}
