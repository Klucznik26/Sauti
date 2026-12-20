/* Committed borrow and filter captures across delayed fast-pair relinking over register-derived shared prefixes.
 * Golden mode hashes only the external C012294 model, never Sauti state. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_link_delayed_anchors.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_link_delayed_reset_goldens.h"
typedef char GoldenCount[(sizeof link_delayed_reset_goldens/sizeof *link_delayed_reset_goldens == 16u*(sizeof anchors/sizeof *anchors))?1:-1];
#endif
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(2); } } while(0)
typedef struct {
    Atari8Pokey native;
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
    ad_pokey reference;
#endif
} Run;

static void wr(Run *r,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(&r->native,(uint8_t)reg,(uint8_t)value));
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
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
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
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
        fprintf(stderr,"FAIL inverse link case=%u clock=%u bits=%u/%u level=%u/%u IRQ=%u/%u\n",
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

static unsigned filter_bits(unsigned f)
{return ((f&1u)?4u:0u)|((f&2u)?2u:0u);}
static unsigned guard_warm(Atari8Pokey *p,unsigned pair)
{
 unsigned low=2*pair,ctl=pair?0x2eu:0x56u;
 atari8_pokey_reset(p,false);p->experimental_stimer=true;
 CHECK(atari8_pokey_write(p,15,0));atari8_pokey_step(p,64);
 CHECK(atari8_pokey_write(p,8,(uint8_t)ctl));
 for(unsigned ch=0;ch<4;++ch){CHECK(atari8_pokey_write(p,2*ch,ch==low?0:ch==low+1?1:7));CHECK(atari8_pokey_write(p,2*ch+1,0xaf));}
 CHECK(atari8_pokey_write(p,15,3));CHECK(atari8_pokey_write(p,9,0));atari8_pokey_step(p,526);
 CHECK(atari8_pokey_write(p,8,(uint8_t)(ctl^(pair?8u:16u))));
 CHECK(atari8_pokey_write(p,8,(uint8_t)(p->audctl^6u)));
 return ctl^6u;
}
static void guards(void)
{
 for(unsigned pair=0;pair<2;++pair){
  Atari8Pokey p,before;unsigned ctl,low=2*pair;
  ctl=guard_warm(&p,pair);CHECK(atari8_pokey_write(&p,2*low,31));CHECK(atari8_pokey_write(&p,8,ctl));CHECK(p.audf[low]==31u);
  ctl=guard_warm(&p,pair);CHECK(atari8_pokey_write(&p,2*low+1,0x13));CHECK(atari8_pokey_write(&p,8,ctl));CHECK(p.audc[low]==0x13u);
  ctl=guard_warm(&p,pair);CHECK(atari8_pokey_write(&p,14,4));CHECK(atari8_pokey_write(&p,8,ctl));CHECK(p.irq_enable==4u);
  ctl=guard_warm(&p,pair);CHECK(atari8_pokey_write(&p,9,0));CHECK(atari8_pokey_write(&p,8,ctl));CHECK(p.stimer_delay==4u);
  ctl=guard_warm(&p,pair);CHECK(atari8_pokey_write(&p,15,0));CHECK(atari8_pokey_write(&p,8,ctl));CHECK(p.skctl==0u);
  ctl=guard_warm(&p,pair);atari8_pokey_reset(&p,false);CHECK(atari8_pokey_write(&p,8,ctl));CHECK(p.initial_poly_delay);
  ctl=guard_warm(&p,pair);before=p;CHECK(!atari8_pokey_write(&p,16,0));CHECK(!memcmp(&p,&before,sizeof p));
  CHECK(!atari8_pokey_write(&p,14,0x80));CHECK(!memcmp(&p,&before,sizeof p));
  atari8_pokey_step(&p,0);CHECK(!memcmp(&p,&before,sizeof p));CHECK(atari8_pokey_write(&p,8,ctl));
  ctl=guard_warm(&p,pair);p.experimental_stimer=false;CHECK(atari8_pokey_write(&p,8,ctl));CHECK(!p.experimental_stimer);
 }
}
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
int main(int argc,char **argv)
#else
int main(void)
#endif
{
 bool golden=false;
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
 if(argc!=2)return 2;
 golden=!strcmp(argv[1],"--golden");
 if(!golden&&strcmp(argv[1],"--regression"))return 2;
#endif
 guards();
 const unsigned modes[]={0,3,5,6};unsigned cases=0,groups=0;uint64_t clocks=0;
 for(unsigned ntsc=0;ntsc<(golden?1u:2u);++ntsc){
  unsigned index=0;
  for(unsigned ai=0;ai<sizeof anchors/sizeof *anchors;++ai)
  for(unsigned mirror=0;mirror<2;++mirror)
  for(unsigned mi=0;mi<4;++mi)for(unsigned acknowledge=0;acknowledge<2;++acknowledge){
   unsigned c[5];memcpy(c,anchors[ai],sizeof c);c[0]^=mirror;
   unsigned low=2*c[0],mask=c[0]?4u:3u;
   unsigned joined=(c[0]?0x28u:0x50u)|c[1],separate=(c[0]?0x20u:0x40u)|c[1];
   unsigned pre=2*((c[3]<<8)+c[2]+7u)+c[4];CHECK(pre>=5u);
   unsigned longest=(c[3]<<8)+c[2]+7u,slowhigh=(c[3]+1u)*(c[1]?114u:28u);
   if(slowhigh>longest)longest=slowhigh;
   unsigned tail=8u+2u*longest;
   Run start;atari8_pokey_reset(&start.native,ntsc!=0);start.native.experimental_stimer=true;
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
   ad_pokey_init(&start.reference,ntsc?1789773:1773447,48000);
#endif
   wr(&start,15,0);atari8_pokey_step(&start.native,64);
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
   ad_pokey_advance(&start.reference,64);
#endif
   wr(&start,8,joined);
   for(unsigned ch=0;ch<4;++ch){wr(&start,2*ch,ch==low?c[2]:ch==low+1?c[3]:7u);wr(&start,2*ch+1,(modes[mi]<<5)|15u);}
   wr(&start,15,3);wr(&start,9,0);wr(&start,14,mask);
   uint64_t hash=UINT64_C(14695981039346656037);
   for(unsigned t=0;t<pre-5u;++t){hash=step(&start,hash,0,golden,cases,t);++clocks;}
   /* Fork only complete input-derived states. Each model owns its copy;
    * the external read-only DAC table is shared only by reference copies. */
   for(unsigned age=0;age<6;++age)for(unsigned filter=0;filter<4;++filter){
    Run prior=start;
    for(unsigned t=0;t<5u-age;++t){hash=step(&prior,hash,0,golden,cases,pre-5u+t);++clocks;}
    wr(&prior,8,joined|filter_bits(filter));
    for(unsigned t=0;t<age;++t){hash=step(&prior,hash,0,golden,cases,pre-age+t);++clocks;}
    for(unsigned newf=0;newf<4;++newf)for(unsigned middle=0;middle<2;++middle)for(unsigned stimer=0;stimer<3;++stimer)for(unsigned route=0;route<2;++route){
     /* Both final routings retain every accepted same-clock strobe. */
     Run r=prior;
     if(stimer==1u)wr(&r,9,0);
     wr(&r,8,separate|filter_bits(newf));
     if(stimer==2u)wr(&r,9,0);
     if(middle)wr(&r,8,separate|filter_bits(newf^3u));
     atari8_pokey_step(&r.native,0);
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
     ad_pokey_advance(&r.reference,0);
#endif
     for(unsigned t=0;t<tail;++t){
      if(t==1u)wr(&r,8,joined|filter_bits(newf));
      if(route&&t==2u)wr(&r,8,separate|filter_bits(newf));
      if(acknowledge&&t%64u==0u)wr(&r,14,0);
      if(acknowledge&&t%64u==1u)wr(&r,14,mask);
      hash=step(&r,hash,mask,golden,cases,pre+t);++clocks;
     }
     ++cases;
    }
   }
#ifdef POKEY_LINK_DELAYED_RESET_REFERENCE
   if(golden)printf(" UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
   CHECK(index<sizeof link_delayed_reset_goldens/sizeof *link_delayed_reset_goldens);
   if(hash!=link_delayed_reset_goldens[index]){fprintf(stderr,"FAIL inverse link group=%u ntsc=%u\n",index,ntsc);return 1;}
#endif
   ++index;++groups;
  }
  CHECK(index==16u*(sizeof anchors/sizeof *anchors));
 }
 if(!golden)printf("PASS: delayed fast-pair relinking with STIMER: %u PAL/NTSC profiles, %u groups, %llu clock steps with shared prefixes; both pairs, two full longest timer periods, plain/IRQEN ACK, C012294 fingerprints\n",cases,groups,(unsigned long long)clocks);
 return 0;
}
