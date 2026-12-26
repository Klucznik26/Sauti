#ifndef SAUTI_RMT_PLAYER_FIXTURE_H
#define SAUTI_RMT_PLAYER_FIXTURE_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static size_t fixture(uint8_t *f, bool stereo)
{
    uint8_t *m=f+6;
    size_t length=6u+(stereo ? 0x37u : 0x33u);
    memset(f,0,length);
    f[0]=f[1]=0xff; f[3]=0x40; f[4]=stereo ? 0x36 : 0x32; f[5]=0x40;
    memcpy(m,stereo ? "RMT8" : "RMT4",4);
    m[4]=64; m[5]=4; m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x12; m[11]=0x40;
    m[12]=0x13; m[13]=0x40; m[14]=0x2b; m[15]=0x40;
    m[0x10]=0x14; m[0x11]=0x40; m[0x12]=0x27; m[0x13]=0x40;
    m[0x14]=12; m[0x15]=12; m[0x16]=16; m[0x17]=13;
    m[0x21]=0xff; m[0x22]=0x1a; m[0x23]=60;
    m[0x24]=0xff; m[0x25]=0x1a; m[0x26]=100;
    m[0x27]=0xc0; m[0x28]=3; m[0x29]=0x3e; m[0x2a]=63;
    memset(m+0x2b,0xff,stereo ? 8u : 4u);
    m[0x2b]=0;
    if (stereo) m[0x2f]=0;
    size_t jump=stereo ? 0x33u : 0x2fu;
    m[jump]=0xfe; m[jump+1]=0; m[jump+2]=0x2b; m[jump+3]=0x40;
    return length;
}

/* Requires 96 bytes. The second segment holds an ASCIIZ module name. */
static inline size_t named_fixture(uint8_t *f,bool stereo,bool legacy)
{
    size_t size=fixture(f,stereo);
    if (legacy) {
        uint8_t *m=f+6;
        /* v0 stores eight table slots followed by eight control bytes.
         * Move the pattern and sequence to make room for the larger header. */
        memmove(m+0x24,m+0x21,size-6-0x21);
        memset(m+0x14,0,16);
        m[0x1c]=8;
        m[7]=0;
        m[0x12]+=3;
        m[14]+=3;
        m[0x2e + (stereo?8:4)+2]+=3;
        f[4]+=3;
        size+=3;
    }
    const uint8_t names[]={0x00,0x50,0x04,0x50,'T','e','s','t',0};
    memcpy(f+size,names,sizeof names);
    return size+sizeof names;
}
#endif
