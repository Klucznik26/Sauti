#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void reject(SautiAacBsacEsc *c,size_t count,size_t capacity){
    uint8_t out[2047],saved[2047];size_t length=19;
    memset(out,0x55,sizeof out);memcpy(saved,out,sizeof out);
    assert(!sauti_aac_bsac_esc_join(c,count,out,capacity,&length));
    assert(length==19&&!memcmp(out,saved,sizeof out));
}
int main(void){
    uint8_t au[2047],store[6][2047],out[2047];SautiAacBsacEsc cls[6];uint32_t rng=7;
    for(unsigned trial=0;trial<6000;trial++){
        size_t bytes=8u+trial%2040u,count=1u+trial%6u,pos=0,length=0;
        for(size_t b=0;b<bytes;b++){rng=rng*1664525u+1013904223u;au[b]=(uint8_t)(rng>>24);}
        au[0]=(uint8_t)(bytes>>3);au[1]=(uint8_t)((au[1]&31u)|((bytes&7u)<<5));
        for(size_t c=0;c<count;c++){
            size_t remain=bytes*8u-pos,n;
            rng=rng*1664525u+1013904223u;n=c==count-1?remain:rng%(remain+1u);
            memset(store[c],0xff,sizeof store[c]);
            for(size_t b=0;b<n;b++){
                uint8_t mask=(uint8_t)(1u<<(7u-b%8u));unsigned bit=(au[(pos+b)/8u]>>(7u-(pos+b)%8u))&1u;
                store[c][b/8u]=(uint8_t)((store[c][b/8u]&~mask)|(bit?mask:0));
            }
            cls[c].data=n?store[c]:NULL;cls[c].bytes=(n+7u)/8u;cls[c].bits=n;pos+=n;
        }
        assert(sauti_aac_bsac_esc_join(cls,count,out,sizeof out,&length)&&length==bytes&&!memcmp(out,au,bytes));
        reject(cls,count,bytes-1);
        assert(sauti_aac_bsac_esc_join(cls,count,store[0],sizeof store[0],&length)&&!memcmp(store[0],au,bytes));
    }
    memset(au,0,sizeof au);au[0]=8;cls[0]=(SautiAacBsacEsc){au,64,512};
    reject(cls,0,2047);reject(cls,7,2047);reject(NULL,1,2047);
    cls[0].data=NULL;reject(cls,1,2047);cls[0].data=au;
    cls[0].bytes=63;reject(cls,1,2047);cls[0].bytes=64;
    cls[0].bits=511;reject(cls,1,2047);cls[0].bits=513;reject(cls,1,2047);
    cls[0].bits=SIZE_MAX;reject(cls,1,2047);cls[0].bits=2047u*8u+1u;reject(cls,1,2047);
    cls[0].bits=512;au[0]=0;reject(cls,1,2047);
    cls[0].bits=0;cls[0].data=NULL;reject(cls,1,2047);
    puts("BSAC ESC: 6000 bit partitions, aliasing, bounds and atomic failures passed");return 0;
}
