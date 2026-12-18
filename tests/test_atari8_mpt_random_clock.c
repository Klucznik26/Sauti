#include "../src/decoders/retro/atari8/atari8_mpt_random_clock.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
uint32_t sauti_mpt_random_jump_reference(uint32_t,uint64_t,unsigned);
static uint32_t scalar(uint32_t s,unsigned mode)
{
    unsigned visible=(s>>8)&255u,extension=s&255u;
    unsigned feedback=1u^(((visible>>5)^visible)&1u);
    unsigned top=mode==0?(extension&1u):mode==1?feedback:0;
    return (top<<16)|(((visible>>1)|((s>>16)<<7))<<8)|((extension>>1)|(feedback<<7));
}
static void jumps(void)
{
    uint32_t seed=0x18731u;unsigned cases=0;
    for(unsigned mode=0;mode<3;++mode){
        for(unsigned state=0;state<131072;++state){
            uint32_t expected=scalar(state,mode);
            CHECK(sauti_mpt_random_jump(state,1,mode)==expected);
            CHECK(sauti_mpt_random_jump_reference(state,1,mode)==expected);++cases;
        }
        const unsigned counts[]={0,1,2,3,7,17,31,255,511,1024,131071};
        for(unsigned sample=0;sample<64;++sample){
            seed=seed*1664525u+1013904223u;uint32_t s=seed&0x1ffffu;
            for(unsigned c=0;c<sizeof counts/sizeof counts[0];++c){
                uint32_t expected=s;
                for(unsigned n=0;n<counts[c];++n)expected=scalar(expected,mode);
                CHECK(sauti_mpt_random_jump(s,counts[c],mode)==expected);
                CHECK(sauti_mpt_random_jump_reference(s,counts[c],mode)==expected);++cases;
            }
            uint64_t first=UINT64_MAX/2u,second=first+1u;
            uint32_t split=sauti_mpt_random_jump(sauti_mpt_random_jump(s,first,mode),second,mode);
            CHECK(split==sauti_mpt_random_jump(s,UINT64_MAX,mode));
            CHECK(split==sauti_mpt_random_jump_reference(s,UINT64_MAX,mode));++cases;
        }
    }
    printf("PASS: RANDOM affine jump: %u scalar/differential cases, all 17-bit states, 64-bit counts\n",cases);
}
static void same(const Atari8MptRandomClock *s,const Atari8Pokey *p)
{
    uint8_t value=0;CHECK(atari8_pokey_read(p,10,&value));
    CHECK(s->shared==p->poly_shared&&s->select_delay==p->poly_select_delay&&
        s->feedback_delay==p->poly_feedback_delay&&s->initial_delay==p->initial_poly_delay&&
        atari8_mpt_random_value(s)==value);
}
static void timelines(void)
{
    const unsigned counts[]={0,1,2,3,8,17,28,114,511,8193};unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned phase=0;phase<12;++phase){
        Atari8Pokey p;Atari8MptRandomClock s;
        atari8_pokey_reset(&p,ntsc!=0);atari8_mpt_random_reset(&s);same(&s,&p);
        for(unsigned step=0;step<120;++step){
            unsigned reg=step%3==0?8u:step%3==1?15u:step%8u;
            uint8_t value=reg==8?(uint8_t)((step+phase)&1u?0x80:0):reg==15?(uint8_t)((step+phase)&3u):(uint8_t)step;
            CHECK(atari8_pokey_write(&p,(uint8_t)reg,value));
            CHECK(atari8_mpt_random_write(&s,(uint16_t)(0xd200u+reg),value));same(&s,&p);
            unsigned n=counts[(step+phase)%10];
            atari8_pokey_step(&p,n);atari8_mpt_random_advance(&s,n);same(&s,&p);++cases;
        }
    }
    printf("PASS: RANDOM minimal/full POKEY: %u PAL/NTSC timeline segments, reset, Init, selectors and zero clocks\n",cases);
}
int main(void){jumps();timelines();return 0;}
