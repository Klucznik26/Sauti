/* Short Init must propagate through physical clock chains and preserve
 * committed filter pulses. Goldens are external C012294 fingerprints,
 * never native output. The optional reference build compares every clock. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_short_init_golden.h"
#endif
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
typedef struct {
    Atari8Pokey native;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    ad_pokey reference;
#endif
} Pair;
static void write_reg(Pair *p,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(&p->native,(uint8_t)reg,(uint8_t)value));
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    ad_pokey_write(&p->reference,(uint8_t)reg,(uint8_t)value);
#endif
}
static void step(Pair *p,unsigned cycles)
{
    atari8_pokey_step(&p->native,cycles);
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    ad_pokey_advance(&p->reference,cycles);
#endif
}
static unsigned native_state(const Atari8Pokey *p)
{
    unsigned bits=0;uint8_t irq=0;
    for(unsigned ch=0;ch<4u;++ch)bits|=p->output[ch]<<ch;
    bits|=p->filter_latch[0]<<4;bits|=p->filter_latch[1]<<5;
    bits|=(unsigned)atari8_pokey_level(p)<<6;
    CHECK(atari8_pokey_read(p,14,&irq));
    bits|=(irq&7u)<<12;bits|=(unsigned)atari8_pokey_irq(p)<<15;
    return bits;
}
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
static unsigned reference_state(ad_pokey *p)
{
    unsigned bits=0,level=0;
    for(unsigned ch=0;ch<4u;++ch){
        bits|=p->out[ch]<<ch;
        unsigned bit=p->out[ch]^(ch<2u?p->highpass_latch[ch]:0u);
        if((p->AUDC[ch]&16u)||bit)level+=p->AUDC[ch]&15u;
    }
    bits|=p->highpass_latch[0]<<4;bits|=p->highpass_latch[1]<<5;
    bits|=level<<6;bits|=(ad_pokey_read(p,14)&7u)<<12;
    bits|=(unsigned)ad_pokey_irq_asserted(p)<<15;
    return bits;
}
#endif
int main(int argc,char **argv)
{
    bool emit=false;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    emit=argc==2&&!strcmp(argv[1],"--emit-golden");
#endif
    if(argc!=1&&!emit)return 2;
    (void)argv;
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<2u;++ntsc){
        unsigned golden=0;
        for(unsigned ci=0;ci<4u;++ci)for(unsigned f3i=0;f3i<2u;++f3i)
        for(unsigned f4i=0;f4i<3u;++f4i)for(unsigned phase=0;phase<12u;++phase)
        for(unsigned hold=1;hold<=10u;++hold){
            const unsigned ctls[]={6,7,38,46},f3s[]={0,7},f4s[]={0,1,7};
            unsigned ctl=ctls[ci],f3=f3s[f3i],f4=f4s[f4i],enter=512u+phase;
            Pair p;atari8_pokey_reset(&p.native,ntsc!=0);p.native.experimental_stimer=true;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
            ad_pokey_init(&p.reference,ntsc?1789773u:1773447u,48000u);
#endif
            write_reg(&p,15,0);step(&p,64);write_reg(&p,15,3);
            write_reg(&p,9,0);step(&p,4);
            write_reg(&p,8,ctl);write_reg(&p,0,3);write_reg(&p,2,7);
            write_reg(&p,4,f3);write_reg(&p,6,f4);
            for(unsigned ch=0;ch<4u;++ch)write_reg(&p,2u*ch+1u,0xaf);
            uint64_t hash=UINT64_C(14695981039346656037);
            for(unsigned t=0;t<enter+hold+512u;++t){
                if(t+1u==enter)write_reg(&p,15,3);
                if(t==enter)write_reg(&p,15,0);
                if(t==enter+hold/2u)write_reg(&p,15,0);
                if(t==enter+hold)write_reg(&p,15,3);
                if(t==enter+hold+1u)write_reg(&p,15,3);
                write_reg(&p,14,0);write_reg(&p,14,7);step(&p,1);
                unsigned actual=native_state(&p.native),expected=actual;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
                expected=reference_state(&p.reference);
                if(actual!=expected){
                    fprintf(stderr,"FAIL short Init: ntsc=%u ctl=%u f3=%u f4=%u phase=%u hold=%u clock=%u native=%04x reference=%04x\n",ntsc,ctl,f3,f4,phase,hold,t,actual,expected);return 1;
                }
#endif
                hash^=expected;hash*=UINT64_C(1099511628211);++clocks;
            }
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
            if(emit&&!ntsc)printf("UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
            CHECK(golden<sizeof short_init_golden/sizeof short_init_golden[0]);
            if(hash!=short_init_golden[golden]){
                fprintf(stderr,"FAIL short Init golden=%u ntsc=%u ctl=%u f3=%u f4=%u phase=%u hold=%u\n",golden,ntsc,ctl,f3,f4,phase,hold);return 1;
            }
#endif
            ++golden;++cases;
        }
        CHECK(golden==2880u);
    }
    if(!emit)printf("PASS: short Init physical clocks/committed filters: %u PAL/NTSC cases, %llu clocks; raw4/filter2/level/IRQST/pin\n",cases,(unsigned long long)clocks);
    return 0;
}
