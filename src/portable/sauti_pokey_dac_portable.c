#include "../decoders/retro/atari8/atari8_pokey_dac_kernel.h"
unsigned sauti_pokey_dac_weight(uint32_t audc,unsigned outputs)
{return atari8_pokey_dac_weight_c(audc,outputs);}
#include "../decoders/retro/atari8/atari8_pokey_clock_kernel.h"
uint32_t sauti_pokey_source_clock_step(uint32_t state,unsigned init)
{return atari8_pokey_source_clock_c(state,init);}
