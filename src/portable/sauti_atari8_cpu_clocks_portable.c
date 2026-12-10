#include "../decoders/retro/atari8/atari8_cpu_clock.h"
uint64_t sauti_atari8_cpu_clocks(uint32_t phase,uint32_t cycles)
{
    if(!cycles)return 0;
    unsigned skipped=phase>25u?(phase-22u)/4u:0u;
    if(skipped>9u)skipped=9u;
    uint64_t rank=(uint64_t)(phase-skipped)+cycles-1u;
    uint64_t lines=rank/105u;unsigned slot=(unsigned)(rank%105u);
    unsigned extra=slot>=25u?1u+(slot-25u)/3u:0u;
    if(extra>9u)extra=9u;
    return lines*114u+slot+extra+1u-phase;
}
