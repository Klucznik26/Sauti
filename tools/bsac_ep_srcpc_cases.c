/* Independent SRC equations / exhaustive nearest-codeword oracle vectors. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void filled(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)assert(b[i]==0xa5);}
static void invalid(void){
    size_t coded=777,work=888;
    assert(!sauti_aac_ep_srcpc_layout(1,25,0,0,&coded,&work)&&coded==777&&work==888);
    assert(!sauti_aac_ep_srcpc_layout(1,0,8,0,&coded,&work)&&coded==777&&work==888);
    assert(!sauti_aac_ep_srcpc_layout(1,0,0,2,&coded,&work)&&coded==777&&work==888);
    assert(!sauti_aac_ep_srcpc_layout(1,UINT_MAX,0,0,&coded,&work));
    assert(!sauti_aac_ep_srcpc_layout(SIZE_MAX,0,0,1,&coded,&work));
    assert(!sauti_aac_ep_srcpc_layout(SIZE_MAX,24,0,0,&coded,&work));
    assert(!sauti_aac_ep_srcpc_layout(1,0,0,0,NULL,&work));
    assert(!sauti_aac_ep_srcpc_layout(1,0,0,0,&coded,NULL));
    assert(!sauti_aac_ep_srcpc_layout(1,0,0,0,&coded,&coded)&&coded==777);
    size_t limit=SIZE_MAX/4u;
    assert(sauti_aac_ep_srcpc_layout(limit,24,7,0,&coded,&work));
    assert(coded==4u*limit&&work==2u*limit+limit/8u+(limit%8u!=0u));
    coded=777;work=888;
    assert(!sauti_aac_ep_srcpc_layout(limit+1u,24,0,0,&coded,&work)&&coded==777&&work==888);
    if(SIZE_MAX%17u==0u){
        assert(!sauti_aac_ep_srcpc_layout(8u*(SIZE_MAX/17u),9,0,0,&coded,&work)&&coded==777&&work==888);
    }
    uint8_t data[8]={0},output[8],scratch[64];SautiAacEpSrcpcResult r;size_t pos;
    for(unsigned which=0;which<12;which++){
        memset(&r,0xa5,sizeof r);memset(output,0xa5,sizeof output);memset(scratch,0xa5,sizeof scratch);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,16,0,output,8,scratch,64,&r);
        else if(which==1)result=sauti_aac_ep_srcpc_decode(NULL,8,&pos,1,0,0,0,0,output,8,scratch,64,&r);
        else if(which==2)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,data,8,scratch,64,&r);
        else if(which==3)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,output,8,data,8,&r);
        else if(which==4)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,scratch,8,scratch,64,&r);
        else if(which==5)result=sauti_aac_ep_srcpc_decode(data,8,NULL,1,0,0,0,0,output,8,scratch,64,&r);
        else if(which==6)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,output,8,scratch,64,NULL);
        else if(which==7)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,NULL,8,scratch,64,&r);
        else if(which==8)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,output,8,NULL,64,&r);
        else if(which==9)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,(uint8_t *)&r,1,scratch,64,&r);
        else if(which==10)result=sauti_aac_ep_srcpc_decode(data,8,&pos,1,0,0,0,0,output,8,(uint8_t *)&r,sizeof r,&r);
        else result=sauti_aac_ep_srcpc_decode(data,8,&pos,SIZE_MAX,24,0,0,1,output,8,scratch,64,&r);
        assert(result==-1&&pos==0);filled(&r,sizeof r);filled(output,sizeof output);filled(scratch,sizeof scratch);
        for(unsigned i=0;i<8;i++)assert(data[i]==0);
    }
    pos=0;assert(sauti_aac_ep_srcpc_decode(NULL,0,&pos,0,0,7,9,0,NULL,0,NULL,0,&r)==1);
    assert(pos==0&&r.final_state==9&&r.final_phase==7&&!r.distance&&!r.coded_bits);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[56];size_t got;
    unsigned long cases=0,ambiguous=0,truncations=0,capacities=0;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned v[14];for(unsigned i=0;i<14;i++)v[i]=be32(record+4u*i);
        size_t bytes=(v[2]+7u)/8u,out_bytes=(v[0]+7u)/8u;
        assert(bytes<1000000u&&out_bytes<1000000u&&v[11]<3000000u);
        uint8_t *data=malloc(bytes+1u),*expected=malloc(out_bytes+1u),*output=malloc(out_bytes+16u),*scratch=malloc(v[11]+16u);
        assert(data&&expected&&output&&scratch&&fread(data,1,bytes,f)==bytes&&fread(expected,1,out_bytes,f)==out_bytes);
        size_t coded=777,needed=888;assert(sauti_aac_ep_srcpc_layout(v[0],v[3],v[4],v[6],&coded,&needed));
        assert(coded==v[12]&&needed==v[11]);
        memset(output,0xa5,out_bytes+16u);memset(scratch,0xa5,needed+16u);
        SautiAacEpSrcpcResult r;size_t pos;
        if(v[13])for(size_t limit=v[1];limit<v[1]+coded;limit++){
            pos=v[1];memset(&r,0xa5,sizeof r);
            assert(sauti_aac_ep_srcpc_decode(data,limit,&pos,v[0],v[3],v[4],v[5],v[6],output,out_bytes,scratch,needed,&r)==-1);
            assert(pos==v[1]);filled(&r,sizeof r);filled(output,out_bytes+16u);truncations++;
        }
        for(unsigned which=0;which<2;which++)if(which?needed!=0:out_bytes!=0){
            pos=v[1];memset(&r,0xa5,sizeof r);
            assert(sauti_aac_ep_srcpc_decode(data,v[2],&pos,v[0],v[3],v[4],v[5],v[6],output,out_bytes-(which==0),scratch,needed-(which==1),&r)==-1);
            assert(pos==v[1]);filled(&r,sizeof r);filled(output,out_bytes+16u);capacities++;
        }
        pos=v[1];memset(&r,0xa5,sizeof r);
        assert(sauti_aac_ep_srcpc_decode(data,v[2],&pos,v[0],v[3],v[4],v[5],v[6],output,out_bytes,needed?scratch:NULL,needed,&r)==(int)v[7]);
        if(v[7]){
            assert(pos==v[1]+coded&&r.end_bit==pos&&r.coded_bits==coded&&r.distance==v[8]);
            assert(r.final_state==v[9]&&r.final_phase==v[10]&&!memcmp(output,expected,out_bytes));
        }else{assert(pos==v[1]);filled(&r,sizeof r);filled(output,out_bytes+16u);ambiguous++;}
        filled(output+out_bytes,16);filled(scratch+needed,16);
        free(scratch);free(output);free(expected);free(data);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP SRCPC: %lu vectors, %lu ambiguous minima, %lu atomic truncations, %lu capacity rejections passed\n",cases,ambiguous,truncations,capacities);
    return 0;
}
