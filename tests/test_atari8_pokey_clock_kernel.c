/* Exercise the actual linked NASM/portable object, including non-boolean Init.
 * Functional conformance is covered separately by short-Init chip goldens. */
#include "../src/decoders/retro/atari8/atari8_pokey_clock_kernel.h"
#include <stdio.h>
#include <stdint.h>
static int compare(uint32_t state,unsigned init)
{
    uint32_t expected=atari8_pokey_source_clock_c(state,init);
    uint32_t actual=sauti_pokey_source_clock_step(state,init);
    if(actual==expected)return 0;
    fprintf(stderr,"FAIL source clock state=%u Init=%u native=%u portable=%u\n",state,init,actual,expected);
    return 1;
}
int main(void)
{
    const unsigned inits[]={0,1,2,UINT32_MAX};
    unsigned cases=0;
    for(uint32_t state=0;state<16384u;++state)
        for(unsigned i=0;i<4u;++i){
            if(compare(state,inits[i]))return 1;
            ++cases;
        }
    uint32_t state=31u,random=1u;
    for(unsigned i=0;i<1000000u;++i){
        random=random*1664525u+1013904223u;
        unsigned init=(random>>28)&1u;
        if(compare(state,init))return 1;
        state=sauti_pokey_source_clock_step(state,init)&16383u;
    }
    printf("PASS: physical source clock kernel: %u exhaustive inputs and 1000000-step history\n",cases);
    return 0;
}
