/* Autorski test publicznego API YM5/YM6. Bez zewnetrznych plikow. */
#include "maktabasauti/maktabasauti.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static void be32(uint8_t *p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static size_t fixture(uint8_t *p,int version,const char *title,const char *author,const char *comment){
    memset(p,0,512);
    memcpy(p,version==5?"YM5!LeOnArD!":"YM6!LeOnArD!",12);
    be32(p+12,1);be32(p+22,2000000);p[27]=50;
    size_t off=34;
    if(version==6){p[21]=1;be32(p+off,3);off+=4;p[off++]=0;p[off++]=255;p[off++]=2;}
    const char *fields[]={title,author,comment};
    for(unsigned i=0;i<3;i++){size_t n=strlen(fields[i])+1;memcpy(p+off,fields[i],n);off+=n;}
    p[off]=128;p[off+1]=1;p[off+7]=0x3e;p[off+8]=15;
    off+=16;memcpy(p+off,"End!",4);return off+4;
}
static maktabasauti_result_t open_ym(const uint8_t *p,size_t n,maktabasauti_decoder_t **d){
    maktabasauti_io_t io;
    maktabasauti_open_params_t params={0};
    CHECK(maktabasauti_io_from_memory(p,n,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params);params.abi_version=MAKTABASAUTI_ABI_VERSION;params.io=io;
    maktabasauti_result_t r=maktabasauti_decoder_open(&params,d);
    /* Ownership transfers only on success; failed opens leave IO to caller. */
    if(r!=MAKTABASAUTI_OK && io.close)io.close(io.user);
    return r;
}
static void tag(maktabasauti_decoder_t *d,const char *key,const char *expected){
    char b[128];size_t need=0,n=strlen(expected)+1;
    CHECK(maktabasauti_decoder_get_tag(d,key,NULL,0,&need)==MAKTABASAUTI_E_BUFFER_TOO_SMALL&&need==n);
    memset(b,0x55,sizeof b);
    CHECK(maktabasauti_decoder_get_tag(d,key,b,n-1,&need)==MAKTABASAUTI_E_BUFFER_TOO_SMALL&&need==n&&b[0]==0x55);
    CHECK(maktabasauti_decoder_get_tag(d,key,b,n,&need)==MAKTABASAUTI_OK&&need==n&&!strcmp(b,expected));
}
static void absent(maktabasauti_decoder_t *d,const char *key){
    char b[4];size_t need=99;
    CHECK(maktabasauti_decoder_get_tag(d,key,b,sizeof b,&need)==MAKTABASAUTI_E_OUT_OF_RANGE&&need==0);
}
int main(void){
    uint8_t a[512],b[512];maktabasauti_decoder_t *d=NULL,*other=NULL;
    for(int version=5;version<=6;version++){
        size_t n=fixture(a,version,"Title","J\x81rgen","Za\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87");
        size_t m=fixture(b,version,"Other","","");
        CHECK(open_ym(a,n,&d)==MAKTABASAUTI_OK&&d);
        CHECK(open_ym(b,m,&other)==MAKTABASAUTI_OK&&other);
        tag(d,"TITLE","Title");tag(d,"artist","J\xc3\xbcrgen");tag(d,"AUTHOR","J\xc3\xbcrgen");
        tag(d,"comment","Za\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87");
        tag(other,"title","Other");absent(other,"artist");absent(other,"comment");absent(d,"album");
        float pcm[64],again[64];size_t got=0;uint64_t actual=999;
        CHECK(maktabasauti_decoder_read(d,pcm,64,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_OK&&got==64);
        CHECK(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==0);
        CHECK(maktabasauti_decoder_read(d,again,64,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_OK&&got==64&&!memcmp(pcm,again,sizeof pcm));
        tag(d,"title","Title");
        maktabasauti_decoder_close(other);maktabasauti_decoder_close(d);d=NULL;other=NULL;
        CHECK(open_ym(a,version==5?36:43,&d)!=MAKTABASAUTI_OK&&d==NULL);
    }
    memset(a,0,18);memcpy(a,"YM3!",4);
    CHECK(open_ym(a,18,&d)==MAKTABASAUTI_OK&&d);
    absent(d,"title");absent(d,"author");absent(d,"comment");
    maktabasauti_decoder_close(d);
    puts("YM metadata public API: PASS");return 0;
}
