#ifndef MPT_LOAD_FIXTURE_H
#define MPT_LOAD_FIXTURE_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
static inline void mpt_load_put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline size_t mpt_load_fixture(uint8_t *p,bool padded,bool extended)
{
    const unsigned lengths[2][4]={{6,4,4,4},{6,8,2,2}};
    const unsigned *len=lengths[extended?1:0];unsigned logical=0;
    for(unsigned ch=0;ch<4;++ch)logical+=len[ch];
    unsigned physical=padded?24u:logical,base=0x4000,first=base+0x1cau+logical;
    size_t size=0x1d0u+physical+52u;memset(p,0,size);p[0]=p[1]=255;
    mpt_load_put16(p+2,base);mpt_load_put16(p+4,first+51u);
    mpt_load_put16(p+6,first);mpt_load_put16(p+68,first); /* Shared instrument 0/31. */
    for(unsigned i=0;i<256;++i)p[0xc6u+i]=(uint8_t)(i^0xa5u);
    unsigned offset=0x1d0,addr=base+0x1ca;
    for(unsigned ch=0;ch<4;++ch){
        p[0x1c6u+ch]=(uint8_t)addr;p[0x1cau+ch]=(uint8_t)(addr>>8);
        unsigned n=padded?6u:len[ch];memset(p+offset,255,n);
        p[offset]=(uint8_t)ch;p[offset+1]=0;
        if(n>=4){p[offset+2]=0xfe;p[offset+3]=0;}
        if(n>=6){p[offset+4]=0xfe;p[offset+5]=0;}
        mpt_load_put16(p+0x46u+2u*ch,first+48u+ch);
        offset+=n;addr+=len[ch];
    }
    p[0x1ce]=1;p[0x1cf]=2;
    for(unsigned ch=0;ch<4;++ch)p[0x1d0u+physical+48u+ch]=0xfe;
    return size;
}
static inline size_t mpt_load_bank(uint8_t *p)
{
    memset(p,0,800);p[0]=0x90;p[16]=0x91;p[1]=0x91;p[17]=0x93;
    for(unsigned i=32;i<800;++i)p[i]=(uint8_t)(i*37u);
    return 800;
}
#endif
