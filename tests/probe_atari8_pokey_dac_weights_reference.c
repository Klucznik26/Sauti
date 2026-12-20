/* Host diagnostic: four constant volume-only channels; no PCM alignment. */
#include "atari8_pokey.h"
#include "atari8_pcm.h"
#include "c012294.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    ad_pokey reference;Atari8Pokey native;
    ad_pokey_init(&reference,1773447,48000);atari8_pokey_reset(&native,false);
    puts("v0,v1,v2,v3,digital_sum,legacy_uniform_u16,weighted_u16,reference_s32");
    for(unsigned packed=0;packed<65536u;++packed) {
        unsigned sum=0;
        for(unsigned ch=0;ch<4;++ch) {
            unsigned volume=(packed>>(4*ch))&15u;sum+=volume;
            if(!atari8_pokey_write(&native,(uint8_t)(2*ch+1),(uint8_t)(16u|volume)))return 2;
            ad_pokey_write(&reference,2*ch+1,16u|volume);
        }
        if(atari8_pokey_level(&native)!=sum)return 1;
        printf("%u,%u,%u,%u,%u,%u,%u,%d\n",packed&15u,(packed>>4)&15u,(packed>>8)&15u,(packed>>12)&15u,sum,atari8_pokey_curve[sum],atari8_pcm_pokey_dac(&native),reference.audio_level);
    }
    return ferror(stdout)?2:0;
}
