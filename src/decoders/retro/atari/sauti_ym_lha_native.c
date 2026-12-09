/* Original bounded level-0 LHA framing, based on the published wire layout:
 * https://psx-spx.consoledev.net/dev/ps1/cdr/cdromfileformats/compression/
 * No allocation, I/O, archive-name interpretation or third-party code. */
#include "sauti_ym_lha_native.h"
#include "sauti_lh5.h"
#include <string.h>
typedef struct { size_t offset,packed,raw; uint16_t crc; int stored; } Member;
static uint16_t le16(const uint8_t *p){
    return (uint16_t)((unsigned)p[0]|((unsigned)p[1]<<8));
}
static uint32_t le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static int inspect(const uint8_t *p,size_t n,Member *m){
    if(!p||n<7||memcmp(p+2,"-lh",3)||p[6]!='-')return 0;
    if(n<24||n>(16u<<20)||p[20]!=0)return -1;
    if(memcmp(p+2,"-lh5-",5)&&memcmp(p+2,"-lh0-",5))return -1;
    if(p[19]&0x10u)return -1; /* not a directory */
    size_t off=(size_t)p[0]+2u;
    size_t ci=22u+(size_t)p[21];
    if(off>n||off<ci+2u||!p[21])return -1;
    unsigned sum=0;
    for(size_t i=2;i<off;i++)sum+=p[i];
    if((uint8_t)sum!=p[1])return -1;
    size_t packed=le32(p+7),raw=le32(p+11);
    if(!packed||!raw||raw>(32u<<20)||packed>n-off)return -1;
    size_t end=off+packed;
    /* Exactly one member. Accept physical EOF or a single end marker;
     * never silently accept concatenated members or extra trailing data. */
    if(end!=n&&(n-end!=1u||p[end]!=0))return -1;
    int stored=p[5]=='0';
    if(stored&&packed!=raw)return -1;
    *m=(Member){off,packed,raw,le16(p+ci),stored};
    return 1;
}
static int raw_ym(const uint8_t *p,size_t n){
    return n>=4&&(!memcmp(p,"YM2!",4)||!memcmp(p,"YM3!",4)||!memcmp(p,"YM3b",4)||
        (n>=12&&(!memcmp(p,"YM5!LeOnArD!",12)||!memcmp(p,"YM6!LeOnArD!",12)||
        !memcmp(p,"MIX1LeOnArD!",12)||!memcmp(p,"YMT1LeOnArD!",12)||!memcmp(p,"YMT2LeOnArD!",12))));          /* sample-based ST-Sound sub-formats (decoder: sauti_decoder_ymt.c) */
}
int sauti_ym_lha_size(const uint8_t *src,size_t src_size,size_t *raw_size){
    if(!raw_size)return -1;
    *raw_size=0;
    Member m;
    int r=inspect(src,src_size,&m);
    if(r==1)*raw_size=m.raw;
    return r;
}
int sauti_ym_lha_decode(const uint8_t *src,size_t src_size,uint8_t *dst,size_t dst_size){
    Member m;
    int r=inspect(src,src_size,&m);
    if(r!=1)return r;
    if(!dst||dst_size!=m.raw)return -1;
    if(m.stored)memcpy(dst,src+m.offset,m.raw);
    else if(!sauti_lh5_decode(src+m.offset,m.packed,dst,m.raw))return -1;
    if(sauti_lha_crc16(dst,m.raw)!=m.crc||!raw_ym(dst,m.raw))return -1;
    return 1;
}
