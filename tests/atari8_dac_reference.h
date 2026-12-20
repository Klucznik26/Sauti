#ifndef ATARI8_TEST_DAC_REFERENCE_H
#define ATARI8_TEST_DAC_REFERENCE_H
/* Test-only analytic E.2 magnitude, independent of production LUT/kernel. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <math.h>
static inline double atari8_test_dac_curve(double x)
{return x<=.14?x:.14+(1-exp(-2.85*(x-.14)))/2.85;}
static inline uint16_t atari8_test_dac_weight(unsigned weight)
{return (uint16_t)(65535*atari8_test_dac_curve(weight/412.)/atari8_test_dac_curve(1.)+.5);}
static inline uint16_t atari8_test_dac(const Atari8Pokey *p)
{
    unsigned sum=0;
    for(unsigned ch=0;ch<4;++ch){
        unsigned gate=p->output[ch]^(ch<2?p->filter_latch[ch]:0);
        if((p->audc[ch]&16u)||gate){
            unsigned v=p->audc[ch];
            sum+=(v&1u)*6u+((v>>1)&1u)*13u+((v>>2)&1u)*28u+((v>>3)&1u)*56u;
        }
    }
    return atari8_test_dac_weight(sum);
}
#endif
