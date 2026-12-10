#ifndef ATARI8_ANTIC_H
#define ATARI8_ANTIC_H
#include <stdbool.h>
#include <stdint.h>
/* Headless ANTIC VCOUNT, indexed by physical bus slot (before its tick).
 * Hardware Reference 4.10: new scanline visible at h=111, with one slot
 * of lines/2 at frame end before the counter resets at h=112.
 * Reduce before arithmetic so even UINT64_MAX is a valid timeline input. */
static inline uint8_t atari8_antic_vcount(uint64_t cycle,bool ntsc)
{
    unsigned lines=ntsc?262u:312u;
    unsigned frame=(unsigned)(cycle%(lines*114u)),line=frame/114u,h=frame%114u;
    if(h>=111u)++line;
    if(line==lines && h>=112u)line=0;
    return (uint8_t)(line/2u);
}
#endif
