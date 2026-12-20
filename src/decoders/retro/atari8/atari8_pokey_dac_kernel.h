#ifndef ATARI8_POKEY_DAC_KERNEL_H
#define ATARI8_POKEY_DAC_KERNEL_H
#include <stdint.h>
/* Four AUDC bytes, least significant byte first; outputs bit n is channel n's
 * post-filter gate. Volume-only bypasses that gate. Result: 0..412, in .02V
 * units from Altirra Hardware Reference 2026-01-02 E.2. No state is mutated. */
unsigned sauti_pokey_dac_weight(uint32_t audc,unsigned outputs);
/* Standalone source builds need no assembler object. SDK builds select the
 * external NASM/portable object with SAUTI_POKEY_DAC_EXTERNAL. */
static inline unsigned atari8_pokey_dac_weight_c(uint32_t audc,unsigned outputs)
{
    static const uint8_t weights[16]={0,6,13,19,28,34,41,47,56,62,69,75,84,90,97,103};
    unsigned sum=0;
    for(unsigned ch=0;ch<4;++ch){
        if((audc&16u)||(outputs&1u))sum+=weights[audc&15u];
        audc>>=8;outputs>>=1;
    }
    return sum;
}
#endif
