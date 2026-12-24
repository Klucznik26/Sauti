#include "../decoders/retro/atari8/atari8_pokey_dac_kernel.h"
unsigned sauti_pokey_dac_weight(uint32_t audc,unsigned outputs)
{return atari8_pokey_dac_weight_c(audc,outputs);}
#include "../decoders/retro/atari8/atari8_pokey_clock_kernel.h"
uint32_t sauti_pokey_source_clock_step(uint32_t state,unsigned init)
{return atari8_pokey_source_clock_c(state,init);}
#include "../decoders/retro/atari8/atari8_pokey_receive_kernel.h"
uint32_t sauti_pokey_receive_idle_step(uint32_t state,uint32_t flags)
{return atari8_pokey_receive_idle_c(state,flags);}
#include "../decoders/retro/atari8/atari8_pcm_fir_kernel.h"
float sauti_pcm_fir(const float *samples,const float *coefficients)
{return atari8_pcm_fir_c(samples,coefficients);}
#include "../decoders/retro/atari8/atari8_pokey_quiet_kernel.h"
uint32_t sauti_pokey_quiet(Atari8Pokey *p,uint32_t cycles)
{return atari8_pokey_quiet_c(p,cycles);}
