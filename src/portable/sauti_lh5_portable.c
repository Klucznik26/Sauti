/* Original portable equivalent of LH5 NASM hot paths. */
#include "sauti_lh5.h"
typedef struct { const uint8_t *src; size_t size,pos; } Bits;
typedef struct {
    uint32_t count[17],first[17],base[17];
    uint16_t symbols[510];
    int32_t fixed;
} Tree;

int sauti_lh5_bits_asm(Bits *b,unsigned n){
    if(n>16)return -1;
    unsigned v=0;size_t p=b->pos;
    while(n--){
        if(p/8>=b->size)return -1;
        v=(v<<1)|((b->src[p/8]>>(7-(p%8)))&1u);++p;
    }
    b->pos=p;return (int)v;
}
int sauti_lh5_symbol_asm(Bits *b,const Tree *t){
    if(t->fixed>=0)return t->fixed;
    uint32_t code=0;
    for(unsigned l=1;l<=16;l++){
        int bit=sauti_lh5_bits_asm(b,1);if(bit<0)return -1;
        code=(code<<1)|(unsigned)bit;
        uint32_t k=code-t->first[l];
        if(k<t->count[l])return t->symbols[t->base[l]+k];
    }
    return -1;
}
void sauti_lh5_match_asm(uint8_t *dst,size_t pos,unsigned d,unsigned n){
    while(n--){dst[pos]=pos<d?32:dst[pos-d];++pos;}
}
uint16_t sauti_lha_crc16(const uint8_t *p,size_t n){
    uint16_t crc=0;
    while(n--){crc^=*p++;for(unsigned i=0;i<8;i++)crc=(uint16_t)((crc>>1)^((crc&1u)?0xa001u:0));}
    return crc;
}
