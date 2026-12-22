/* Idle-high receive and committed filter pulses across Init/STIMER/AUDCTL.
 * Goldens are external C012294 fingerprints; no reference input feeds native.
 * Whole prefixes are checked, not shifted or restricted to audible windows. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_receive_golden.h"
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

static uint64_t hash;static unsigned golden,cases;static uint64_t clocks;
static bool emit;
static void compare(Pair *p,unsigned ntsc,unsigned group,unsigned index,unsigned clock)
{
    step(p,1);unsigned actual=native_state(&p->native),expected=actual;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    expected=reference_state(&p->reference);
    if(actual!=expected){
        fprintf(stderr,"FAIL receive ntsc=%u group=%u index=%u clock=%u native=%x reference=%x\n",ntsc,group,index,clock,actual,expected);exit(1);
    }
#else
    (void)ntsc;(void)group;(void)index;(void)clock;
#endif
    hash^=expected;hash*=UINT64_C(1099511628211);++clocks;
}
static void finish(unsigned ntsc)
{
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    if(emit&&!ntsc)printf("UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
    (void)ntsc;CHECK(golden<sizeof receive_golden/sizeof receive_golden[0]);
    if(hash!=receive_golden[golden]){fprintf(stderr,"FAIL receive golden=%u native=%016llx expected=%016llx\n",golden,(unsigned long long)hash,(unsigned long long)receive_golden[golden]);exit(1);}
#endif
    ++golden;++cases;
}
static void prepare(Pair *p,unsigned ntsc)
{
    atari8_pokey_reset(&p->native,ntsc!=0);p->native.experimental_stimer=true;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    ad_pokey_init(&p->reference,ntsc?1789773u:1773447u,48000u);
#endif
    write_reg(p,15,0);step(p,64);write_reg(p,15,3);write_reg(p,9,0);step(p,4);
    hash=UINT64_C(14695981039346656037);
}
int main(int argc,char **argv)
{
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    emit=argc==2&&!strcmp(argv[1],"--emit-golden");
#endif
    if(argc!=1&&!emit)return 2;
    (void)argv;
    for(unsigned ntsc=0;ntsc<2u;++ntsc){
        golden=0;
        for(unsigned ci=0;ci<4u;++ci)for(unsigned f3i=0;f3i<2u;++f3i)
        for(unsigned f4i=0;f4i<3u;++f4i)for(unsigned ei=0;ei<3u;++ei)
        for(unsigned hi=0;hi<2u;++hi)for(unsigned variant=0;variant<20u;++variant){
            const unsigned ctls[]={6,7,38,46},f3s[]={0,7},f4s[]={0,1,7},enters[]={548,551,553},holds[]={8,2000};
            unsigned ctl=ctls[ci],f3=f3s[f3i],f4=f4s[f4i],enter=enters[ei],hold=holds[hi];
            Pair p;prepare(&p,ntsc);
            write_reg(&p,8,ctl);write_reg(&p,4,f3);write_reg(&p,6,f4);
            write_reg(&p,1,0xaf);write_reg(&p,5,0xaf);write_reg(&p,7,0xaf);
            unsigned skctl=3;
            for(unsigned t=0;t<enter+hold+1200u;++t){
                if(variant==8&&t+12u==enter){skctl=0x20;write_reg(&p,15,skctl);}
                if(t==enter){skctl=0x13;write_reg(&p,15,skctl);}
                if(t==enter+hold){skctl=3;write_reg(&p,15,skctl);}
                if(variant==1&&t==enter+1u)write_reg(&p,15,skctl);
                if(variant==2&&t==enter+2u){skctl=3;write_reg(&p,15,skctl);}
                if(variant==2&&t==enter+3u){skctl=0x13;write_reg(&p,15,skctl);}
                if(variant==3&&t==enter+1u){skctl=0x10;write_reg(&p,15,skctl);}
                if(variant==3&&t==enter+4u){skctl=0x13;write_reg(&p,15,skctl);}
                if(variant==4&&t==enter+5u){skctl=3;write_reg(&p,15,skctl);}
                if(variant==4&&t==enter+6u){skctl=0x13;write_reg(&p,15,skctl);}
                if(variant==5&&t==enter+1u)write_reg(&p,9,0);
                if(variant==6&&t==enter+2u)write_reg(&p,8,ctl^1u);
                if(variant==7&&t==enter+hold+1u){skctl=0;write_reg(&p,15,skctl);}
                if(variant==7&&t==enter+hold+3u){skctl=3;write_reg(&p,15,skctl);}
                const unsigned stimer_times[]={enter-2u,enter+4u,enter+6u,enter+hold-2u,enter+hold,enter+hold+1u,enter+hold+4u};
                if(variant>=9u&&variant<=15u&&t==stimer_times[variant-9u])write_reg(&p,9,0);
                if(variant==16u&&t==enter+4u)write_reg(&p,8,ctl^8u);
                if(variant==17u&&t==enter+hold)write_reg(&p,8,ctl^8u);
                if(variant==18u&&t==enter+4u)write_reg(&p,8,ctl^32u);
                if(variant==19u&&t==enter+hold)write_reg(&p,8,ctl^32u);
                write_reg(&p,14,0);write_reg(&p,14,7);
                compare(&p,ntsc,0,golden,t);
            }
            finish(ntsc);
        }
        CHECK(golden==2880u);
        for(unsigned div=0;div<2u;++div)for(unsigned source_i=0;source_i<4u;++source_i)
        for(unsigned freq_i=0;freq_i<2u;++freq_i)for(unsigned phase=0;phase<16u;++phase)
        for(unsigned lead=0;lead<4u;++lead)for(unsigned gap=1;gap<=4u;++gap){
            const unsigned sources[]={0,1,7,31},freqs[]={0,7};unsigned enter=512u+phase;
            Pair p;prepare(&p,ntsc);write_reg(&p,8,0x24u|div);
            write_reg(&p,0,sources[source_i]);write_reg(&p,4,freqs[freq_i]);write_reg(&p,6,1);
            for(unsigned ch=0;ch<4u;++ch)write_reg(&p,ch*2u+1u,0xaf);
            for(unsigned t=0;t<enter+2048u;++t){
                if(t==enter-lead)write_reg(&p,9,0);
                if(t==enter)write_reg(&p,8,0x2cu|div);
                if(t==enter+gap)write_reg(&p,8,0x24u|div);
                write_reg(&p,14,0);write_reg(&p,14,7);compare(&p,ntsc,1,golden,t);
            }
            finish(ntsc);
        }
        CHECK(golden==6976u);
    }
    if(!emit)printf("PASS: idle receive and committed filters: %u PAL/NTSC cases, %llu clocks; raw4/filter2/level/IRQST/pin\n",cases,(unsigned long long)clocks);
    return 0;
}
