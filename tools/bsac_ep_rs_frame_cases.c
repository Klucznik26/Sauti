/* Whole-frame RS query/decode, canonical class output and atomic failures. */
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
    cl.fec_type=1;cl.length=8;cl.rate=1;
    uint8_t input[3]={1,8,6},output[8],scratch[16];SautiAacEpRsFrame r;size_t pos;
    for(unsigned which=0;which<8;which++){
        memset(output,0xa5,sizeof output);memset(scratch,0xa5,sizeof scratch);memset(&r,0xa5,sizeof r);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,&c,&set,1,&cl,1,&r,input,1,scratch,16);
        else if(which==1)result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,&c,&set,1,&cl,1,&r,output,1,input,7);
        else if(which==2)result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,&c,&set,1,&cl,1,&r,scratch,1,scratch,16);
        else if(which==3)result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,&c,&set,1,&cl,1,&r,output,1,(uint8_t *)&c,7);
        else if(which==4)result=sauti_aac_ep_rs_frame_decode(input,24,NULL,24,&c,&set,1,&cl,1,&r,output,1,scratch,16);
        else if(which==5)result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,NULL,&set,1,&cl,1,&r,output,1,scratch,16);
        else if(which==6)result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,&c,&set,1,&cl,1,NULL,output,1,scratch,16);
        else result=sauti_aac_ep_rs_frame_decode(input,24,&pos,24,&c,&set,1,&cl,1,&r,output,1,NULL,7);
        assert(result==-1&&pos==0);filled(output,sizeof output);filled(scratch,sizeof scratch);filled(&r,sizeof r);
        assert(input[0]==1&&input[1]==8&&input[2]==6&&c.set_count==1&&c.concatenated_frames==1);
    }
    /* The adapter's public result and cursor must be checked before the
     * shared decoder can publish payload through its local result. */
    for(unsigned which=0;which<3;which++){
        memset(&r,0xa5,sizeof r);memset(output,0xa5,sizeof output);
        memset(scratch,0xa5,sizeof scratch);pos=0;
        if(which==2)r.end_bit=0;
        SautiAacEpRsFrame before=r;
        size_t *at=which==2?&r.end_bit:&pos;
        uint8_t *destination=which==0?(uint8_t *)&r:output;
        uint8_t *workspace=which==1?(uint8_t *)&r:scratch;
        assert(sauti_aac_ep_rs_frame_decode(input,24,at,24,&c,&set,1,&cl,1,&r,
            destination,1,workspace,7)==-1);
        assert(pos==0&&!memcmp(&r,&before,sizeof r));
        filled(output,sizeof output);filled(scratch,sizeof scratch);
    }
    pos=0;assert(sauti_aac_ep_rs_frame_decode(input,24,&pos,SIZE_MAX,&c,&set,1,&cl,1,&r,NULL,0,NULL,0)==0&&pos==0);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[68];size_t got;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned v[17];for(unsigned i=0;i<17;i++)v[i]=be32(record+4u*i);
        assert(v[0]<1000000u&&v[3]<1000000u&&v[9]<1000000u&&v[13]<3000000u);
        uint8_t *cfg=malloc(v[0]+1u),*data=malloc(v[3]+1u),*expected=malloc(v[9]+1u);
        assert(cfg&&data&&expected&&fread(cfg,1,v[0],f)==v[0]&&fread(data,1,v[3],f)==v[3]&&fread(expected,1,v[9],f)==v[9]);
        SautiAacEpConfig c;size_t pos=v[2];assert(sauti_aac_ep_config_parse(cfg,v[1],&pos,&c,NULL,0,NULL,0));
        SautiAacEpSet *sets=calloc(c.set_count+1u,sizeof *sets);SautiAacEpClass *classes=calloc(c.class_count+1u,sizeof *classes);
        assert(sets&&classes);pos=v[2];assert(sauti_aac_ep_config_parse(cfg,v[1],&pos,&c,sets,c.set_count,classes,c.class_count));
        SautiAacEpRsFrame r;memset(&r,0xa5,sizeof r);pos=v[5];int query=(int32_t)v[7],wanted=(int32_t)v[8];
        int queried=sauti_aac_ep_rs_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,NULL,0,NULL,0);
        if(queried!=query){fprintf(stderr,"query case %lu: got %d expected %d\n",cases,queried,query);abort();}
        if(query==1){
            assert(pos==v[14]&&r.end_bit==pos&&r.data_bytes==v[9]&&r.rs_groups==v[10]&&r.scratch_bytes==v[13]);
            assert(!r.payload_checked&&!r.corrected_bytes&&!r.crc_checked&&r.header.corrected_bits==v[12]);
        }else {assert(pos==v[5]);filled(&r,sizeof r);}
        uint8_t *out=malloc(v[9]+16u),*scratch=malloc(v[13]+16u);assert(out&&scratch);
        memset(out,0xa5,v[9]+16u);memset(scratch,0xa5,v[13]+16u);
        if(query==1){
            if(v[15])for(size_t limit=v[5];limit<v[14];limit++){
                pos=v[5];memset(&r,0xa5,sizeof r);
                assert(sauti_aac_ep_rs_frame_decode(data,limit,&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,out,v[9],scratch,v[13])==0);
                assert(pos==v[5]);filled(&r,sizeof r);filled(out,v[9]+16u);truncations++;
            }
            for(unsigned which=0;which<2;which++)if(which?v[13]!=0:v[9]!=0){
                pos=v[5];memset(&r,0xa5,sizeof r);
                assert(sauti_aac_ep_rs_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,out,v[9]-(which==0),scratch,v[13]-(which==1))==-1);
                assert(pos==v[5]);filled(&r,sizeof r);filled(out,v[9]+16u);capacities++;
            }
        }
        pos=v[5];memset(&r,0xa5,sizeof r);
        assert(sauti_aac_ep_rs_frame_decode(data,v[4],&pos,v[6],&c,sets,c.set_count,classes,c.class_count,&r,out,v[9],v[13]?scratch:NULL,v[13])==wanted);
        if(wanted==1){
            assert(pos==v[14]&&r.payload_checked&&r.corrected_bytes==v[11]&&r.data_bytes==v[9]&&r.crc_checked==v[16]);
            assert(!memcmp(out,expected,v[9]));
        }else {assert(pos==v[5]);filled(&r,sizeof r);filled(out,v[9]+16u);rejections++;}
        filled(out+v[9],16);filled(scratch+v[13],16);
        free(scratch);free(out);free(classes);free(sets);free(expected);free(data);free(cfg);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP RS frame: %lu vectors, %lu atomic failures, %lu truncations, %lu capacity rejections passed\n",cases,rejections,truncations,capacities);
    return 0;
}
