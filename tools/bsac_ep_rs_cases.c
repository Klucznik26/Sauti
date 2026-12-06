/* Independent Python polynomial-encoding vectors consumed by native RS. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void invalid(void){
    uint8_t word[260],before[260];memset(word,0xa5,sizeof word);memcpy(before,word,sizeof word);
    for(unsigned k=0;k<131;k++)for(size_t n=0;n<=260;n++){
        if(k<=127u&&n<=255u&&(!k||n>2u*k))continue;
        unsigned corrected=999;
        assert(sauti_aac_ep_rs_decode(word,n,k,&corrected)==-1&&corrected==999);
        assert(!memcmp(word,before,sizeof word));
    }
    unsigned corrected=999;
    assert(sauti_aac_ep_rs_decode(word,SIZE_MAX,1,&corrected)==-1&&corrected==999);
    assert(sauti_aac_ep_rs_decode(word,3,UINT_MAX,&corrected)==-1&&corrected==999);
    assert(sauti_aac_ep_rs_decode(NULL,3,1,&corrected)==-1&&corrected==999);
    assert(sauti_aac_ep_rs_decode(NULL,0,1,&corrected)==-1&&corrected==999);
    assert(sauti_aac_ep_rs_decode(NULL,1,0,&corrected)==-1&&corrected==999);
    assert(sauti_aac_ep_rs_decode(word,3,1,NULL)==-1);
    assert(!memcmp(word,before,sizeof word));
    assert(sauti_aac_ep_rs_decode(NULL,0,0,&corrected)==1&&corrected==0);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();
    uint8_t record[16],before[255],expected[255];size_t got;
    unsigned long cases=0,corrected_total=0,rejected=0;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned n=be32(record),k=be32(record+4),wanted=be32(record+8),changes=be32(record+12);
        assert(n<=255&&k<=127&&wanted<=1);
        uint8_t *word=malloc(n?n:1);assert(word);
        assert(fread(word,1,n,f)==n&&fread(expected,1,n,f)==n);memcpy(before,word,n);
        unsigned corrected=999;assert(sauti_aac_ep_rs_decode(word,n,k,&corrected)==(int)wanted);
        if(wanted){
            assert(corrected==changes&&corrected<=k&&!memcmp(word,expected,n));
            unsigned distance=0;for(unsigned i=0;i<n;i++)distance+=before[i]!=word[i];
            assert(distance==corrected);corrected_total+=corrected;
        }else{assert(corrected==999&&!memcmp(word,before,n));rejected++;}
        free(word);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP RS: %lu vectors, %lu corrected bytes, %lu atomic rejections passed\n",cases,corrected_total,rejected);
    return 0;
}
