#ifndef RMT_FAULT_FIXTURE_H
#define RMT_FAULT_FIXTURE_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
/* Own synthetic two-row module: valid first instrument, unsupported vibrato
 * in the second. FASTPLAY=1 at 8 kHz fails before the first PCM frame. */
static inline size_t rmt_fault_fixture(uint8_t *data,bool stereo)
{
    uint8_t *m=data+6; unsigned channels=stereo ? 8u : 4u;
    size_t size=6u+0x46u+channels*2u; memset(data,0,size);
    data[0]=data[1]=0xff; data[3]=data[5]=0x40; data[4]=(uint8_t)(size-7u);
    memcpy(m,stereo ? "RMT8" : "RMT4",4); m[4]=2; m[5]=m[6]=m[7]=1;
    m[8]=0x10; m[9]=0x40; m[10]=0x14; m[11]=0x40;
    m[12]=0x16; m[13]=0x40; m[14]=0x46; m[15]=0x40;
    const uint8_t pointers[]={0x18,0x40,0x2b,0x40,0x3e,0x42,0x40,0x40};
    const uint8_t instrument[]={12,12,16,13,0,0,0,0,0,0,0,0,0,255,26,60,255,26,100};
    const uint8_t track[]={0xd8,3,0xe3,7};
    memcpy(m+0x10,pointers,sizeof pointers);
    memcpy(m+0x18,instrument,sizeof instrument); memcpy(m+0x2b,instrument,sizeof instrument);
    m[0x33]=1; m[0x34]=4;
    memcpy(m+0x3e,track,sizeof track); memcpy(m+0x42,track,sizeof track);
    memset(m+0x46,0xff,channels); m[0x46]=0; if (stereo) m[0x4a]=0;
    m[0x46+channels]=0xfe; m[0x48+channels]=0x46; m[0x49+channels]=0x40;
    return size;
}
#endif
