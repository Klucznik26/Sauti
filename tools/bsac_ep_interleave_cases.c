/* Independent matrix fixtures, atomicity, capacities and bit alignment. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned long cases,cuts,capacities;
static unsigned be32(const uint8_t *p){return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];}
static void filled(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)assert(b[i]==0xa5);}
static void equal_bits(const uint8_t *got,const uint8_t *expected,size_t start,size_t n){
    for(size_t i=0;i<n;i++)assert(((got[i/8]>>(7-i%8))&1)==((expected[(start+i)/8]>>(7-(start+i)%8))&1));
    if(n%8)assert((got[n/8]&((1u<<(8-n%8))-1))==0);
}
static void invalid(void){
    SautiAacEpInterleaveStage g[2]={{3,2},{2,3}};size_t needed=0xa5a5,pos=0;
    assert(!sauti_aac_ep_interleave_layout(4,g,2,&needed)&&needed==0xa5a5);
    assert(!sauti_aac_ep_interleave_layout(8,g,SAUTI_AAC_EP_MAX_INTERLEAVE_STAGES+1u,&needed)&&needed==0xa5a5);
    assert(!sauti_aac_ep_interleave_layout(8,NULL,1,&needed)&&needed==0xa5a5);
    g[1].width=0;assert(!sauti_aac_ep_interleave_layout(8,g,2,&needed)&&needed==0xa5a5);g[1].width=3;
    SautiAacEpInterleaveStage before[2];memcpy(before,g,sizeof g);
    assert(!sauti_aac_ep_interleave_layout(8,g,2,&g[0].width)&&!memcmp(g,before,sizeof g));
    assert(sauti_aac_ep_interleave_layout(SIZE_MAX,NULL,0,&needed)&&needed==3u*(SIZE_MAX/8u+1u));
    uint8_t input[8]={0xa7},out[16],work[32],x[8],y[8];
    for(unsigned which=0;which<9;which++){
        memset(out,0xa5,sizeof out);memset(work,0xa5,sizeof work);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,input,1,work,3);
        else if(which==1)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,out,1,input,3);
        else if(which==2)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,work,1,work,3);
        else if(which==3)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,(uint8_t *)g,1,work,3);
        else if(which==4)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,out,1,(uint8_t *)g,3);
        else if(which==5)result=sauti_aac_ep_interleave_decode(input,8,NULL,8,g,2,out,1,work,3);
        else if(which==6)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,NULL,1,work,3);
        else if(which==7)result=sauti_aac_ep_interleave_decode(input,8,&pos,8,g,2,out,1,NULL,3);
        else result=sauti_aac_ep_interleave_decode(NULL,8,&pos,8,g,2,out,1,work,3);
        assert(result==-1&&pos==0);filled(out,sizeof out);filled(work,sizeof work);assert(!memcmp(g,before,sizeof g));
    }
    for(unsigned which=0;which<6;which++){
        memset(x,0xa5,sizeof x);memset(y,0xa5,sizeof y);pos=0;
        int result;
        if(which==0)result=sauti_aac_ep_interleave_split(input,8,&pos,3,5,0,x,1,y,1);
        else if(which==1)result=sauti_aac_ep_interleave_split(input,8,&pos,SIZE_MAX,1,1,x,1,y,1);
        else if(which==2)result=sauti_aac_ep_interleave_split(input,8,&pos,3,5,2,input,1,y,1);
        else if(which==3)result=sauti_aac_ep_interleave_split(input,8,&pos,3,5,2,x,1,input,1);
        else if(which==4)result=sauti_aac_ep_interleave_split(input,8,&pos,3,5,2,x,1,x,1);
        else result=sauti_aac_ep_interleave_split(input,8,&pos,3,5,2,(uint8_t *)&pos,1,y,1);
        assert(result==-1&&pos==0);filled(x,sizeof x);filled(y,sizeof y);
    }
    pos=0;assert(sauti_aac_ep_interleave_decode(NULL,0,&pos,SIZE_MAX,NULL,0,NULL,0,NULL,0)==0&&pos==0);
    assert(input[0]==0xa7);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();uint8_t record[20];size_t got;
    while((got=fread(record,1,sizeof record,f))){
        assert(got==sizeof record);unsigned v[5];for(unsigned j=0;j<5;j++)v[j]=be32(record+4*j);
        size_t total=v[0],n=v[1],bits=v[2],offset=v[3],bytes=(total+7)/8,input_bytes=(bits+7)/8;
        assert(n<=SAUTI_AAC_EP_MAX_INTERLEAVE_STAGES&&total<1000000&&bits<1001000);
        SautiAacEpInterleaveStage stages[SAUTI_AAC_EP_MAX_INTERLEAVE_STAGES];uint8_t pair[8];
        for(size_t j=0;j<n;j++){
            assert(fread(pair,1,8,f)==8);stages[j].x_bits=be32(pair);stages[j].width=be32(pair+4);
        }
        uint8_t *input=malloc(input_bytes+1),*expected=malloc(bytes+1),*out=malloc(bytes+16),*work=malloc(3*bytes+16);
        assert(input&&expected&&out&&work);
        assert(fread(input,1,input_bytes,f)==input_bytes&&fread(expected,1,bytes,f)==bytes);
        size_t needed=SIZE_MAX,pos=offset;assert(sauti_aac_ep_interleave_layout(total,stages,n,&needed)&&needed==3*bytes);
        memset(out,0xa5,bytes+16);memset(work,0xa5,needed+16);
        if(v[4])for(size_t limit=offset;limit<offset+total;limit++){
            assert(sauti_aac_ep_interleave_decode(input,limit,&pos,total,stages,n,out,bytes,work,needed)==0);
            assert(pos==offset);filled(out,bytes+16);filled(work,needed+16);cuts++;
        }
        if(bytes)for(unsigned j=0;j<2;j++){
            assert(sauti_aac_ep_interleave_decode(input,bits,&pos,total,stages,n,out,bytes-(j==0),work,needed-(j==1))==-1);
            assert(pos==offset);filled(out,bytes+16);filled(work,needed+16);capacities++;
        }
        assert(sauti_aac_ep_interleave_decode(input,bits,&pos,total,stages,n,out,bytes,work,needed)==1&&pos==offset+total);
        assert(!memcmp(out,expected,bytes));filled(out+bytes,16);filled(work+needed,16);
        if(n==1){
            size_t xb=(stages[0].x_bits+7)/8,y_bits=total-stages[0].x_bits,yb=(y_bits+7)/8;
            uint8_t *x=malloc(xb+16),*y=malloc(yb+16);assert(x&&y);memset(x,0xa5,xb+16);memset(y,0xa5,yb+16);pos=offset;
            if(v[4])for(size_t limit=offset;limit<offset+total;limit++){
                assert(sauti_aac_ep_interleave_split(input,limit,&pos,stages[0].x_bits,y_bits,stages[0].width,x,xb,y,yb)==0);
                assert(pos==offset);filled(x,xb+16);filled(y,yb+16);cuts++;
            }
            for(unsigned j=0;j<2;j++)if(j?yb:xb){
                assert(sauti_aac_ep_interleave_split(input,bits,&pos,stages[0].x_bits,y_bits,stages[0].width,x,xb-(j==0),y,yb-(j==1))==-1);
                assert(pos==offset);filled(x,xb+16);filled(y,yb+16);capacities++;
            }
            assert(sauti_aac_ep_interleave_split(input,bits,&pos,stages[0].x_bits,y_bits,stages[0].width,x,xb,y,yb)==1&&pos==offset+total);
            equal_bits(x,expected,0,stages[0].x_bits);equal_bits(y,expected,stages[0].x_bits,y_bits);
            filled(x+xb,16);filled(y+yb,16);free(y);free(x);
        }
        free(work);free(out);free(expected);free(input);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP bit deinterleave: %lu vectors, %lu atomic truncations, %lu capacity rejections passed\n",cases,cuts,capacities);return 0;
}
