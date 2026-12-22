/* Slow independent borrows crossing join/source/divider writes.
 * Golden values are whole-prefix C012294 fingerprints, not native output.
 * Optional external build compares every clock directly; no reference code
 * or private reference timer/counter state is bundled or injected. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_compound_join_golden.h"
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
    bool full=true,emit=false;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
    emit=argc==2&&!strcmp(argv[1],"--emit-golden");
#endif
    if(argc!=1&&!emit)return 2;
    (void)argv;
    const unsigned selected_phase[8]={0,1,0,2,0,2,3,0};
    const unsigned selected_delay[8]={1,0,0,0,3,1,0,5};
    const unsigned delays[8]={0,1,2,3,4,5,6,8};
    const unsigned highs[8]={0,1,2,3,7,127,254,255};
    unsigned cases=0,different=0;uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<2u;++ntsc){
        unsigned golden=0;
        for(unsigned low=0;low<4u;low+=2u)
        for(unsigned old=0;old<2u;++old)
        for(unsigned divider=0;divider<2u;++divider)
        for(unsigned phase=0;phase<8u;++phase)
        for(unsigned high_index=0;high_index<8u;++high_index)
        for(unsigned di=0;di<8u;++di)
        for(unsigned action=0;action<8u;++action){
            if(action!=1u&&action!=6u)continue;
            unsigned high=highs[high_index],delay=delays[di];
            if(!full&&(phase!=selected_phase[action]||delay!=selected_delay[action]))continue;
            unsigned link=low?8u:16u,fast=low?32u:64u;
            unsigned join=(old?305u:549u)+phase,frequency=old?282u:526u;
            Pair p;atari8_pokey_reset(&p.native,ntsc!=0);p.native.experimental_stimer=true;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
            ad_pokey_init(&p.reference,ntsc?1789773u:1773447u,48000u);
            ad_pokey_write(&p.reference,15,3);
#endif
            write_reg(&p,15,0);step(&p,64);
            write_reg(&p,15,3);write_reg(&p,9,0);step(&p,4);
            bool case_failed=false;
            uint64_t hash=UINT64_C(14695981039346656037);
            for(unsigned t=0;t<12001u;++t){
                if(!t){
                    write_reg(&p,8,old);write_reg(&p,low*2u+3u,0xaf);
                    write_reg(&p,low*2u+2u,high);write_reg(&p,1,0x6f);
                }
                if(t==frequency)write_reg(&p,low*2u,191);
                if(t+1u==join)write_reg(&p,14,0);
                if(t==join){write_reg(&p,14,7);write_reg(&p,8,link|divider|6u);}
                if(t==join+delay)switch(action){
                case 0:write_reg(&p,8,divider|6u);break;
                case 1:write_reg(&p,8,fast|divider|6u);break;
                case 2:write_reg(&p,9,0);break;
                case 3:write_reg(&p,15,0);break;
                case 4:write_reg(&p,low*2u,7);break;
                case 5:write_reg(&p,low*2u+2u,3);break;
                case 6:write_reg(&p,8,fast|(divider^1u)|6u);break;
                default:break;
                }
                if(action==3u&&t==join+delay+8u)write_reg(&p,15,3);
                step(&p,1);unsigned actual=native_state(&p.native),expected=actual;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
                expected=reference_state(&p.reference);
                if(actual!=expected){
                    fprintf(stderr,"FAIL slow join: ntsc=%u low=%u old=%u divider=%u phase=%u high=%u delay=%u action=%u clock=%u native=%04x reference=%04x\n",ntsc,low,old,divider,phase,high,delay,action,t,actual,expected);case_failed=true;break;
                }
#endif
                hash^=expected;hash*=UINT64_C(1099511628211);++clocks;
            }
            different+=case_failed;
#ifdef SAUTI_POKEY_EXTERNAL_REFERENCE
            if(emit&&!ntsc)printf("UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
            CHECK(golden<sizeof compound_join_golden/sizeof compound_join_golden[0]);
            if(hash!=compound_join_golden[golden]){
                fprintf(stderr,"FAIL slow join golden=%u ntsc=%u low=%u old=%u divider=%u phase=%u high=%u delay=%u action=%u\n",golden,ntsc,low,old,divider,phase,high,delay,action);return 1;
            }
#endif
            ++golden;++cases;
        }
        CHECK(golden==(full?8192u:64u));
    }
    if(!emit)printf("PASS: compound slow join/split+fast/divider: %u PAL/NTSC cases, %llu clocks; raw4/filter2/level/IRQST/pin%s\n",cases,(unsigned long long)clocks,"; C012294 whole-prefix fingerprints");
    if(different)fprintf(stderr,"different=%u\n",different);
    return different?1:0;
}
