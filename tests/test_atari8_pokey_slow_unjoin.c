/* C012294-derived slow unjoin waveform/filter/linear-level/selected IRQ traces.
 * No reference code or counter injection. IRQST bits 0/1 are checked at
 * every clock; this is not acceptance of arbitrary register sequences. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_slow_unjoin_cases.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static const uint64_t expected[]={
UINT64_C(0x2788db034018d9dd),
UINT64_C(0xe979bafc9f88b4c3),
UINT64_C(0xe23d8c7e1e07a1d5),
UINT64_C(0x969d397e70282558),
UINT64_C(0x3d15b17fe9a66f5e),
UINT64_C(0x3c9ff1a5da983a6a),
UINT64_C(0xde50aa5ec7f9ac58),
UINT64_C(0x7ac7455296b3c28c),
UINT64_C(0x3f52df76c221e097),
UINT64_C(0xb72789437a35d0ef),
UINT64_C(0xffbfcc8d6630c136),
UINT64_C(0x9011d4bd40f69a88),
UINT64_C(0x89c4d2ae0d8a0152),
UINT64_C(0x3e2e27001e621b12),
UINT64_C(0xe50e569759d89ae8),
UINT64_C(0x6f88876ef1cf4d4e),
UINT64_C(0xc79e04ea0846a3a7),
UINT64_C(0x31d886f2f22dc387),
UINT64_C(0x436520428ac7df3c),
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
            uint8_t irq=0;CHECK(atari8_pokey_read(&p,14,&irq));
            hash^=irq&3u;hash*=UINT64_C(1099511628211);
        }
        if(hash!=expected[i]){fprintf(stderr,"FAIL slow unjoin case=%u ntsc=%u\n",i,ntsc);return 1;}
        ++cases;
    }
    printf("PASS slow unjoin waveform/filter/level/selected IRQ: %u cases, %llu clocks\n",cases,(unsigned long long)clocks);
    return 0;
}
