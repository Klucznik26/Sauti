/* Batch consumer of independent Python GF(2) header-code vectors. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static void invalid(void){
    unsigned n=777,t=888,corrected=999;uint32_t information=123456;
    for(unsigned b=0;b<256;b++){
        int ok=sauti_aac_ep_header_code(b,&n,&t);
        if(b>=1&&b<=16){
            assert(ok&&n<=31&&t>=1&&t<=3);
            assert(sauti_aac_ep_header_decode(b,UINT32_C(1)<<n,&information,&corrected)==-1);
        }else{
            n=777;t=888;assert(!ok);
            assert(!sauti_aac_ep_header_code(b,&n,&t)&&n==777&&t==888);
            assert(sauti_aac_ep_header_decode(b,0,&information,&corrected)==-1);
        }
        assert(information==123456&&corrected==999);
    }
    assert(!sauti_aac_ep_header_code(3,NULL,&t));
    assert(!sauti_aac_ep_header_code(3,&n,NULL));
    n=777;assert(!sauti_aac_ep_header_code(3,&n,&n)&&n==777);
    assert(sauti_aac_ep_header_decode(3,0,NULL,&corrected)==-1);
    assert(sauti_aac_ep_header_decode(3,0,&information,NULL)==-1);
    assert(!sauti_aac_ep_header_code(~0u,&n,&t));
    assert(sauti_aac_ep_header_decode(~0u,0,&information,&corrected)==-1);
}
static unsigned long reads,truncations;
static void reader(unsigned bits,unsigned n,uint32_t word,unsigned wanted,uint32_t expected,unsigned weight){
    for(size_t offset=0;offset<8;offset++){
        /* Allocate exactly the accessible bytes, including incomplete last byte. */
        size_t total=offset+n+3u,bytes=(total+7u)/8u;
        uint8_t *data=malloc(bytes);assert(data);memset(data,0xa5,bytes);
        for(unsigned i=0;i<n;i++){
            size_t bit=offset+i;unsigned shift=7u-bit%8u;
            data[bit/8u]=(uint8_t)((data[bit/8u]&~(1u<<shift))|(((word>>(n-1u-i))&1u)<<shift));
        }
        uint32_t information=123456;unsigned corrected=999;size_t cursor=offset;
        assert(sauti_aac_ep_header_read(data,total,&cursor,bits,&information,&corrected)==(int)wanted);
        if(wanted)assert(cursor==offset+n&&information==expected&&corrected==weight);
        else assert(cursor==offset&&information==123456&&corrected==999);
        reads++;
        /* Even an uncorrectable word is a bounds failure until complete. */
        for(size_t limit=0;limit<offset+n;limit++){
            information=123456;corrected=999;cursor=offset;
            assert(sauti_aac_ep_header_read(data,limit,&cursor,bits,&information,&corrected)==-1);
            assert(cursor==offset&&information==123456&&corrected==999);truncations++;
        }
        /* Input may end exactly at the field, without byte padding bits. */
        cursor=offset;information=123456;corrected=999;
        assert(sauti_aac_ep_header_read(data,offset+n,&cursor,bits,&information,&corrected)==(int)wanted);
        if(wanted)assert(cursor==offset+n&&information==expected&&corrected==weight);
        else assert(cursor==offset&&information==123456&&corrected==999);
        free(data);
    }
}
static void invalid_reader(void){
    uint8_t data[8]={0};size_t cursor=0;uint32_t information=123456;unsigned corrected=999;
    assert(sauti_aac_ep_header_read(NULL,64,&cursor,1,&information,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,64,NULL,1,&information,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,1,NULL,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,1,&information,NULL)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,1,&information,(unsigned *)&information)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,0,&information,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,17,&information,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,~0u,&information,&corrected)==-1);
    assert(cursor==0&&information==123456&&corrected==999);
    assert(sauti_aac_ep_header_read(data,64,&cursor,1,(uint32_t *)&cursor,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,64,&cursor,1,&information,(unsigned *)&cursor)==-1);
    assert(cursor==0&&information==123456&&corrected==999);
    cursor=SIZE_MAX-1u;
    assert(sauti_aac_ep_header_read(data,SIZE_MAX,&cursor,1,&information,&corrected)==-1);
    assert(cursor==SIZE_MAX-1u&&information==123456&&corrected==999);
    cursor=SIZE_MAX;
    assert(sauti_aac_ep_header_read(data,64,&cursor,1,&information,&corrected)==-1);
    assert(sauti_aac_ep_header_read(data,SIZE_MAX,&cursor,1,&information,&corrected)==-1);
    assert(cursor==SIZE_MAX&&information==123456&&corrected==999);
    /* Consecutive fields: decode a repetition bit then a shortened BCH word.
     * 111 | 001011 (BCH information 001, parity 011) starts at bit 7. */
    uint8_t sequence[3]={0x01,0xcb,0x00};cursor=7;
    assert(sauti_aac_ep_header_read(sequence,16,&cursor,1,&information,&corrected)==1);
    assert(cursor==10&&information==1&&corrected==0);
    assert(sauti_aac_ep_header_read(sequence,16,&cursor,3,&information,&corrected)==1);
    assert(cursor==16&&information==1&&corrected==0);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();invalid_reader();
    unsigned long count=0,rejected=0;uint8_t row[24];size_t got;
    while((got=fread(row,1,sizeof row,f))!=0){
        assert(got==sizeof row);unsigned b=be32(row),expected_n=be32(row+4);
        uint32_t word=be32(row+8),expected=be32(row+16),information=123456;
        unsigned wanted=be32(row+12),weight=be32(row+20),n,t,corrected=999;
        assert(sauti_aac_ep_header_code(b,&n,&t)&&n==expected_n);
        assert(sauti_aac_ep_header_decode(b,word,&information,&corrected)==(int)wanted);
        if(wanted)assert(information==expected&&corrected==weight&&corrected<=(b<=2u?b:t));
        else {assert(information==123456&&corrected==999);rejected++;}
        if(b<=2u||count%31u==0)reader(b,n,word,wanted,expected,weight);
        count++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP header: %lu vectors, %lu atomic uncorrectable rejections passed\n",count,rejected);
    printf("EP header reader: %lu aligned/unaligned reads, %lu atomic truncations passed\n",reads,truncations);
    return 0;
}
