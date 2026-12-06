/* Joint Viterbi: cross-class rate/phase scheduling and traceback. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void filled(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)assert(b[i]==0xa5);}
static void invalid(void){
    SautiAacEpSrcpcSegment seg[3]={{1,24,0},{0,0,0},{0,0,0}};
    SautiAacEpSrcpcSequenceLayout plan;memset(&plan,0xa5,sizeof plan);
    assert(!sauti_aac_ep_srcpc_sequence_layout(NULL,1,0,0,&plan));
    assert(!sauti_aac_ep_srcpc_sequence_layout(seg,SAUTI_AAC_EP_MAX_CODING_CLASSES+1u,0,0,&plan));
    assert(!sauti_aac_ep_srcpc_sequence_layout(seg,1,25,0,&plan));
    assert(!sauti_aac_ep_srcpc_sequence_layout(seg,1,0,8,&plan));
    assert(!sauti_aac_ep_srcpc_sequence_layout(seg,1,0,0,NULL));
    filled(&plan,sizeof plan);
    seg[0].rate=25;assert(!sauti_aac_ep_srcpc_sequence_layout(seg,1,0,0,&plan));seg[0].rate=24;
    seg[0].information_bits=SIZE_MAX;assert(!sauti_aac_ep_srcpc_sequence_layout(seg,1,0,0,&plan));seg[0].information_bits=1;
    seg[0].terminated=2;assert(!sauti_aac_ep_srcpc_sequence_layout(seg,1,0,0,&plan));seg[0].terminated=0;
    seg[1].information_bits=SIZE_MAX;assert(!sauti_aac_ep_srcpc_sequence_layout(seg,2,0,0,&plan));seg[1].information_bits=0;
    SautiAacEpSrcpcSegment before[3];memcpy(before,seg,sizeof seg);
    assert(!sauti_aac_ep_srcpc_sequence_layout(seg,3,0,0,(SautiAacEpSrcpcSequenceLayout *)seg));
    assert(!memcmp(seg,before,sizeof seg));filled(&plan,sizeof plan);
    SautiAacEpSrcpcSegment many[SAUTI_AAC_EP_MAX_CODING_CLASSES];memset(many,0,sizeof many);
    many[SAUTI_AAC_EP_MAX_CODING_CLASSES-1u].rate=25;
    assert(!sauti_aac_ep_srcpc_sequence_layout(many,SAUTI_AAC_EP_MAX_CODING_CLASSES,0,0,&plan));filled(&plan,sizeof plan);
    uint8_t input[8]={0},output[8],scratch[64];SautiAacEpSrcpcSequenceResult r;size_t pos;
    for(unsigned which=0;which<8;which++){
        memset(&r,0xa5,sizeof r);memset(output,0xa5,sizeof output);memset(scratch,0xa5,sizeof scratch);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_srcpc_sequence_decode(input,8,&pos,seg,1,24,0,16,output,8,scratch,64,&r);
        else if(which==1)result=sauti_aac_ep_srcpc_sequence_decode(NULL,8,&pos,seg,1,24,0,0,output,8,scratch,64,&r);
        else if(which==2)result=sauti_aac_ep_srcpc_sequence_decode(input,8,&pos,seg,1,24,0,0,input,8,scratch,64,&r);
        else if(which==3)result=sauti_aac_ep_srcpc_sequence_decode(input,8,&pos,seg,1,24,0,0,output,8,(uint8_t *)seg,sizeof seg,&r);
        else if(which==4)result=sauti_aac_ep_srcpc_sequence_decode(input,8,&pos,seg,1,24,0,0,(uint8_t *)&r,1,scratch,64,&r);
        else if(which==5)result=sauti_aac_ep_srcpc_sequence_decode(input,8,NULL,seg,1,24,0,0,output,8,scratch,64,&r);
        else if(which==6)result=sauti_aac_ep_srcpc_sequence_decode(input,8,&pos,seg,1,24,0,0,output,8,scratch,64,NULL);
        else result=sauti_aac_ep_srcpc_sequence_decode(input,8,&pos,NULL,1,24,0,0,output,8,scratch,64,&r);
        assert(result==-1&&pos==0);filled(&r,sizeof r);filled(output,sizeof output);filled(scratch,sizeof scratch);
        assert(!memcmp(seg,before,sizeof seg));
    }
    seg[0].information_bits=0;seg[0].terminated=1;pos=0;
    assert(sauti_aac_ep_srcpc_sequence_decode(NULL,0,&pos,seg,1,24,7,9,NULL,0,NULL,0,&r)==1);
    assert(pos==0&&r.block.final_state==9&&r.block.final_phase==7&&r.final_rate==24);
    assert(!r.block.coded_bits&&!r.block.distance);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[60];size_t got;
    unsigned long cases=0,ambiguous=0,truncations=0,capacities=0;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned v[15];for(unsigned i=0;i<15;i++)v[i]=be32(record+4u*i);
        assert(v[0]<=SAUTI_AAC_EP_MAX_CODING_CLASSES&&v[1]<1000000u&&v[3]<3000000u);
        SautiAacEpSrcpcSegment seg[SAUTI_AAC_EP_MAX_CODING_CLASSES];memset(seg,0,sizeof seg);
        for(unsigned i=0;i<v[0];i++){
            uint8_t row[12];assert(fread(row,1,sizeof row,f)==sizeof row);
            seg[i].information_bits=be32(row);seg[i].rate=be32(row+4);seg[i].terminated=be32(row+8);
        }
        size_t bytes=(v[7]+7u)/8u,out_bytes=(v[1]+7u)/8u;
        uint8_t *data=malloc(bytes+1),*expected=malloc(out_bytes+1),*output=malloc(out_bytes+16),*scratch=malloc(v[3]+16u);
        assert(data&&expected&&output&&scratch&&fread(data,1,bytes,f)==bytes&&fread(expected,1,out_bytes,f)==out_bytes);
        SautiAacEpSrcpcSequenceLayout p;
        assert(sauti_aac_ep_srcpc_sequence_layout(seg,v[0],v[5],v[4],&p));
        assert(p.information_bits==v[1]&&p.coded_bits==v[2]&&p.scratch_bytes==v[3]);
        assert(p.final_rate==v[13]&&p.final_phase==v[12]);
        memset(output,0xa5,out_bytes+16);memset(scratch,0xa5,v[3]+16u);
        SautiAacEpSrcpcSequenceResult r;size_t pos;
        if(v[14])for(size_t limit=v[8];limit<v[8]+v[2];limit++){
            pos=v[8];memset(&r,0xa5,sizeof r);
            assert(sauti_aac_ep_srcpc_sequence_decode(data,limit,&pos,seg,v[0],v[5],v[4],v[6],output,out_bytes,scratch,v[3],&r)==-1);
            assert(pos==v[8]);filled(&r,sizeof r);filled(output,out_bytes+16);truncations++;
        }
        for(unsigned which=0;which<2;which++)if(which?v[3]!=0:out_bytes!=0){
            pos=v[8];memset(&r,0xa5,sizeof r);
            assert(sauti_aac_ep_srcpc_sequence_decode(data,v[7],&pos,seg,v[0],v[5],v[4],v[6],output,out_bytes-(which==0),scratch,v[3]-(which==1),&r)==-1);
            assert(pos==v[8]);filled(&r,sizeof r);filled(output,out_bytes+16);capacities++;
        }
        pos=v[8];memset(&r,0xa5,sizeof r);
        assert(sauti_aac_ep_srcpc_sequence_decode(data,v[7],&pos,seg,v[0],v[5],v[4],v[6],output,out_bytes,v[3]?scratch:NULL,v[3],&r)==(int)v[9]);
        if(v[9]){
            assert(pos==v[8]+v[2]&&r.block.end_bit==pos&&r.block.coded_bits==v[2]&&r.block.distance==v[10]);
            assert(r.block.final_state==v[11]&&r.block.final_phase==v[12]&&r.final_rate==v[13]);
            assert(!memcmp(output,expected,out_bytes));
        }else{assert(pos==v[8]);filled(&r,sizeof r);filled(output,out_bytes+16);ambiguous++;}
        filled(output+out_bytes,16);filled(scratch+v[3],16);
        free(scratch);free(output);free(expected);free(data);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP SRCPC sequence: %lu vectors, %lu ambiguous minima, %lu atomic truncations, %lu capacity rejections passed\n",cases,ambiguous,truncations,capacities);
    return 0;
}
