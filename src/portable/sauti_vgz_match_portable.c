#include "../decoders/retro/atari8/atari8_vgz.h"
void sauti_vgz_match(uint8_t *window,size_t cursor,size_t distance,size_t count)
{
    size_t source=(cursor-distance)&32767u;cursor&=32767u;
    for(size_t i=0;i<count;i++){
        window[cursor]=window[source];cursor=(cursor+1u)&32767u;source=(source+1u)&32767u;
    }
}
