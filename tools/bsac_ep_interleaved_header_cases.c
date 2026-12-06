/* Full-frame dispersed header fixtures: query, extraction and atomic failures. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned be32(const uint8_t *p){return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];}
static void filled(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)assert(b[i]==0xa5);}
static unsigned long cases,cuts,capacities;
static void invalid(void){
    SautiAacEpConfig c;SautiAacEpSet set={0,1,0};SautiAacEpClass cl;
    memset(&c,0,sizeof c);memset(&cl,0,sizeof cl);c.set_count=1;c.class_count=1;c.interleave=1;c.concatenated_frames=1;cl.length=8;
    uint8_t input[8]={0xa7},out[16],work[16];SautiAacEpInterleavedHeader r;SautiAacEpFrameClass fc;size_t pos;
    for(unsigned which=0;which<10;which++){
        memset(&r,0xa5,sizeof r);memset(&fc,0xa5,sizeof fc);memset(out,0xa5,sizeof out);memset(work,0xa5,sizeof work);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,input,1,work,2);
        else if(which==1)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,out,1,input,2);
        else if(which==2)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,work,1,work,2);
        else if(which==3)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,out,1,(uint8_t *)&fc,2);
        else if(which==4)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,out,1,(uint8_t *)&r,2);
        else if(which==5)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,out,1,(uint8_t *)&c,2);
        else if(which==6)result=sauti_aac_ep_interleaved_header_parse(input,8,NULL,8,&c,&set,1,&cl,1,&r,&fc,1,out,1,work,2);
        else if(which==7)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,NULL,&set,1,&cl,1,&r,&fc,1,out,1,work,2);
        else if(which==8)result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,NULL,1,out,1,work,2);
        else result=sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,&fc,1,out,1,NULL,0);
        assert(result==-1&&pos==0);filled(out,sizeof out);filled(work,sizeof work);filled(&r,sizeof r);filled(&fc,sizeof fc);
        assert(c.interleave==1&&input[0]==0xa7);
    }
    size_t needed=0xa5a5;assert(!sauti_aac_ep_interleaved_header_layout(7,&needed)&&needed==0xa5a5);
    assert(sauti_aac_ep_interleaved_header_layout(SIZE_MAX-SIZE_MAX%8,&needed)&&needed==2*(SIZE_MAX/8));
    pos=0;c.interleave=0;assert(sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,NULL,0,NULL,0,work,2)==-2&&pos==0);
    c.interleave=2;cl.fec_type=1;cl.interleave=2;
    assert(sauti_aac_ep_interleaved_header_parse(input,8,&pos,8,&c,&set,1,&cl,1,&r,NULL,0,NULL,0,work,2)==-1&&pos==0);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[76];size_t got;
    while((got=fread(record,1,sizeof record,f))){
        assert(got==sizeof record);unsigned v[19];for(unsigned j=0;j<19;j++)v[j]=be32(record+4*j);
        assert(v[0]<1000000&&v[3]<1000000&&v[10]<=63&&v[18]<1000000);
        uint8_t *cfg=malloc(v[0]+1),*data=malloc(v[3]+1),*expected=malloc(v[18]+1);
        assert(cfg&&data&&expected&&fread(cfg,1,v[0],f)==v[0]&&fread(data,1,v[3],f)==v[3]);
        SautiAacEpConfig c;size_t pos=v[2];assert(sauti_aac_ep_config_parse(cfg,v[1],&pos,&c,NULL,0,NULL,0));
        SautiAacEpSet *sets=calloc(c.set_count+1,sizeof *sets);SautiAacEpClass *classes=calloc(c.class_count+1,sizeof *classes);assert(sets&&classes);
        pos=v[2];assert(sauti_aac_ep_config_parse(cfg,v[1],&pos,&c,sets,c.set_count,classes,c.class_count));
        SautiAacEpFrameClass rows[63],out[64];memset(rows,0,sizeof rows);
        for(unsigned j=0;j<v[10];j++){
            uint8_t row[24];assert(fread(row,1,24,f)==24);rows[j].source_class=be32(row);rows[j].information_bits=be32(row+4);
            rows[j].until_end=be32(row+8);rows[j].rate=be32(row+12);rows[j].crc_bits=be32(row+16);rows[j].fec_type=be32(row+20);
        }
        assert(fread(expected,1,v[18],f)==v[18]);size_t needed;
        assert(sauti_aac_ep_interleaved_header_layout(v[15],&needed));
        size_t body_capacity=(int32_t)v[6]==1?v[18]:v[15]/8;
        uint8_t *body=malloc(body_capacity+16),*scratch=malloc(needed+16);assert(body&&scratch);
        memset(body,0xa5,body_capacity+16);memset(scratch,0xa5,needed+16);memset(out,0xa5,sizeof out);
        SautiAacEpInterleavedHeader r,summary;memset(&summary,0xa5,sizeof summary);pos=v[5];int wanted=(int32_t)v[6];
        int status=sauti_aac_ep_interleaved_header_parse(data,v[4],&pos,v[15],&c,sets,c.set_count,classes,c.class_count,&summary,NULL,0,NULL,0,scratch,needed);
        if(status!=wanted){fprintf(stderr,"query %lu: got %d expected %d\n",cases,status,wanted);abort();}
        if(wanted==1){
            assert(pos==v[13]&&summary.end_bit==pos&&summary.header_bits==v[16]&&summary.body_bits==v[17]&&summary.body_bytes==v[18]&&summary.scratch_bytes==needed);
            assert(summary.header.start_bit==v[5]&&summary.header.bits==v[5]+v[16]&&summary.header.expanded_set_count==v[7]&&summary.header.set_index==v[8]);
            assert(summary.header.source_set==v[9]&&summary.header.class_count==v[10]&&summary.header.stuffing_bits==v[11]&&summary.header.corrected_bits==v[12]);
            assert(summary.class_bits==v[17]-v[11]);
            if(v[14])for(size_t limit=v[5];limit<v[13];limit++){
                pos=v[5];memset(&r,0xa5,sizeof r);
                assert(sauti_aac_ep_interleaved_header_parse(data,limit,&pos,v[15],&c,sets,c.set_count,classes,c.class_count,&r,out,64,body,v[18],scratch,needed)==0);
                assert(pos==v[5]);filled(&r,sizeof r);filled(out,sizeof out);filled(body,body_capacity+16);cuts++;
            }
            for(unsigned j=0;j<3;j++)if(j==0?v[18]!=0:j==1?needed!=0:v[10]!=0){
                pos=v[5];memset(&r,0xa5,sizeof r);
                assert(sauti_aac_ep_interleaved_header_parse(data,v[4],&pos,v[15],&c,sets,c.set_count,classes,c.class_count,&r,out,j==2?v[10]-1:64,body,v[18]-(j==0),scratch,needed-(j==1))==-1);
                assert(pos==v[5]);filled(&r,sizeof r);filled(out,sizeof out);filled(body,body_capacity+16);capacities++;
            }
        }else {assert(pos==v[5]);filled(&summary,sizeof summary);}
        pos=v[5];memset(&r,0xa5,sizeof r);
        status=sauti_aac_ep_interleaved_header_parse(data,v[4],&pos,v[15],&c,sets,c.set_count,classes,c.class_count,&r,out,64,body,body_capacity,scratch,needed);
        if(status!=wanted){fprintf(stderr,"full %lu: got %d expected %d\n",cases,status,wanted);abort();}
        if(wanted==1){assert(pos==v[13]&&!memcmp(&r,&summary,sizeof r)&&!memcmp(rows,out,v[10]*sizeof *out)&&!memcmp(body,expected,v[18]));filled(out+v[10],sizeof out-v[10]*sizeof *out);}
        else {assert(pos==v[5]);filled(&r,sizeof r);filled(out,sizeof out);filled(body,body_capacity+16);}
        filled(body+body_capacity,16);filled(scratch+needed,16);
        free(scratch);free(body);free(classes);free(sets);free(expected);free(data);free(cfg);cases++;
    }
    assert(!ferror(f));fclose(f);printf("EP dispersed header: %lu vectors, %lu atomic truncations, %lu capacity rejections passed\n",cases,cuts,capacities);return 0;
}
