/* What a plain MPT 2.4 file leaves out: the pitches and tables of the original
 * driver, as numbers, and the checks that a file really is such a module. */
#include "atari8_mpt_standard.h"
#include <string.h>
/* Pitches the original driver writes for paired-bass notes (the scale shared
 * with docs/ATARI8_CMC_FORMAT.md). Notes are bytes and are not checked: the
 * driver reads on, so the low bytes continue into the high ones and those into
 * its volume scale, sixteen evenly spaced steps around $18 per row. */
static const uint16_t bass_pitch[63]={
    24160,3570,3379,3222,3042,2872,2700,2560,2410,2280,2154,2031,
    1920,1800,1710,1606,1510,1429,1345,1270,1200,1134,1072,1014,
    955,900,850,802,756,712,672,634,597,564,532,501,
    472,445,420,397,375,352,334,312,295,277,262,247,
    232,219,207,195,184,172,162,154,144,136,127,120,
    112,106,100
};
static const int16_t volume_row[16][2]={ /* slope and offset, in 1/256 */
    {17,0},{57,-315},{102,-665},{114,-771},{146,-1023},{154,-1081},
    {171,-1200},{183,-1319},{199,-1451},{205,-1488},{210,-1543},{219,-1608},
    {228,-1697},{233,-1737},{236,-1761},{256,-1921}
};
static uint8_t volume_step(unsigned volume,unsigned value)
{
    const int16_t *row=volume_row[volume];
    return (uint8_t)((0x18*256+row[0]*(int)value+row[1])/256);
}
void atari8_mpt_standard_bass(uint8_t low[256],uint8_t high[256])
{
    for(unsigned i=0;i<256;++i){
        high[i]=i<63?(uint8_t)(bass_pitch[i]>>8):i==63?0:volume_step((i-64)>>4,i&15u);
        low[i]=i<63?(uint8_t)bass_pitch[i]:high[i-63];
    }
}
/* A sampler note plays its frequency in Hz, rounded down: sixty equal-tempered
 * notes from C1 (32.7 Hz) up. The top octave is kept in 1/16 Hz. */
static uint16_t sample_pitch(unsigned note)
{
    static const uint16_t top[12]={8372,8869,9397,9956,10548,11175,11839,12543,13289,14080,14917,15804};
    return (uint16_t)(top[note%12]>>(8-note/12));
}
/* The memory a sampler needs from the driver: its entry jump and the tables.
 * No program code is reproduced; every other byte is zero, which only a
 * module reading samples from the driver itself could notice. */
void atari8_mpt_standard_resident(uint8_t out[ATARI8_MPT_RESIDENT_SIZE])
{
    uint8_t low[256],high[256];
    memset(out,0,ATARI8_MPT_RESIDENT_SIZE);
    out[0]=0x4c;out[1]=0xcd;out[2]=0x0b;out[3]=0xad;
    atari8_mpt_standard_bass(low,high);
    memcpy(out+0x4c6,low,63);memcpy(out+0x505,high,64);
    for(unsigned i=0;i<256;++i)out[0x545+i]=volume_step(i>>4,i&15u);
    for(unsigned i=0;i<60;++i){out[0x645+i]=(uint8_t)sample_pitch(i);out[0x681+i]=(uint8_t)(sample_pitch(i)>>8);}
}
static unsigned word_at(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
/* The first track always follows the header, at load address + $1ca. */
bool atari8_mpt_plain_module(const uint8_t *data,size_t size)
{
    if(!data||size<6u+0x1cau+2u||data[0]!=data[1]||(data[0]!=255&&data[0]))return false;
    unsigned base=word_at(data+2),end=word_at(data+4);
    const uint8_t *p=data+6;
    if(end<base||base+0x1cau>end||(p[0x1c0]|(unsigned)p[0x1c4]<<8)!=base+0x1cau)return false;
    for(unsigned i=0;i<96;++i){
        unsigned at=word_at(p+2*i);
        if(i>=32&&at&&(at<base+0x1cau||at>end))return false;
    }
    return true;
}
/* Some modules keep a stale pointer to an instrument that was never saved.
 * Such an instrument is missing; only a note that uses it is an error. */
void atari8_mpt_drop_outside_instruments(uint8_t *data,size_t size)
{
    if(!atari8_mpt_plain_module(data,size))return;
    unsigned base=word_at(data+2),end=word_at(data+4);
    for(unsigned i=0;i<32;++i){
        unsigned at=word_at(data+6+2*i);
        if(at<base+0x1cau||at>end)data[6+2*i]=data[7+2*i]=0;
    }
}
