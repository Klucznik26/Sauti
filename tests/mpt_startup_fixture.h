#ifndef MPT_STARTUP_FIXTURE_H
#define MPT_STARTUP_FIXTURE_H
#include "mpt_md1_fixture.h"
/* Ordinary four-channel notes first; then sample notes after the handoff.
 * Distinct AUDCTL bits on channels 2/3 expose lost mode-0 latch state. */
static inline size_t mpt_startup_music(uint8_t p[4096])
{
    const uint8_t c0[]={0x40,0xc3,5,0xfe,0x5f,6,0x40,2,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c1[]={0x40,0xc5,7,0xfe,0x5f,6,0x40,2,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c2[]={0x5f,0xc7,9,0xfe,0x5f,6,0x40,2,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c3[]={0x5f,0xc9,11,0xfe,0x5f,6,0x40,2,0xfe,0xfe,0xfe,0xfe};
    const uint8_t *patterns[]={c0,c1,c2,c3};
    const size_t sizes[]={sizeof c0,sizeof c1,sizeof c2,sizeof c3};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    size_t size=mpt_sequence_fixture(p,patterns,sizes,tracks,8,2);
    unsigned first=(p[6]|(unsigned)p[7]<<8)-0x4000u+6u;
    for(unsigned i=0;i<256;++i)p[0xc6+i]=(uint8_t)(i*13u+9u);
    for(unsigned i=0;i<32;i+=2){p[first+i]=0xaf;p[first+i+1]=0;}
    p[first+32]=3;p[first+33]=0;p[first+34]=3;p[first+35]=0;
    mpt_put16(p+6+62,0x4000u+(unsigned)size-6u);
    memcpy(p+size,p+first,48);p[size+35]=0x60;size+=48;
    mpt_put16(p+4,0x4000u+(unsigned)size-7u);
    return size;
}
#endif
