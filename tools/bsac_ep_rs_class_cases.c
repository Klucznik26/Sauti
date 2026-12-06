/* Multipart class layout, correction, and whole-class failure atomicity. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void filled(const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)assert(p[i]==0xa5);}
static void invalid(void){
    size_t bytes=777,parts=888,changed=999;
    assert(!sauti_aac_ep_rs_class_layout(1,1,NULL,&parts)&&parts==888);
    assert(!sauti_aac_ep_rs_class_layout(1,1,&bytes,NULL)&&bytes==777);
    assert(!sauti_aac_ep_rs_class_layout(1,1,&bytes,&bytes)&&bytes==777);
    assert(!sauti_aac_ep_rs_class_layout(1,128,&bytes,&parts)&&bytes==777&&parts==888);
    assert(!sauti_aac_ep_rs_class_layout(0,UINT_MAX,&bytes,&parts)&&bytes==777&&parts==888);
    for(unsigned k=1;k<=127;k++){
        size_t quotient=SIZE_MAX/255u,maximum=255u-2u*k;
        assert(sauti_aac_ep_rs_class_layout(quotient*maximum,k,&bytes,&parts));
        assert(bytes==quotient*255u&&parts==quotient);
        bytes=777;parts=888;
        assert(!sauti_aac_ep_rs_class_layout((quotient+1u)*maximum,k,&bytes,&parts)&&bytes==777&&parts==888);
        assert(!sauti_aac_ep_rs_class_layout(SIZE_MAX,k,&bytes,&parts)&&bytes==777&&parts==888);
    }
    assert(sauti_aac_ep_rs_class_layout(SIZE_MAX,0,&bytes,&parts)&&bytes==SIZE_MAX&&parts==0);
    union { size_t alignment;uint8_t data[64]; } wire,scratch;
    memset(&wire,0xa5,sizeof wire);memset(&scratch,0xa5,sizeof scratch);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,NULL,3,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,scratch.data,2,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,wire.data,3,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,wire.data+1,3,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data+1,3,1,1,wire.data,3,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,scratch.data,3,(size_t *)wire.data)==-1);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,scratch.data,3,(size_t *)scratch.data)==-1);
    assert(sauti_aac_ep_rs_class_decode(NULL,3,1,1,scratch.data,3,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,1,scratch.data,3,NULL)==-1);
    assert(sauti_aac_ep_rs_class_decode(wire.data,SIZE_MAX,SIZE_MAX,127,scratch.data,SIZE_MAX,&changed)==-1&&changed==999);
    assert(sauti_aac_ep_rs_class_decode(wire.data,3,1,UINT_MAX,scratch.data,3,&changed)==-1&&changed==999);
    filled(wire.data,sizeof wire.data);filled(scratch.data,sizeof scratch.data);
    for(unsigned k=0;k<=127;k++){
        changed=999;assert(sauti_aac_ep_rs_class_decode(NULL,0,0,k,NULL,0,&changed)==1&&changed==0);
    }
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[28];size_t got;
    unsigned long cases=0,truncations=0,capacity_failures=0,rejected=0;size_t corrections=0;
    while((got=fread(record,1,sizeof record,f))!=0){
        assert(got==sizeof record);unsigned v[7];for(unsigned i=0;i<7;i++)v[i]=be32(record+4u*i);
        size_t data_bytes=v[0],n=v[2];unsigned k=v[1];assert(n<1000000u);
        uint8_t *wire=malloc(n?n:1),*before=malloc(n?n:1),*expected=malloc(n?n:1),*scratch=malloc(n+16);
        assert(wire&&before&&expected&&scratch);
        assert(fread(wire,1,n,f)==n&&fread(expected,1,n,f)==n);memcpy(before,wire,n);
        size_t bytes=777,parts=888,changed=999;
        assert(sauti_aac_ep_rs_class_layout(data_bytes,k,&bytes,&parts)&&bytes==n&&parts==v[3]);
        memset(scratch,0xa5,n+16);
        if(parts){
            assert(sauti_aac_ep_rs_class_decode(wire,n,data_bytes,k,scratch,n-1u,&changed)==-1);
            assert(changed==999&&!memcmp(wire,before,n));filled(scratch,n+16);capacity_failures++;
        }
        if(v[6])for(size_t length=0;length<n;length++){
            assert(sauti_aac_ep_rs_class_decode(wire,length,data_bytes,k,scratch,n,&changed)==-1);
            assert(changed==999&&!memcmp(wire,before,n));filled(scratch,n+16);truncations++;
        }
        assert(sauti_aac_ep_rs_class_decode(wire,n+1u,data_bytes,k,scratch,n,&changed)==-1);
        assert(changed==999&&!memcmp(wire,before,n));filled(scratch,n+16);
        int result=sauti_aac_ep_rs_class_decode(wire,n,data_bytes,k,parts?scratch:NULL,parts?n:0,&changed);
        assert(result==(int)v[4]);
        if(result==1){
            assert(changed==v[5]&&!memcmp(wire,expected,n));size_t distance=0;
            for(size_t i=0;i<n;i++)distance+=wire[i]!=before[i];
            assert(distance==changed);corrections+=changed;
        }else {assert(changed==999&&!memcmp(wire,before,n));rejected++;}
        filled(scratch+n,16);
        free(scratch);free(expected);free(before);free(wire);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP RS class: %lu vectors, %zu corrected bytes, %lu atomic failures, %lu truncations, %lu workspace rejections passed\n",cases,corrections,rejected,truncations,capacity_failures);
    return 0;
}
