/* Sauti original raw LH5 block parser.
 * Wire format facts: https://docs.rs/oxiarc-lzhuf/latest/oxiarc_lzhuf/encode/index.html
 * and LHA method description: https://github.com/jca02266/lha/blob/master/header.doc.md
 * No implementation source imported. Hot paths in NASM; C fallback for ARM
 * and sanitizer instrumentation. No allocation, I/O, global mutable state. */
#include "sauti_lh5.h"
#include <string.h>
typedef struct { const uint8_t *src; size_t size,pos; } Bits;
typedef struct {
    uint32_t count[17],first[17],base[17];
    uint16_t symbols[510];
    int32_t fixed;
} Tree;

#ifndef SAUTI_LH5_PORTABLE
_Static_assert(sizeof(void *)==8 && sizeof(size_t)==8,"LH5 NASM requires x86-64 ABI");
_Static_assert(offsetof(Bits,pos)==16 && offsetof(Bits,size)==8,"Bits ABI");
_Static_assert(offsetof(Tree,first)==68 && offsetof(Tree,base)==136 &&
               offsetof(Tree,symbols)==204 && offsetof(Tree,fixed)==1224,"Tree ABI");
extern int sauti_lh5_bits_asm(Bits *,unsigned);
extern int sauti_lh5_symbol_asm(Bits *,const Tree *);
extern void sauti_lh5_match_asm(uint8_t *,size_t,unsigned,unsigned);
#else
static int sauti_lh5_bits_asm(Bits *b,unsigned n){
    if(n>16)return -1;
    unsigned v=0;size_t p=b->pos;
    while(n--){
        if(p/8>=b->size)return -1;
        v=(v<<1)|((b->src[p/8]>>(7-(p%8)))&1u);++p;
    }
    b->pos=p;return (int)v;
}
static int sauti_lh5_symbol_asm(Bits *b,const Tree *t){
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
static void sauti_lh5_match_asm(uint8_t *dst,size_t pos,unsigned d,unsigned n){
    while(n--){dst[pos]=pos<d?32:dst[pos-d];++pos;}
}
uint16_t sauti_lha_crc16(const uint8_t *p,size_t n){
    uint16_t crc=0;
    while(n--){crc^=*p++;for(unsigned i=0;i<8;i++)crc=(uint16_t)((crc>>1)^((crc&1u)?0xa001u:0));}
    return crc;
}
#endif
#define bits sauti_lh5_bits_asm
#define symbol sauti_lh5_symbol_asm
/* Canonical codes, indexed by length; require a complete prefix tree.
 * Degenerate one-symbol tables are separately encoded in LH5. */
static int make_tree(Tree *t,const uint8_t *lens,unsigned n){
    memset(t,0,sizeof *t);t->fixed=-1;
    for(unsigned i=0;i<n;i++){
        unsigned l=lens[i];if(l>16)return 0;
        if(l)t->count[l]++;
    }
    uint32_t code=0,used=0;
    for(unsigned l=1;l<=16;l++){
        code=(code+t->count[l-1])<<1;
        if(code+t->count[l]>(1u<<l))return 0;
        t->first[l]=code;t->base[l]=used;
        for(unsigned i=0;i<n;i++)if(lens[i]==l)t->symbols[used++]=(uint16_t)i;
    }
    return code+t->count[16]==65536u;
}
static int fixed_tree(Tree *t,Bits *b,unsigned width,unsigned alphabet){
    int v=bits(b,width);if(v<0||(unsigned)v>=alphabet)return 0;
    memset(t,0,sizeof *t);t->fixed=v;return 1;
}
static int length(Bits *b){
    int n=bits(b,3);if(n<0)return -1;
    if(n==7)for(;;){
        int bit=bits(b,1);if(bit<0)return -1;
        if(!bit)break;
        if(++n>16)return -1;
    }
    return n;
}
/* Precode (19 symbols) or distance alphabet (14 symbols). */
static int direct_tree(Tree *t,Bits *b,unsigned width,unsigned alphabet,int precode){
    uint8_t lens[19]={0};
    int n=bits(b,width);if(n<0||(unsigned)n>alphabet)return 0;
    if(!n)return fixed_tree(t,b,width,alphabet);
    unsigned i=0;
    while(i<(unsigned)n){
        int l=length(b);if(l<0)return 0;
        lens[i++]=(uint8_t)l;
        if(precode&&i==3){
            int skip=bits(b,2);
            if(skip<0||i+(unsigned)skip>(unsigned)n)return 0;
            i+=(unsigned)skip;
        }
    }
    return make_tree(t,lens,alphabet);
}
static int code_tree(Tree *t,Bits *b,const Tree *pre){
    uint8_t lens[510]={0};
    int n=bits(b,9);if(n<0||n>510)return 0;
    if(!n)return fixed_tree(t,b,9,510);
    unsigned i=0;
    while(i<(unsigned)n){
        int v=symbol(b,pre);if(v<0||v>=19)return 0;
        if(v>=3){lens[i++]=(uint8_t)(v-2);continue;}
        unsigned skip=1;
        if(v){int x=bits(b,v==1?4:9);if(x<0)return 0;skip=(unsigned)x+(v==1?3u:20u);}
        if(skip>(unsigned)n-i)return 0;
        i+=skip;
    }
    return make_tree(t,lens,510);
}
int sauti_lh5_decode(const uint8_t *src,size_t src_size,uint8_t *dst,size_t dst_size){
    if(!src||!dst||!src_size||!dst_size||src_size>(16u<<20)||dst_size>(32u<<20))return 0;
    Bits b={src,src_size,0};Tree pre,code,dist;
    size_t pos=0;unsigned commands=0;
    while(pos<dst_size){
        if(!commands){
            int n=bits(&b,16);
            /* Zero count has incompatible historical interpretations.
             * Reject it explicitly in the initial YM scope. */
            if(n<=0)return 0;
            commands=(unsigned)n;
            if(!direct_tree(&pre,&b,5,19,1)||!code_tree(&code,&b,&pre)||
               !direct_tree(&dist,&b,4,14,0))return 0;
        }
        --commands;
        int v=symbol(&b,&code);if(v<0||v>=510)return 0;
        if(v<256){dst[pos++]=(uint8_t)v;continue;}
        unsigned len=(unsigned)v-253u;
        int p=symbol(&b,&dist);if(p<0||p>=14||len>dst_size-pos)return 0;
        unsigned distance=1;
        if(p){int low=bits(&b,(unsigned)p-1);if(low<0)return 0;distance+=(1u<<((unsigned)p-1))+(unsigned)low;}
        sauti_lh5_match_asm(dst,pos,distance,len);pos+=len;
    }
    /* Full last command block required. Trailing byte padding belongs
     * to the container; CRC and compressed-member length checked there. */
    return commands==0;
}
