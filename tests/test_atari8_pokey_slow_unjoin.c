/* C012294-derived slow unjoin waveform/filter/linear-level traces.
 * No reference code or counter injection. IRQ timing is intentionally not
 * covered here: the independent probe reports its remaining differences. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_slow_unjoin_cases.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static const uint64_t expected[]={
UINT64_C(0xf9809bf97a53cc68),
UINT64_C(0x5dcd9b89669fcc82),
UINT64_C(0x2ded1e1152027932),
UINT64_C(0xbf5e6ba49b7378ec),
UINT64_C(0x43fbeff5ff025f1c),
UINT64_C(0x7c8370332eb52441),
UINT64_C(0xa2ed021b26fdfc59),
UINT64_C(0x9731c4b71c57d46c),
UINT64_C(0x169c006b4c52ac10),
UINT64_C(0x95af2a8a0f74d470),
UINT64_C(0x3b0b75061c25853f),
UINT64_C(0x974cff800f83694b),
UINT64_C(0x3aa7fd6f3b196e40),
};
static void write_reg(Atari8Pokey *p,unsigned reg,unsigned v)
{CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v));}
int main(void)
{
    unsigned cases=0;uint64_t clocks=0;
    CHECK(sizeof expected/sizeof expected[0]==sizeof slow_unjoin_cases/sizeof slow_unjoin_cases[0]);
    for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned i=0;i<sizeof expected/sizeof expected[0];++i){
        const unsigned *c=slow_unjoin_cases[i];Atari8Pokey p;
        atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        write_reg(&p,15,0);atari8_pokey_step(&p,64);write_reg(&p,8,16u|c[0]|6u);
        for(unsigned ch=0;ch<4;++ch){
            write_reg(&p,2u*ch,ch==0?c[2]:ch==1?0u:7u);
            write_reg(&p,2u*ch+1u,ch<2u?(c[1]<<5)|15u:0xafu);
        }
        write_reg(&p,15,3);write_reg(&p,9,0);
        unsigned period=c[0]?114u:28u,pre=1000u+2u*(c[2]+1u)*period+c[3]+1u;
        atari8_pokey_step(&p,pre);write_reg(&p,14,0);write_reg(&p,14,3);write_reg(&p,8,c[0]|6u);
        uint64_t hash=UINT64_C(14695981039346656037);unsigned span=(c[2]+1u)*period+512u;
        for(unsigned t=0;t<span;++t){
            atari8_pokey_step(&p,1);++clocks;unsigned bits=0;
            for(unsigned ch=0;ch<4;++ch)bits|=p.output[ch]<<ch;
            bits|=p.filter_latch[0]<<4;bits|=p.filter_latch[1]<<5;
            hash^=bits;hash*=UINT64_C(1099511628211);
            hash^=atari8_pokey_level(&p);hash*=UINT64_C(1099511628211);
        }
        if(hash!=expected[i]){fprintf(stderr,"FAIL slow unjoin case=%u ntsc=%u\n",i,ntsc);return 1;}
        ++cases;
    }
    printf("PASS slow unjoin waveform/filter/level: %u cases, %llu clocks (IRQ not covered)\n",cases,(unsigned long long)clocks);
    return 0;
}
