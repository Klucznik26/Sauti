#ifndef MPT_MD1_FIXTURE_H
#define MPT_MD1_FIXTURE_H
#include "mpt_sequence_fixture.h"
/* Synthetic storage/ownership fixture, not an executable driver. The
 * external oracle supplies real cold bytes for behavioral validation. */
static inline void mpt_md1_fixture_resident(uint8_t cold[0x920],uint16_t play)
{
    for(unsigned i=0;i<0x920;++i)cold[i]=(uint8_t)(i*37u+11u);
    uint16_t init=(uint16_t)(play+0x6cau);
    cold[0]=0x4c;cold[1]=(uint8_t)init;cold[2]=(uint8_t)(init>>8);cold[3]=0xad;
}
static inline size_t mpt_md1_fixture_music(uint8_t p[4096])
{
    const uint8_t row[]={0xfe},*patterns[]={row,row,row,row};
    const size_t sizes[]={1,1,1,1};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    return mpt_sequence_fixture(p,patterns,sizes,tracks,64,6);
}
/* Own samples, one/two pages each; every packed-byte value occurs per page. */
static inline size_t mpt_md1_fixture_bank(uint8_t p[8224],unsigned count)
{
    memset(p,0,8224); unsigned page=0x90; size_t off=32;
    for (unsigned i=0;i<count;++i) {
        unsigned pages=1+(i&1u); p[i]=(uint8_t)page; page+=pages; p[i+16]=(uint8_t)page;
        for (unsigned j=0;j<pages*256u;++j) p[off++]=(uint8_t)(j*37u+i*29u);
    }
    return off;
}
/* Eight rows exercise sample ownership and physical instrument pointers. */
static inline size_t mpt_md1_control_music(uint8_t p[4096],bool random_failure)
{
    const uint8_t c0[]={0x7f,1,0x40,0xfe,2,0x7f,0xfe,3,0x41,4,0x40,5,0xfe};
    const uint8_t c1[]={0x7f,2,0x40,5,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c2[]={0x7f,0,0xfe,0xfe,0x7f,1,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c3[]={0x7f,1,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe,0x7f,2};
    const uint8_t retry[]={0x7f,1,0x7f,2,0xfe,0xfe,0xfe,0xfe,0xfe,0xfe};
    const uint8_t *patterns[]={c0,c1,c2,random_failure ? retry : c3};
    const size_t sizes[]={sizeof c0,sizeof c1,sizeof c2,sizeof c3};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,0,0xfe,0},{3,0,0xfe,0}};
    size_t size=mpt_sequence_fixture(p,patterns,sizes,tracks,8,2);
    unsigned off=(p[6]|(unsigned)p[7]<<8)-0x4000+6;
    for (unsigned i=0;i<16;++i) { p[off+i*2]=0xaf; p[off+i*2+1]=random_failure ? 7 : 0; }
    p[off+40]=255;
    return size;
}
#endif
