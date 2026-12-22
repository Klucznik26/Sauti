/* Actual NASM/portable object: exhaustive ten-bit FSM and history checks.
 * Functional conformance is covered separately by external chip goldens. */
#include "../src/decoders/retro/atari8/atari8_pokey_receive_kernel.h"
#include <stdio.h>
int main(void)
{
    unsigned cases=0;
    for(uint32_t state=0;state<1024u;++state)for(uint32_t flags=0;flags<8u;++flags){
        uint32_t expected=atari8_pokey_receive_idle_c(state,flags);
        uint32_t actual=sauti_pokey_receive_idle_step(state,flags);
        if(actual!=expected){fprintf(stderr,"FAIL receive kernel state=%u flags=%u actual=%u expected=%u\n",state,flags,actual,expected);return 1;}
        ++cases;
    }
    uint32_t a=2u,b=2u,random=1u;
    for(unsigned i=0;i<1000000u;++i){
        random=random*1664525u+1013904223u;unsigned flags=(random>>24)&7u;
        a=atari8_pokey_receive_idle_c(a,flags);b=sauti_pokey_receive_idle_step(b,flags);
        if(a!=b){fprintf(stderr,"FAIL receive kernel walk=%u\n",i);return 1;}
    }
    printf("PASS: idle receive kernel: %u exhaustive inputs and 1000000-step history\n",cases);
    return 0;
}
