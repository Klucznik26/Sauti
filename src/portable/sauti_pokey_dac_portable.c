#include "../decoders/retro/atari8/atari8_pokey_dac_kernel.h"
unsigned sauti_pokey_dac_weight(uint32_t audc,unsigned outputs)
{return atari8_pokey_dac_weight_c(audc,outputs);}
