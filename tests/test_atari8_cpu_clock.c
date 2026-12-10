#include "../src/decoders/retro/atari8/atari8_cpu_clock.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
uint64_t sauti_atari8_cpu_clocks_reference(uint32_t phase,uint32_t cycles);
static unsigned refresh(uint64_t cycle)
{
    unsigned phase=(unsigned)(cycle%114u);
    return phase>=25u&&phase<=57u&&(phase-25u)%4u==0;
}
static uint64_t rank(uint64_t cycle)
{
    uint64_t count=(cycle/114u)*105u;
    for(unsigned i=0;i<cycle%114u;++i)if(!refresh(i))++count;
    return count;
}
int main(void)
{
    uint64_t checks=0;
    for(unsigned phase=0;phase<114;++phase){
        uint64_t master=phase;
        CHECK(!sauti_atari8_cpu_clocks(phase,0));
        for(unsigned cpu=1;cpu<=65536;++cpu){
            while(refresh(master))++master;
            ++master;
            CHECK(sauti_atari8_cpu_clocks(phase,cpu)==master-phase);
            CHECK(sauti_atari8_cpu_clocks_reference(phase,cpu)==master-phase);++checks;
        }
    }
    uint32_t random=0x27531409u;
    for(unsigned i=0;i<200000;++i){
        random^=random<<13;random^=random>>17;random^=random<<5;
        unsigned phase=i<114u?i:random%114u;uint32_t count=i<114u?UINT32_MAX:random;
        uint64_t elapsed=sauti_atari8_cpu_clocks(phase,count);
        CHECK(elapsed==sauti_atari8_cpu_clocks_reference(phase,count));
        CHECK(rank(phase+elapsed)-rank(phase)==count);
        if(count)CHECK(!refresh(phase+elapsed-1u));
        uint32_t first=count/2u;uint64_t left=sauti_atari8_cpu_clocks(phase,first);
        CHECK(left+sauti_atari8_cpu_clocks((uint32_t)((phase+left)%114u),count-first)==elapsed);++checks;
    }
    printf("PASS: CPU/master refresh clock: %llu scalar/differential/rank/composition cases, all 114 entry phases and full uint32 range\n",(unsigned long long)checks);
    return 0;
}
