/* Original LH5 fixtures, encoded independently from the decoder. */
#include "sauti_lh5.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint8_t data[512];size_t pos;} Writer;
static void put(Writer *w,unsigned v,unsigned n){
    assert(n<=16 && w->pos+n<=sizeof(w->data)*8);
    while(n--){w->data[w->pos/8]|=(uint8_t)(((v>>n)&1u)<<(7-w->pos%8));w->pos++;}
}
static size_t size(const Writer *w){return (w->pos+7)/8;}
static void fixed(Writer *w,unsigned count,unsigned code,unsigned distance_class){
    put(w,count,16);
    put(w,0,5);put(w,0,5);
    put(w,0,9);put(w,code,9);
    put(w,0,4);put(w,distance_class,4);
}
static void check(const Writer *w,const uint8_t *want,size_t n){
    uint8_t out[1026];
    assert(n<=1024);
    memset(out,0xcc,sizeof out);
    assert(sauti_lh5_decode(w->data,size(w),out+1,n));
    assert(!memcmp(out+1,want,n));
    assert(out[0]==0xcc && out[n+1]==0xcc);
}
int main(void){
    Writer w={0};
    uint8_t expected[1024],out[1024];
    assert(sauti_lha_crc16((const uint8_t *)"123456789",9)==0xbb3d);
    assert(sauti_lha_crc16(NULL,0)==0);
    fixed(&w,3,'A',0);check(&w,(const uint8_t *)"AAA",3);
    for(size_t n=0;n<size(&w);n++)assert(!sauti_lh5_decode(w.data,n,out,3));
    assert(!sauti_lh5_decode(w.data,size(&w),out,2));
    assert(!sauti_lh5_decode(w.data,size(&w),out,4));
    /* Separate blocks and overlapping copy: length=256, distance=1. */
    memset(&w,0,sizeof w);
    fixed(&w,1,'X',0);fixed(&w,1,509,0);
    memset(expected,'X',257);check(&w,expected,257);
    /* Distance 8192, maximum length and initial space dictionary. */
    memset(&w,0,sizeof w);
    fixed(&w,1,509,13);put(&w,4095,12);
    memset(expected,32,256);check(&w,expected,256);
    /* Nondegenerate precode and literal tree. Precode symbols 2 and 3:
     * code 0 -> zero run 20+45; code 1 -> length one. C symbols A/B. */
    memset(&w,0,sizeof w);
    put(&w,6,16);put(&w,4,5);
    put(&w,0,3);put(&w,0,3);put(&w,1,3);put(&w,0,2);put(&w,1,3);
    put(&w,67,9);put(&w,0,1);put(&w,45,9);put(&w,1,1);put(&w,1,1);
    put(&w,0,4);put(&w,0,4);put(&w,0x15,6);
    check(&w,(const uint8_t *)"ABABAB",6);
    for(size_t n=0;n<size(&w);n++)assert(!sauti_lh5_decode(w.data,n,out,6));
    /* Position tree with two codes and a repeated two-byte sequence. */
    memset(&w,0,sizeof w);
    fixed(&w,1,'A',0);fixed(&w,1,'B',0);
    put(&w,2,16);put(&w,0,5);put(&w,0,5);
    put(&w,0,9);put(&w,256,9); /* 3 bytes per command */
    put(&w,2,4);put(&w,1,3);put(&w,1,3);
    put(&w,1,1);put(&w,0,1);
    check(&w,(const uint8_t *)"ABABAAAA",8);
    /* Out-of-range fixed symbol, incomplete precode, and zero block. */
    memset(&w,0,sizeof w);fixed(&w,1,511,0);
    assert(!sauti_lh5_decode(w.data,size(&w),out,1));
    memset(&w,0,sizeof w);fixed(&w,1,'A',14);
    assert(!sauti_lh5_decode(w.data,size(&w),out,1));
    memset(&w,0,sizeof w);put(&w,1,16);put(&w,1,5);put(&w,1,3);
    assert(!sauti_lh5_decode(w.data,size(&w),out,1));
    memset(&w,0,sizeof w);fixed(&w,0,'A',0);
    assert(!sauti_lh5_decode(w.data,size(&w),out,1));
    assert(!sauti_lh5_decode(NULL,1,out,1));
    assert(!sauti_lh5_decode(w.data,size(&w),NULL,1));
    puts("PASS: LH5 raw blocks, canonical trees, overlapping matches, bounds and CRC16");
    return 0;
}
