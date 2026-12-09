#include "sauti_ym_lha_native.h"
#include "sauti_lh5.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {uint8_t p[128];size_t bit;} Writer;
static void put(Writer *w,unsigned v,unsigned n){
    assert(w->bit+n<=sizeof(w->p)*8);
    while(n--){w->p[w->bit/8]|=(uint8_t)(((v>>n)&1u)<<(7-w->bit%8));w->bit++;}
}
static void block(Writer *w,unsigned n,unsigned literal){
    put(w,n,16);put(w,0,5);put(w,0,5);put(w,0,9);put(w,literal,9);put(w,0,4);put(w,0,4);
}
static void le32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void checksum(uint8_t *p){
    unsigned sum=0;for(size_t i=2;i<(size_t)p[0]+2u;i++)sum+=p[i];p[1]=(uint8_t)sum;
}
static size_t archive(uint8_t *p,const uint8_t *raw,size_t raw_n,int stored){
    Writer w={0};
    for(size_t i=0;i<raw_n;i++)block(&w,1,raw[i]);
    size_t packed=stored?raw_n:(w.bit+7)/8;
    memset(p,0,256);
    /* filename x.ym, CRC present, no extension. */
    p[0]=26;memcpy(p+2,stored?"-lh0-":"-lh5-",5);le32(p+7,(uint32_t)packed);le32(p+11,(uint32_t)raw_n);
    p[19]=0x20;p[21]=4;memcpy(p+22,"x.ym",4);
    uint16_t crc=sauti_lha_crc16(raw,raw_n);p[26]=(uint8_t)crc;p[27]=(uint8_t)(crc>>8);
    memcpy(p+28,stored?raw:w.p,packed);checksum(p);
    return 28+packed+1;
}
int main(void){
    uint8_t raw[18]={0},p[256],mut[256],out[20];
    size_t size=0;
    memcpy(raw,"YM3b",4); /* signature only; actual YM parser is a separate stage */
    for(int stored=0;stored<=1;stored++){
        size_t n=archive(p,raw,sizeof raw,stored);
        assert(sauti_ym_lha_size(p,n,&size)==1&&size==sizeof raw);
        memset(out,0xcc,sizeof out);
        assert(sauti_ym_lha_decode(p,n,out+1,sizeof raw)==1);
        assert(!memcmp(out+1,raw,sizeof raw)&&out[0]==0xcc&&out[19]==0xcc);
        assert(sauti_ym_lha_decode(p,n-1,out+1,sizeof raw)==1); /* EOF, no end marker */
        assert(sauti_ym_lha_decode(p,n,out,sizeof raw-1)==-1);
        for(size_t i=0;i<n-1;i++)assert(sauti_ym_lha_decode(p,i,out,sizeof raw)!=1);
        memcpy(mut,p,n);mut[1]^=1;assert(sauti_ym_lha_size(mut,n,&size)==-1&&size==0);
        memcpy(mut,p,n);mut[21]=255;checksum(mut);assert(sauti_ym_lha_size(mut,n,&size)==-1);
        memcpy(mut,p,n);mut[26]^=1;checksum(mut);assert(sauti_ym_lha_decode(mut,n,out,sizeof raw)==-1);
        memcpy(mut,p,n);mut[20]=1;checksum(mut);assert(sauti_ym_lha_size(mut,n,&size)==-1);
        memcpy(mut,p,n);mut[19]=0x10;checksum(mut);assert(sauti_ym_lha_size(mut,n,&size)==-1);
        memcpy(mut,p,n);le32(mut+11,0xffffffffu);checksum(mut);assert(sauti_ym_lha_size(mut,n,&size)==-1);
        memcpy(mut,p,n);le32(mut+7,0xffffffffu);checksum(mut);assert(sauti_ym_lha_size(mut,n,&size)==-1);
        memcpy(mut,p,n);mut[n-1]=1;assert(sauti_ym_lha_size(mut,n,&size)==-1);
        memcpy(mut,p,n);mut[n]=0;assert(sauti_ym_lha_size(mut,n+1,&size)==-1);
        raw[0]='X';n=archive(p,raw,sizeof raw,stored);assert(sauti_ym_lha_decode(p,n,out,sizeof raw)==-1);raw[0]='Y';
    }
    assert(sauti_ym_lha_size(raw,sizeof raw,&size)==0&&size==0);
    puts("PASS: native LHA level 0, LH0/LH5, header checksum, CRC, bounds, trailer and YM signature");
    return 0;
}
