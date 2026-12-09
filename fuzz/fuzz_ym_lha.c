/* Bounded native LH5/LHA fuzz target. No reference library or I/O. */
#include "sauti_lh5.h"
#include "sauti_ym_lha_native.h"
#include "sauti_ym_archive.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define LIMIT 65536u
#define GUARD 16u
static void check(int ok){if(!ok)abort();}
static uint8_t *guarded(size_t n){
    uint8_t *p=malloc(n+2u*GUARD);
    if(p)memset(p,0xa5,n+2u*GUARD);
    return p;
}
static void guards(const uint8_t *p,size_t n){
    for(size_t i=0;i<GUARD;i++)check(p[i]==0xa5&&p[n+GUARD+i]==0xa5);
}
static void raw(const uint8_t *p,size_t n,size_t out_n){
    uint8_t *a=guarded(out_n),*b=guarded(out_n);
    if(!a||!b){free(a);free(b);return;}
    memset(b+GUARD,0x5a,out_n);
    int x=sauti_lh5_decode(p,n,a+GUARD,out_n);
    int y=sauti_lh5_decode(p,n,b+GUARD,out_n);
    check(x==y);guards(a,out_n);guards(b,out_n);
    if(x)check(!memcmp(a+GUARD,b+GUARD,out_n));
    free(a);free(b);
}
static void archive(const uint8_t *p,size_t n){
    size_t out_n=99;
    int r=sauti_ym_lha_size(p,n,&out_n);
    check(r>=-1&&r<=1);
    if(r!=1)check(!out_n);
    if(r==1&&out_n>LIMIT)return;
    uint8_t *a=guarded(out_n);
    if(!a)return;
    int x=sauti_ym_lha_decode(p,n,a+GUARD,out_n);
    guards(a,out_n);
    if(r!=1)check(x==r);
    uint8_t *b=NULL;size_t len=0;
    int y=sauti_ym_unpack_lha(p,n,&b,&len);
    check(x==y);
    if(y==1){
        check(r==1&&b&&len==out_n&&!memcmp(a+GUARD,b,len));
    }else check(!b&&!len);
    free(b);free(a);
}
int LLVMFuzzerTestOneInput(const uint8_t *data,size_t size){
    if(size<3||size>16384u)return 0;
    unsigned mode=data[0]%3u;
    if(!mode){
        size_t out_n=1u+((size_t)data[1]|((size_t)data[2]<<8));
        raw(data+3,size-3,out_n);
    }else if(mode==1){
        archive(data+1,size-1);
    }else{
        /* Repair only the header checksum so mutations reach the compressed
         * payload. Mode 1 still exercises unmodified malformed headers. */
        size_t n=size-1;
        uint8_t *p=malloc(n);
        if(!p)return 0;
        memcpy(p,data+1,n);
        size_t end=(size_t)p[0]+2u;
        if(end<=n){
            unsigned sum=0;
            for(size_t i=2;i<end;i++)sum+=p[i];
            p[1]=(uint8_t)sum;
        }
        archive(p,n);free(p);
    }
    return 0;
}
