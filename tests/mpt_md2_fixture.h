#ifndef MPT_MD2_FIXTURE_H
#define MPT_MD2_FIXTURE_H
#include "mpt_md1_fixture.h"
static inline size_t mpt_md2_control_music(uint8_t p[4096])
{
    const uint8_t c0[]={0xfe,0xfe,0xfe,0xfe,0xfe,0xd1,0xfe};
    const uint8_t c1[]={0xfe,0xfe,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c2[]={0x40,0xc3,1,0x41,0xfe,0xc0,0xfe,0x4f,5,0x40,6,0xfe};
    const uint8_t c3[]={0x41,2,0x40,0xfe,3,0x4f,4,0x41,5,0xfe};
    const uint8_t *patterns[]={c0,c1,c2,c3};
    const size_t sizes[]={sizeof c0,sizeof c1,sizeof c2,sizeof c3};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,4,0xfe,0},{3,200,0xfe,0}};
    return mpt_sequence_fixture(p,patterns,sizes,tracks,6,1);
}
/* Own mixed POKEY/sample fixture. Sample-only slots 1/15 have no normal
 * instrument pointer. Both POKEY channels exercise instrument 0. */
static inline size_t mpt_md2_player_music(uint8_t p[4096],bool random_action)
{
    const uint8_t c0[]={0x40,3,0xfe,0xfe,0xfe,0xfe,0xd1,0xfe};
    const uint8_t c1[]={0x40,5,0xfe,0xfe,0xfe,0xfe,0xfe};
    const uint8_t c2[]={0x40,0xc3,1,0x41,0xfe,0xc0,0xfe,0x4f,5,0x40,6,0xfe};
    const uint8_t c3[]={0x41,2,0x40,0xfe,3,0x4f,4,0x41,5,0xfe};
    const uint8_t *patterns[]={c0,c1,c2,c3};
    const size_t sizes[]={sizeof c0,sizeof c1,sizeof c2,sizeof c3};
    const uint8_t tracks[4][8]={{0,0,0xfe,0},{1,0,0xfe,0},{2,4,0xfe,0},{3,200,0xfe,0}};
    size_t size=mpt_sequence_fixture(p,patterns,sizes,tracks,6,1);
    unsigned off=(p[6]|(unsigned)p[7]<<8)-0x4000+6;
    for (unsigned j=0;j<16;++j) { p[off+2*j]=0xaf; p[off+2*j+1]=random_action ? 7 : 0; }
    p[off+35]=random_action ? 0 : 0x16; /* bass and both filter auxiliaries */
    p[off+40]=0xff;
    return size;
}
#endif
