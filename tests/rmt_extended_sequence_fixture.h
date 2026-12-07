#ifndef RMT_EXTENDED_SEQUENCE_FIXTURE_H
#define RMT_EXTENDED_SEQUENCE_FIXTURE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/* Own fixture built from the small regression instrument/track layout.
 * Caller provides 8192 output bytes and a standard mono/stereo fixture. */
static inline void rmt_extended_word(uint8_t *p,unsigned value)
{ p[0]=(uint8_t)value; p[1]=(uint8_t)(value>>8); }
static inline size_t rmt_extended_sequence_fixture(uint8_t *out,const uint8_t *base,
    unsigned channels,int all_entries)
{
    uint8_t *m=out+6; unsigned lines=all_entries ? 768 : 258;
    size_t size=6+0x31+lines*channels;
    memset(out,0,size); out[0]=out[1]=255; rmt_extended_word(out+2,0x4000);
    rmt_extended_word(out+4,0x4000+(unsigned)size-7);
    memcpy(m,base+6,16); m[3]=(uint8_t)(channels==8 ? '8' : '4');
    rmt_extended_word(m+8,0x4010); rmt_extended_word(m+10,0x4012);
    rmt_extended_word(m+12,0x4014); rmt_extended_word(m+14,0x4031);
    rmt_extended_word(m+0x10,0x4016);
    m[0x12]=0x29; m[0x13]=0x2d; m[0x14]=m[0x15]=0x40;
    memcpy(m+0x16,base+6+0x14,19);
    memcpy(m+0x29,base+6+0x27,4); memcpy(m+0x2d,m+0x29,4); m[0x2d]=0xc7;
    for (unsigned line=0;line<lines;++line) {
        uint8_t *entry=m+0x31+line*channels;
        memset(entry,255,channels);
        if (all_entries) {
            if (line<256 || (line&1u)) {
                unsigned target=line<256 ? 256+line*2 : line-1;
                entry[0]=254; entry[1]=0; rmt_extended_word(entry+2,0x4031+target*channels);
            } else {
                entry[0]=line==766 ? 1 : 0;
                if (channels==8) entry[4]=entry[0];
            }
        } else if (line==254 || line==257) {
            entry[0]=254; entry[1]=0;
            rmt_extended_word(entry+2,0x4031+(line==254 ? 256*channels : 0));
        } else {
            entry[0]=line==255 ? 1 : 0;
            if (channels==8) entry[4]=entry[0];
        }
    }
    return size;
}
#endif
