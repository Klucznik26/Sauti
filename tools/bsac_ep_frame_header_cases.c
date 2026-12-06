/* Batch consumer: generated configuration, protected header, expected fields. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void unchanged(const void *p,size_t bytes){
    const unsigned char *b=p;for(size_t i=0;i<bytes;i++)assert(b[i]==0xa5);
}
static unsigned long cases,truncations,capacities;
static void reject(const uint8_t *data,size_t bits,size_t start,const SautiAacEpConfig *c,
    const SautiAacEpSet *sets,const SautiAacEpClass *classes,int wanted,size_t capacity){
    SautiAacEpFrameHeader h;SautiAacEpFrameClass out[64];size_t pos=start;
    memset(&h,0xa5,sizeof h);memset(out,0xa5,sizeof out);
    assert(sauti_aac_ep_frame_header_parse(data,bits,&pos,c,sets,c->set_count,classes,c->class_count,&h,out,capacity)==wanted);
    assert(pos==start);unchanged(&h,sizeof h);unchanged(out,sizeof out);
}
static void invalid(void){
    SautiAacEpConfig c;SautiAacEpSet s={0,1,0};SautiAacEpClass cl;
    memset(&c,0,sizeof c);memset(&cl,0,sizeof cl);c.set_count=1;c.class_count=1;c.concatenated_frames=1;
    cl.length=64;SautiAacEpFrameHeader h;SautiAacEpFrameClass out;size_t pos=0;
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,&s,1,&cl,1,&h,&out,1)==1);
    assert(pos==0&&h.class_count==1&&h.expanded_set_count==1&&out.information_bits==64);
    memset(&h,0xa5,sizeof h);memset(&out,0xa5,sizeof out);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,NULL,&s,1,&cl,1,&h,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,NULL,1,&cl,1,&h,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,&s,0,&cl,1,&h,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,&s,1,NULL,1,&h,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,&s,1,&cl,0,&h,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,NULL,&c,&s,1,&cl,1,&h,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,&s,1,&cl,1,NULL,&out,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,0,&pos,&c,&s,1,&cl,1,&h,NULL,1)==-1);
    assert(sauti_aac_ep_frame_header_parse(NULL,1,&pos,&c,&s,1,&cl,1,&h,&out,1)==-1);
    assert(pos==0);unchanged(&h,sizeof h);unchanged(&out,sizeof out);
    c.interleave=3;reject(NULL,0,0,&c,&s,&cl,-1,1);c.interleave=0;
    s.first_class=1;reject(NULL,0,0,&c,&s,&cl,-1,1);s.first_class=0;
    s.class_count=2;reject(NULL,0,0,&c,&s,&cl,-1,1);s.class_count=1;
    cl.optional=2;reject(NULL,0,0,&c,&s,&cl,-1,1);cl.optional=0;
    cl.rate=25;reject(NULL,0,0,&c,&s,&cl,-1,1);cl.rate=0;
    cl.crc=19;reject(NULL,0,0,&c,&s,&cl,-1,1);cl.crc=0;
    c.set_count=0;reject(NULL,0,0,&c,&s,&cl,-1,1);c.set_count=1;
    cl.length_escape=1;cl.length_bits=16;reject(NULL,0,0,&c,&s,&cl,-1,1);cl.length_escape=0;cl.length_bits=0;
    c.header_rate=25;reject(NULL,0,0,&c,&s,&cl,-1,1);c.header_rate=0;
    c.concatenated_frames=0;reject(NULL,0,0,&c,&s,&cl,-1,1);c.concatenated_frames=1;
    c.rs_capability=1;reject(NULL,0,0,&c,&s,&cl,-1,1);c.rs_capability=0;
    s.reordered=1;cl.output_order=1;reject(NULL,0,0,&c,&s,&cl,-1,1);cl.output_order=0;s.reordered=0;
    cl.fec_type=2;reject(NULL,0,0,&c,&s,&cl,0,1);cl.fec_type=1;cl.rate=128;reject(NULL,0,0,&c,&s,&cl,-1,1);cl.fec_type=0;cl.rate=0;
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[60];size_t got;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned v[15];for(unsigned i=0;i<15;i++)v[i]=be32(record+4u*i);
        assert(v[0]<1000000u&&v[3]<1000000u&&v[10]<=63u);
        uint8_t *config=malloc(v[0]+1u),*data=malloc(v[3]+1u);assert(config&&data);
        assert(fread(config,1,v[0],f)==v[0]&&fread(data,1,v[3],f)==v[3]);
        SautiAacEpConfig c;size_t pos=v[2];
        assert(sauti_aac_ep_config_parse(config,v[1],&pos,&c,NULL,0,NULL,0));
        SautiAacEpSet *sets=calloc(c.set_count+1u,sizeof *sets);
        SautiAacEpClass *classes=calloc(c.class_count+1u,sizeof *classes);assert(sets&&classes);
        pos=v[2];assert(sauti_aac_ep_config_parse(config,v[1],&pos,&c,sets,c.set_count,classes,c.class_count));
        SautiAacEpFrameClass expected[63];memset(expected,0,sizeof expected);
        for(unsigned i=0;i<v[10];i++){
            uint8_t row[24];assert(fread(row,1,sizeof row,f)==sizeof row);
            expected[i].source_class=be32(row);expected[i].information_bits=be32(row+4);
            expected[i].until_end=be32(row+8);expected[i].rate=be32(row+12);expected[i].crc_bits=be32(row+16);expected[i].fec_type=be32(row+20);
        }
        SautiAacEpFrameHeader summary;memset(&summary,0xa5,sizeof summary);pos=v[5];
        int wanted=(int32_t)v[6];
        assert(sauti_aac_ep_frame_header_parse(data,v[4],&pos,&c,sets,c.set_count,classes,c.class_count,&summary,NULL,0)==wanted);
        if(wanted==1){
            assert(pos==v[13]&&summary.bits==pos&&summary.start_bit==v[5]);
            assert(summary.expanded_set_count==v[7]&&summary.set_index==v[8]&&summary.source_set==v[9]);
            assert(summary.class_count==v[10]&&summary.stuffing_bits==v[11]&&summary.corrected_bits==v[12]);
            SautiAacEpFrameHeader h;SautiAacEpFrameClass out[64];memset(out,0xa5,sizeof out);pos=v[5];
            assert(sauti_aac_ep_frame_header_parse(data,v[4],&pos,&c,sets,c.set_count,classes,c.class_count,&h,out,v[10])==1);
            assert(!memcmp(&h,&summary,sizeof h)&&!memcmp(out,expected,v[10]*sizeof *out));
            unchanged(out+v[10],sizeof out-v[10]*sizeof *out);
            if(v[10]){reject(data,v[4],v[5],&c,sets,classes,-1,v[10]-1u);capacities++;}
            if(v[14])for(size_t limit=v[5];limit<v[13];limit++){
                reject(data,limit,v[5],&c,sets,classes,0,64);truncations++;
            }
        }else{
            assert(pos==v[5]);unchanged(&summary,sizeof summary);
            reject(data,v[4],v[5],&c,sets,classes,wanted,64);
        }
        free(classes);free(sets);free(data);free(config);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP frame header: %lu vectors, %lu atomic truncations, %lu capacity rejections passed\n",cases,truncations,capacities);
    return 0;
}
