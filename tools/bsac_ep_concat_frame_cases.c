/* Mixed EP frame query/decode, canonical class output and atomic failures. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void filled(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)assert(b[i]==0xa5);}
static unsigned long cases,truncations,capacities,rejections;
static void invalid(void){
    SautiAacEpConfig c;SautiAacEpClass cl;SautiAacEpSet set={0,1,0};
    memset(&c,0,sizeof c);memset(&cl,0,sizeof cl);c.set_count=1;c.class_count=1;c.concatenated_frames=1;
    cl.fec_type=0;cl.length=8;cl.rate=0;
    uint8_t input[3]={1,8,6},output[8],scratch[64];SautiAacEpFrame r;size_t pos;
    for(unsigned which=0;which<8;which++){
        memset(output,0xa5,sizeof output);memset(scratch,0xa5,sizeof scratch);memset(&r,0xa5,sizeof r);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,input,1,scratch,64);
        else if(which==1)result=sauti_aac_ep_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,output,1,input,20);
        else if(which==2)result=sauti_aac_ep_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,scratch,1,scratch,64);
        else if(which==3)result=sauti_aac_ep_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,output,1,(uint8_t *)&c,20);
        else if(which==4)result=sauti_aac_ep_frame_decode(input,8,NULL,8,&c,&set,1,&cl,1,&r,output,1,scratch,64);
        else if(which==5)result=sauti_aac_ep_frame_decode(input,8,&pos,8,NULL,&set,1,&cl,1,&r,output,1,scratch,64);
        else if(which==6)result=sauti_aac_ep_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,NULL,output,1,scratch,64);
        else result=sauti_aac_ep_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,output,1,NULL,20);
        assert(result==-1&&pos==0);filled(output,sizeof output);filled(scratch,sizeof scratch);filled(&r,sizeof r);
        assert(input[0]==1&&input[1]==8&&input[2]==6&&c.set_count==1&&c.concatenated_frames==1);
    }
    pos=0;assert(sauti_aac_ep_frame_decode(input,8,&pos,SIZE_MAX,&c,&set,1,&cl,1,&r,NULL,0,NULL,0)==0&&pos==0);
}
static void concat_invalid(void){
    SautiAacEpConfig c;SautiAacEpSet set={0,1,0};SautiAacEpClass cl;
    memset(&c,0,sizeof c);memset(&cl,0,sizeof cl);c.set_count=1;c.class_count=1;c.concatenated_frames=2;cl.length=4;
    uint8_t input[32]={0xa7},out[8],work[64];SautiAacEpConcatFrame r;size_t pos;
    for(unsigned mode=0;mode<3;mode++){
      c.interleave=mode;
      for(unsigned which=0;which<8;which++){
        memset(&r,0xa5,sizeof r);memset(out,0xa5,sizeof out);memset(work,0xa5,sizeof work);pos=0;int status;
        if(which==0)status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,input,2,work,64);
        else if(which==1)status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,out,2,input,32);
        else if(which==2)status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,work,2,work,64);
        else if(which==3)status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,out,2,(uint8_t *)&c,32);
        else if(which==4)status=sauti_aac_ep_concat_frame_decode(input,8,NULL,8,&c,&set,1,&cl,1,&r,out,2,work,64);
        else if(which==5)status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,NULL,out,2,work,64);
        else if(which==6)status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,out,2,NULL,3);
        else status=sauti_aac_ep_concat_frame_decode(input,8,&pos,8,NULL,&set,1,&cl,1,&r,out,2,work,64);
        assert(status==-1&&pos==0);filled(&r,sizeof r);filled(out,sizeof out);filled(work,sizeof work);assert(input[0]==0xa7&&c.concatenated_frames==2);
    }
    }
    size_t needed=0xa5a5;
    assert(!sauti_aac_ep_concat_frame_layout(7,1,&needed)&&needed==0xa5a5);
    assert(!sauti_aac_ep_concat_frame_layout(8,3,&needed)&&needed==0xa5a5);
    assert(sauti_aac_ep_concat_frame_layout(SIZE_MAX-SIZE_MAX%8,2,&needed)&&needed==3*(SIZE_MAX/8));
    c.interleave=1;pos=0;
    assert(sauti_aac_ep_concat_frame_decode(input,8,&pos,8,&c,&set,1,&cl,1,&r,NULL,0,NULL,0)==-1&&pos==0);

}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();concat_invalid();uint8_t record[108];size_t got;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned v[27];for(unsigned i=0;i<27;i++)v[i]=be32(record+4u*i);
        assert(v[0]<1000000u&&v[3]<1000000u&&v[9]<1000000u&&v[13]<3000000u);
        uint8_t *cfg=malloc(v[0]+1u),*data=malloc(v[3]+1u),*expected=malloc(v[9]+1u);
        assert(cfg&&data&&expected&&fread(cfg,1,v[0],f)==v[0]&&fread(data,1,v[3],f)==v[3]&&fread(expected,1,v[9],f)==v[9]);
        SautiAacEpConfig c;size_t pos=v[2];assert(sauti_aac_ep_config_parse(cfg,v[1],&pos,&c,NULL,0,NULL,0));
        SautiAacEpSet *sets=calloc(c.set_count+1u,sizeof *sets);SautiAacEpClass *classes=calloc(c.class_count+1u,sizeof *classes);
        assert(sets&&classes);pos=v[2];assert(sauti_aac_ep_config_parse(cfg,v[1],&pos,&c,sets,c.set_count,classes,c.class_count));
        SautiAacEpConcatFrame r;memset(&r,0xa5,sizeof r);pos=v[5];int query=(int32_t)v[7],wanted=(int32_t)v[8];
        size_t query_needed;assert(sauti_aac_ep_concat_frame_layout(v[6],c.interleave,&query_needed));
        uint8_t *query_work=malloc(query_needed+16);assert(query_work);memset(query_work,0xa5,query_needed+16);
        int queried=sauti_aac_ep_concat_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,NULL,0,query_needed?query_work:NULL,query_needed);
        if(queried!=query){
            fprintf(stderr,"query case %lu: got %d expected %d; frames=%u length=%u cat=%u rate=%u crc=%u bits=%u\n",cases,queried,query,c.concatenated_frames,classes[0].length,classes[0].concatenate,classes[0].rate,classes[0].crc,v[6]);
            size_t hp=v[5];SautiAacEpFrameHeader h;SautiAacEpFrameClass fc[63];
            int hs=sauti_aac_ep_frame_header_parse(data,v[4],&hp,&c,sets,c.set_count,classes,c.class_count,&h,fc,63);
            fprintf(stderr,"header=%d pos=%zu stuffing=%u first byte=%02x\n",hs,hp,hs==1?h.stuffing_bits:0,data[0]);abort();
        }
        if(query==1){
            assert(r.source_frames==v[23]&&r.source_frame_bits==v[24]&&r.source_frame_bytes==v[25]&&r.expanded_classes==v[26]);
            assert(pos==v[14]&&r.frame.end_bit==pos&&r.frame.data_bytes==v[9]&&r.frame.information_bits==v[10]&&r.frame.srcpc_coded_bits==v[17]&&r.frame.final_rate==v[19]&&r.frame.final_phase==v[20]&&r.frame.scratch_bytes==v[13]&&r.frame.rs_groups==v[21]);
            assert(!r.frame.payload_checked&&!r.frame.srcpc_distance&&!r.frame.crc_checked&&r.frame.header.corrected_bits==v[12]);
        }else {assert(pos==v[5]);filled(&r,sizeof r);}
        if(query==1&&query_needed){
            pos=v[5];memset(&r,0xa5,sizeof r);
            assert(sauti_aac_ep_concat_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,NULL,0,query_work,query_needed-1)==-1);
            assert(pos==v[5]);filled(&r,sizeof r);capacities++;
        }
        size_t capacity=v[13]>query_needed?v[13]:query_needed;
        uint8_t *out=malloc(v[9]+16u),*scratch=malloc(capacity+16u);assert(out&&scratch);
        memset(out,0xa5,v[9]+16u);memset(scratch,0xa5,capacity+16u);
        if(query==1){
            if(v[15])for(size_t limit=v[5];limit<v[14];limit++){
                pos=v[5];memset(&r,0xa5,sizeof r);
                assert(sauti_aac_ep_concat_frame_decode(data,limit,&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,out,v[9],scratch,v[13])==0);
                assert(pos==v[5]);filled(&r,sizeof r);filled(out,v[9]+16u);truncations++;
            }
            for(unsigned which=0;which<2;which++)if(which?v[13]!=0:v[9]!=0){
                pos=v[5];memset(&r,0xa5,sizeof r);
                assert(sauti_aac_ep_concat_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,out,v[9]-(which==0),scratch,v[13]-(which==1))==-1);
                assert(pos==v[5]);filled(&r,sizeof r);filled(out,v[9]+16u);capacities++;
            }
        }
        pos=v[5];memset(&r,0xa5,sizeof r);
        int actual=sauti_aac_ep_concat_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,out,v[9],capacity?scratch:NULL,capacity);
        if(actual!=wanted){fprintf(stderr,"case %lu: got %d expected %d\n",cases,actual,wanted);abort();}
        if(wanted==1){
            assert(pos==v[14]&&r.frame.payload_checked&&r.frame.srcpc_distance==v[11]&&r.frame.final_state==v[18]&&r.frame.final_rate==v[19]&&r.frame.final_phase==v[20]&&r.frame.data_bytes==v[9]&&r.frame.crc_checked==v[16]&&r.frame.corrected_bytes==v[22]);
            assert(!memcmp(out,expected,v[9]));
        }else {assert(pos==v[5]);filled(&r,sizeof r);filled(out,v[9]+16u);rejections++;}
        filled(out+v[9],16);filled(scratch+capacity,16);filled(query_work+query_needed,16);free(query_work);
        free(scratch);free(out);free(classes);free(sets);free(expected);free(data);free(cfg);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP concatenated frame: %lu vectors, %lu atomic failures, %lu truncations, %lu capacity rejections passed\n",cases,rejections,truncations,capacities);
    return 0;
}
