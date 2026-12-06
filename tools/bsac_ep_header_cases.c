/* Batch consumer of independent Python GF(2) header-code vectors. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void invalid(void){
    unsigned n=777,t=888,corrected=999;uint32_t information=123456;
    for(unsigned b=0;b<256;b++){
        int ok=sauti_aac_ep_header_code(b,&n,&t);
        if(b>=3&&b<=16){
            assert(ok&&n<=31&&t>=1&&t<=3);
            assert(sauti_aac_ep_header_decode(b,UINT32_C(1)<<n,&information,&corrected)==-1);
        }else{
            n=777;t=888;assert(!ok);
            assert(!sauti_aac_ep_header_code(b,&n,&t)&&n==777&&t==888);
            assert(sauti_aac_ep_header_decode(b,0,&information,&corrected)==-1);
        }
        assert(information==123456&&corrected==999);
    }
    assert(!sauti_aac_ep_header_code(3,NULL,&t));
    assert(!sauti_aac_ep_header_code(3,&n,NULL));
    n=777;assert(!sauti_aac_ep_header_code(3,&n,&n)&&n==777);
    assert(sauti_aac_ep_header_decode(3,0,NULL,&corrected)==-1);
    assert(sauti_aac_ep_header_decode(3,0,&information,NULL)==-1);
    assert(!sauti_aac_ep_header_code(~0u,&n,&t));
    assert(sauti_aac_ep_header_decode(~0u,0,&information,&corrected)==-1);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();
    unsigned long count=0,rejected=0;uint8_t row[24];size_t got;
    while((got=fread(row,1,sizeof row,f))!=0){
        assert(got==sizeof row);unsigned b=be32(row),expected_n=be32(row+4);
        uint32_t word=be32(row+8),expected=be32(row+16),information=123456;
        unsigned wanted=be32(row+12),weight=be32(row+20),n,t,corrected=999;
        assert(sauti_aac_ep_header_code(b,&n,&t)&&n==expected_n);
        assert(sauti_aac_ep_header_decode(b,word,&information,&corrected)==(int)wanted);
        if(wanted)assert(information==expected&&corrected==weight&&corrected<=t);
        else {assert(information==123456&&corrected==999);rejected++;}
        count++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP header: %lu vectors, %lu atomic uncorrectable rejections passed\n",count,rejected);
    return 0;
}
