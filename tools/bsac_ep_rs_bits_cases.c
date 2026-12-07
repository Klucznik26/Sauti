/* Independent Python-encoded RS bit blocks and transactional failures. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned be32(const uint8_t *p){return (unsigned)p[0]<<24|(unsigned)p[1]<<16|(unsigned)p[2]<<8|p[3];}
static void filled(const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)assert(p[i]==0xa5);}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);uint8_t record[32];size_t got;
    unsigned cases=0,truncated=0,rejected=0;
    size_t wire=777,work=888;
    assert(sauti_aac_ep_rs_bits_layout(SIZE_MAX,0,&wire,&work)&&wire==SIZE_MAX&&work==2u*(SIZE_MAX/8u+1u));
    size_t empty_pos=0,empty_corrected=999;
    assert(sauti_aac_ep_rs_bits_decode(NULL,0,&empty_pos,0,127,NULL,0,NULL,0,&empty_corrected)==1&&empty_pos==0&&empty_corrected==0);
    assert(sauti_aac_ep_rs_bits_decode(NULL,0,&empty_pos,0,127,NULL,0,NULL,0,&empty_pos)==-1);
    wire=777;work=888;
    assert(!sauti_aac_ep_rs_bits_layout(8,128,&wire,&work)&&wire==777&&work==888);
    assert(!sauti_aac_ep_rs_bits_layout(SIZE_MAX,127,&wire,&work)&&wire==777&&work==888);
    assert(!sauti_aac_ep_rs_bits_layout(8,1,&wire,&wire)&&wire==777);
    while((got=fread(record,1,sizeof record,f))){
        assert(got==sizeof record);unsigned v[8];for(unsigned j=0;j<8;j++)v[j]=be32(record+4*j);
        size_t bits=v[0],offset=v[2],nbits=v[3],n=(nbits+7)/8,bytes=(bits+7)/8;
        assert(n<10000&&bytes<10000);
        uint8_t *input=malloc(n?n:1),*saved=malloc(n?n:1),*expected=malloc(bytes?bytes:1);
        assert(input&&saved&&expected);assert(fread(input,1,n,f)==n&&fread(expected,1,bytes,f)==bytes);memcpy(saved,input,n);
        assert(sauti_aac_ep_rs_bits_layout(bits,v[1],&wire,&work)&&wire==v[4]&&work==v[5]);
        uint8_t *output=malloc(bytes+16),*scratch=malloc(work+16);assert(output&&scratch);
        memset(output,0xa5,bytes+16);memset(scratch,0xa5,work+16);size_t pos=offset,corrected=999;
        int status=sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],output,bytes,scratch,work,&corrected);
        assert(status==(int)v[6]);filled(output+bytes,16);
        if(status==1){assert(pos==offset+wire&&corrected==v[7]&&!memcmp(output,expected,bytes));}
        else{assert(pos==offset&&corrected==999);filled(output,bytes);rejected++;}
        for(size_t end=offset;end<offset+wire;end++){
            memset(output,0xa5,bytes+16);pos=offset;corrected=999;
            assert(sauti_aac_ep_rs_bits_decode(input,end,&pos,bits,v[1],output,bytes,scratch,work,&corrected)==0);
            assert(pos==offset&&corrected==999);filled(output,bytes+16);truncated++;
        }
        memset(output,0xa5,bytes+16);pos=offset;corrected=999;
        if(bytes){
            assert(sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],output,bytes-1,scratch,work,&corrected)==-1);
            assert(sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],input,bytes,scratch,work,&corrected)==-1);
            assert(sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],output,bytes,scratch,work,(size_t *)output)==-1);
        }
        if(work){
            assert(sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],output,bytes,scratch,work-1,&corrected)==-1);
            assert(sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],scratch,bytes,scratch,work,&corrected)==-1);
            assert(sauti_aac_ep_rs_bits_decode(input,nbits,&pos,bits,v[1],output,bytes,input,work,&corrected)==-1);
        }
        assert(pos==offset&&corrected==999);filled(output,bytes+16);filled(scratch+work,16);assert(!memcmp(input,saved,n));
        free(input);free(saved);free(expected);free(output);free(scratch);cases++;
    }
    assert(!ferror(f)&&!fclose(f));printf("RS bit blocks: %u vectors, %u truncations, %u rejected nonzero virtual-padding blocks\n",cases,truncated,rejected);return 0;
}
