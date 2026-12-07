#ifndef MPT_SEQUENCE_FIXTURE_H
#define MPT_SEQUENCE_FIXTURE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/* Own synthetic music; no reference player or music bytes. */
static void mpt_put16(uint8_t *p,unsigned v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static size_t mpt_sequence_fixture(uint8_t *p,const uint8_t *patterns[4],
    const size_t lengths[4],const uint8_t tracks[4][8],uint8_t rows,uint8_t tempo)
{
    enum { base=0x4000, first=0x1ca+32 };
    memset(p,0,4096); p[0]=p[1]=255; mpt_put16(p+2,base);
    mpt_put16(p+6,base+first); mpt_put16(p+6+62,base+first);
    size_t off=6+first+48; /* A silent instrument with a complete fixed header. */
    for (unsigned ch=0;ch<4;++ch) {
        unsigned address=base+0x1ca+8*ch;
        p[0x1c6+ch]=(uint8_t)address; p[0x1ca+ch]=(uint8_t)(address>>8);
        memcpy(p+0x1d0+ch*8,tracks[ch],8);
        if (lengths[ch]) {
            mpt_put16(p+0x46+ch*2,base+(unsigned)off-6);
            memcpy(p+off,patterns[ch],lengths[ch]); off+=lengths[ch];
        }
    }
    p[0x1ce]=rows; p[0x1cf]=tempo;
    mpt_put16(p+4,base+(unsigned)off-7); return off;
}
#endif
