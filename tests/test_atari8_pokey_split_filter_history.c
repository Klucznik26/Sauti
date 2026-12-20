/* Register-driven compound split/filter history regression.
 * Golden mode hashes only the external C012294 model, never Sauti state. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_split_filter_history_goldens.h"
typedef char GoldenCount[(sizeof split_filter_history_goldens/sizeof *split_filter_history_goldens == 800u)?1:-1];
#endif
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(2); } } while(0)
typedef struct {
    Atari8Pokey native;
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
    ad_pokey reference;
#endif
} Run;

static void wr(Run *r,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(&r->native,(uint8_t)reg,(uint8_t)value));
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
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
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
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

#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
int main(int argc,char **argv)
#else
int main(void)
#endif
{
 bool golden=false;
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
 if(argc!=2)return 2;
 golden=!strcmp(argv[1],"--golden");
 if(!golden&&strcmp(argv[1],"--regression"))return 2;
#endif
 unsigned cases=0,groups=0;uint64_t clocks=0;
 for(unsigned ntsc=0;ntsc<(golden?1u:2u);++ntsc){
 unsigned index=0;
 for(unsigned kind=0;kind<2;++kind)for(unsigned slow=0;slow<2;++slow)
 for(unsigned initial=0;initial<2;++initial)
 for(unsigned control=kind?1u:0u;control<(kind?4u:2u);++control)
 for(unsigned age=0;age<5;++age)for(unsigned mode=0;mode<8;++mode){
  uint64_t hash=UINT64_C(14695981039346656037);
  for(unsigned li=0;li<2;++li)for(unsigned hi=0;hi<2;++hi)
  for(unsigned mutation=0;mutation<3;++mutation)for(unsigned phase=0;phase<6;++phase){
   Run r;unsigned lofreq=li?255u:0u,hifreq=hi?7u:0u;
   atari8_pokey_reset(&r.native,ntsc!=0);r.native.experimental_stimer=true;
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
   ad_pokey_init(&r.reference,ntsc?1789773:1773447,48000);
#endif
   wr(&r,15,0);atari8_pokey_step(&r.native,64);
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
   ad_pokey_advance(&r.reference,64);
#endif
   wr(&r,8,0x28u|slow|4u|(initial<<1));
   for(unsigned ch=0;ch<4;++ch){wr(&r,2*ch,ch==2u?lofreq:ch==3u?hifreq:7u);wr(&r,2*ch+1,(mode<<5)|15u);}
   wr(&r,15,3);wr(&r,9,0);wr(&r,14,4);
   unsigned pre=2*((hifreq<<8)+lofreq+7)+phase;
   for(unsigned t=0;t<pre;++t){
    if(!kind&&age&&t==pre-age)wr(&r,8,0x28u|slow|4u|((initial^1u)<<1));
    hash=step(&r,hash,0,golden,cases,t);++clocks;
   }
   if(!kind&&!age)wr(&r,8,0x28u|slow|4u|((initial^1u)<<1));
   if(mutation){wr(&r,4,mutation==1u?255u-lofreq:lofreq);wr(&r,6,hifreq+20u);}
   wr(&r,8,(slow^1u)|4u|(kind?2u:control<<1));
   for(unsigned t=0;t<1200u;++t){
    if(kind&&t==age)wr(&r,8,(slow^1u)|4u);
    if(kind&&t==age+control)wr(&r,8,(slow^1u)|6u);
    hash=step(&r,hash,4u,golden,cases,pre+t);++clocks;
   }
   ++cases;
  }
#ifdef POKEY_SPLIT_FILTER_HISTORY_REFERENCE
  if(golden)printf(" UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
  CHECK(index<sizeof split_filter_history_goldens/sizeof *split_filter_history_goldens);
  if(hash!=split_filter_history_goldens[index]){fprintf(stderr,"FAIL split/filter history group index=%u ntsc=%u\n",index,ntsc);return 1;}
#endif
  ++index;++groups;
 }
 CHECK(index==800u);
 }
 if(!golden)printf("PASS: compound split/filter history: %u PAL/NTSC profiles, %u fingerprint groups, %llu clocks; C012294 raw/filter/level/selected IRQST\n",cases,groups,(unsigned long long)clocks);
 return 0;
}
