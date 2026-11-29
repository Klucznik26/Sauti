#include "../src/decoders/retro/atari8/atari8_rmt_voice.h"
#include <stdio.h>

int main(void)
{
    for (unsigned note=0;note<=60u;++note) {
        uint8_t frequency;
        if (atari8_rmt_equal_pure_frequency((uint8_t)note,&frequency)!=ATARI8_RMT_OK)
            return 1;
        printf("%u %u\n",note,(unsigned)frequency);
    }
    return ferror(stdout) ? 1 : 0;
}
