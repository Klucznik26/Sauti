/* Diagnostic only: force the same SKCTL sequence before all LZSS and SAP-R reads. */
#include "../src/decoders/retro/atari8/atari8_core.h"
#include <stdlib.h>

void __real_atari8_core_reset(Atari8Core *,bool,bool);
void __wrap_atari8_core_reset(Atari8Core *core,bool ntsc,bool stereo)
{
    __real_atari8_core_reset(core,ntsc,stereo);
    for (unsigned i=0;i<atari8_core_channels(core);i++) {
        Atari8Pokey *p=&core->pokey[i];
        if (!atari8_pokey_write(p,15,0)) abort();
        atari8_pokey_step(p,64);
        if (!atari8_pokey_write(p,15,3)) abort();
    }
}
