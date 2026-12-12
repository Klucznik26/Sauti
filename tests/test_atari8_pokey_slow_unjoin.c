/* C012294-derived slow-unjoin traces include the full running prefix.
 * No reference code or counter injection. Selected IRQST bits (0/1 for
 * pair 1, bit 2 for pair 2) are checked after unjoin, at every clock. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_slow_unjoin_cases.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}}while(0)
static const uint64_t expected[]={
UINT64_C(0xd4b7e85b8fc69343),
UINT64_C(0xec7d733611937826),
UINT64_C(0x5c0e87e6e26f0129),
UINT64_C(0xc9e004d98d33f46b),
UINT64_C(0x08f41129c674df62),
UINT64_C(0xbb9a5d731053787e),
UINT64_C(0xe00d4f3fb19eca4e),
UINT64_C(0x3e68319ba9179e9c),
UINT64_C(0x1f0f71cd1f83c3c4),
UINT64_C(0xa2f9411fdda053e8),
UINT64_C(0xb105860216f3e275),
UINT64_C(0x67ef028d82df0b22),
UINT64_C(0xb3c4a4fd08bb0fd3),
UINT64_C(0xa4ec28227b308c72),
UINT64_C(0xb9bf343bca2cd878),
UINT64_C(0xac0e50f331c8054a),
UINT64_C(0xf5567a60e7109322),
UINT64_C(0x55f4d11ddaecaec6),
UINT64_C(0x5073974c70a3030b),
UINT64_C(0x00487a6299fe51ac),
UINT64_C(0xa462192ce65302d7),
UINT64_C(0x1ed51746852d6ea9),
UINT64_C(0x8f7ac7a6a443b67f),
UINT64_C(0x77ff02827821566b),
UINT64_C(0x1ad960548756e13c),
UINT64_C(0xa47340167764053a),
UINT64_C(0xa5c97aff94351280),
UINT64_C(0xf2f3ece1eb1d448b),
UINT64_C(0xece5f3137729b4f6),
UINT64_C(0xb971ad873a54b38c),
UINT64_C(0x9e23ff15469d7512),
UINT64_C(0x77ff02827821566b),
UINT64_C(0x1ad960548756e13c),
UINT64_C(0xa47340167764053a),
UINT64_C(0xa5c97aff94351280),
UINT64_C(0x43193ab27e388b90),
UINT64_C(0x77ca7a1682ee5ffa),
UINT64_C(0xec49e6748756e369),
UINT64_C(0xd8b9024b27d2a5cc),
UINT64_C(0x43b3cc39863b6f48),
UINT64_C(0xe98a0ae6d0d55eec),
UINT64_C(0x0c911cbacaaec9c3),
UINT64_C(0x1512a4ab3d772fa6),
UINT64_C(0x09d38ad83f6c45b5),
UINT64_C(0xb3c97665d36ef9a1),
UINT64_C(0x56de6a77ac5a4458),
UINT64_C(0xee81ccbb424ea64b),
UINT64_C(0x43b3cc39863b6f48),
UINT64_C(0xe98a0ae6d0d55eec),
UINT64_C(0x0c911cbacaaec9c3),
UINT64_C(0x1512a4ab3d772fa6),
UINT64_C(0x6702d1f44524d2dc),
UINT64_C(0x8cf06bb3d2fbb3ed),
UINT64_C(0x6bcc33a4068a6789),
UINT64_C(0x8cf06bb3d2fbb3ed),
UINT64_C(0x67c20ca1ed3250c9),
UINT64_C(0x7b409e57f990ed33),
UINT64_C(0xf934182be8620328),
UINT64_C(0x7b409e57f990ed33),
UINT64_C(0x2b2ca31ac2e7eb90),
UINT64_C(0x5920935bd31bdbb8),
};
static void write_reg(Atari8Pokey *p,unsigned reg,unsigned v)
{CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)v));}
static uint64_t hash_state(uint64_t hash,const Atari8Pokey *p,unsigned mask)
{
    unsigned bits=0;uint8_t irq=0;
    for(unsigned ch=0;ch<4;++ch)bits|=p->output[ch]<<ch;
    bits|=p->filter_latch[0]<<4;bits|=p->filter_latch[1]<<5;
    hash^=bits;hash*=UINT64_C(1099511628211);
    hash^=atari8_pokey_level(p);hash*=UINT64_C(1099511628211);
    CHECK(atari8_pokey_read(p,14,&irq));
    hash^=irq&mask;hash*=UINT64_C(1099511628211);
    return hash;
}
int main(void)
{
    unsigned cases=0;uint64_t clocks=0,prefix_clocks=0;
    CHECK(sizeof expected/sizeof expected[0]==sizeof slow_unjoin_cases/sizeof slow_unjoin_cases[0]);
    for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned i=0;i<sizeof expected/sizeof expected[0];++i){
        const unsigned *c=slow_unjoin_cases[i];Atari8Pokey p;
        unsigned low=c[4],mask=low?4u:3u;
        atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        write_reg(&p,15,0);atari8_pokey_step(&p,64);
        write_reg(&p,8,(low?8u:16u)|c[0]|6u);
        for(unsigned ch=0;ch<4;++ch){
            write_reg(&p,2u*ch,ch==low?c[2]:ch==low+1u?c[5]:7u);
            write_reg(&p,2u*ch+1u,ch==low||ch==low+1u?(c[1]<<5)|15u:0xafu);
        }
        write_reg(&p,15,3);write_reg(&p,9,0);
        unsigned period=c[0]?114u:28u;
        unsigned pre=1000u+2u*((c[5]<<8)+c[2]+1u)*period+c[3]+1u;
        uint64_t hash=UINT64_C(14695981039346656037);
        for(unsigned t=0;t<pre;++t){
            atari8_pokey_step(&p,1);++prefix_clocks;hash=hash_state(hash,&p,0);
        }
        write_reg(&p,14,0);write_reg(&p,14,mask);write_reg(&p,8,c[0]|6u);
        unsigned span=(c[2]+1u)*period+512u;
        for(unsigned t=0;t<span;++t){
            atari8_pokey_step(&p,1);++clocks;hash=hash_state(hash,&p,mask);
        }
        if(hash!=expected[i]){fprintf(stderr,"FAIL slow unjoin case=%u ntsc=%u\n",i,ntsc);return 1;}
        ++cases;
    }
    printf("PASS slow unjoin waveform/filter/level/selected IRQ: %u cases, %llu prefix + %llu post clocks\n",
        cases,(unsigned long long)prefix_clocks,(unsigned long long)clocks);
    return 0;
}
