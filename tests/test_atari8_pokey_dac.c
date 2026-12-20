#include "../src/decoders/retro/atari8/atari8_pcm.h"
#include "../src/decoders/retro/atari8/atari8_pokey_dac_kernel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);exit(1);}}while(0)
static unsigned bit_weight(unsigned volume)
{return (volume&1u)*6u+((volume>>1)&1u)*13u+((volume>>2)&1u)*28u+((volume>>3)&1u)*56u;}
static double curve(double x)
{return x<=.14?x:.14+(1-exp(-2.85*(x-.14)))/2.85;}
int main(void)
{
    unsigned long cases=0;
    for(unsigned packed=0;packed<65536u;++packed){
        uint32_t audc=0;
        for(unsigned ch=0;ch<4;++ch)audc|=((packed>>(ch*4))&15u)<<(ch*8);
        for(unsigned forced=0;forced<16;++forced)for(unsigned gates=0;gates<16;++gates){
            uint32_t control=audc;unsigned expected=0;
            for(unsigned ch=0;ch<4;++ch){
                if(forced&(1u<<ch))control|=16u<<(ch*8);
                if((forced|gates)&(1u<<ch))expected+=bit_weight((packed>>(ch*4))&15u);
            }
            CHECK(sauti_pokey_dac_weight(control,gates)==expected);
            CHECK(sauti_pokey_dac_weight(control|UINT32_C(0xe0e0e0e0),gates|0xfffffff0u)==expected);
            CHECK(atari8_pokey_dac_weight_c(control,gates)==expected);
            ++cases;
        }
        Atari8Pokey p;atari8_pokey_reset(&p,false);
        for(unsigned ch=0;ch<4;++ch)p.audc[ch]=(uint8_t)(16u|((packed>>(4*ch))&15u));
        unsigned weight=0;for(unsigned ch=0;ch<4;++ch)weight+=bit_weight(p.audc[ch]&15u);
        unsigned expected=(unsigned)(65535*curve(weight/412.)/curve(1.)+.5);
        CHECK(atari8_pcm_pokey_dac(&p)==expected);
        /* Remove volume-only and exercise both XOR latches, all raw gates. */
        for(unsigned ch=0;ch<4;++ch){p.audc[ch]&=15u;p.output[ch]=(uint8_t)((packed>>ch)&1u);}
        for(unsigned filters=0;filters<4;++filters){
            p.filter_latch[0]=filters&1u;p.filter_latch[1]=(filters>>1)&1u;weight=0;
            for(unsigned ch=0;ch<4;++ch)if(p.output[ch]^(ch<2?p.filter_latch[ch]:0))weight+=bit_weight(p.audc[ch]);
            expected=(unsigned)(65535*curve(weight/412.)/curve(1.)+.5);
            CHECK(atari8_pcm_pokey_dac(&p)==expected);
        }
    }
    Atari8Pokey p;atari8_pokey_reset(&p,false);p.audc[0]=24;
    unsigned a=atari8_pcm_pokey_dac(&p);CHECK(atari8_pokey_level(&p)==8);
    p.audc[0]=p.audc[1]=19;p.audc[2]=p.audc[3]=17;
    CHECK(atari8_pokey_level(&p)==8);CHECK(atari8_pcm_pokey_dac(&p)<a);
    printf("PASS weighted DAC: %lu kernel profiles,65536 volume tuples/filter gates, independent formula and equal-sum counterexample\n",cases);
    return 0;
}
