#ifndef ATARI8_POKEY_CLOCK_KERNEL_H
#define ATARI8_POKEY_CLOCK_KERNEL_H
#include <stdint.h>
/* Private physical divider step. Bits 0..4 and 5..11 hold the two shift
 * chains, bits 12/13 their delayed row outputs. Reset state is 31.
 * Return low 14 next-state bits and raw 64/15 kHz pulses in bits 16/17.
 * Init gates the heads; stored stages and output propagation persist. */
uint32_t sauti_pokey_source_clock_step(uint32_t state,unsigned init);
static inline uint32_t atari8_pokey_source_clock_c(uint32_t state,unsigned init)
{
    unsigned a=state&31u,b=(state>>5)&127u;
    unsigned row_a=a==2u,row_b=b==73u;
    unsigned feedback_a=((a>>2)^(a>>4))&1u;
    unsigned feedback_b=((b>>5)^(b>>6))&1u;
    unsigned next_a=((a<<1)&30u)|(unsigned)(init||row_a||feedback_a);
    unsigned next_b=((b<<1)&126u)|(unsigned)(!init&&(row_b||!feedback_b));
    return next_a|(next_b<<5)|(row_a<<12)|(row_b<<13)|((state&12288u)<<4);
}
static inline uint32_t atari8_pokey_source_clock_step(uint32_t state,unsigned init)
{
#ifdef SAUTI_POKEY_DAC_EXTERNAL
    return sauti_pokey_source_clock_step(state,init);
#else
    return atari8_pokey_source_clock_c(state,init);
#endif
}
#endif
