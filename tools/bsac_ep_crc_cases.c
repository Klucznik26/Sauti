/* Test-only batch consumer of independent polynomial-division vectors. */
#include "sauti_aac_ep.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static int same(SautiAacEpCrc a,SautiAacEpCrc b){return a.width==b.width&&a.remainder==b.remainder;}
static void invalid(void){
    const unsigned dynamic[8]={0,6,8,10,12,14,16,32};
    for(unsigned escape=0;escape<3;escape++)for(unsigned selector=0;selector<256;selector++){
        unsigned width=999;int ok=sauti_aac_ep_crc_width(escape,selector,&width);
        if(escape>1u||selector>(escape?7u:18u))assert(!ok&&width==999);
        else assert(ok&&width==(escape?dynamic[selector]:selector<=16?selector:selector==17?24u:32u));
    }
    assert(!sauti_aac_ep_crc_width(0,0,NULL));
    uint8_t data[64]={0};
    for(unsigned width=0;width<48;width++){
        SautiAacEpCrc c={999,123},before=c;
        int ok=sauti_aac_ep_crc_init(&c,width);
        if(width>16&&width!=24&&width!=32){assert(!ok&&same(c,before));continue;}
        assert(ok&&c.width==width&&!c.remainder);
        before=c;assert(sauti_aac_ep_crc_update(&c,NULL,0,0,0)&&same(c,before));
        assert(!sauti_aac_ep_crc_update(&c,NULL,8,0,1)&&same(c,before));
        assert(!sauti_aac_ep_crc_update(&c,data,8,9,0)&&same(c,before));
        assert(!sauti_aac_ep_crc_update(&c,data,8,1,8)&&same(c,before));
        assert(!sauti_aac_ep_crc_update(&c,data,8,0,SIZE_MAX)&&same(c,before));
        assert(!sauti_aac_ep_crc_update(&c,data,8,SIZE_MAX,1)&&same(c,before));
        if(width<32){c.remainder=UINT32_C(1)<<width;before=c;
            assert(!sauti_aac_ep_crc_update(&c,data,8,0,8)&&same(c,before));}
    }
    assert(!sauti_aac_ep_crc_init(NULL,8)&&!sauti_aac_ep_crc_update(NULL,NULL,0,0,0));
    SautiAacEpCrc bad={33,0},before=bad;
    assert(!sauti_aac_ep_crc_update(&bad,data,8,0,8)&&same(bad,before));
    int valid=77;
    assert(!sauti_aac_ep_crc_verify(NULL,32,0,0,32,&valid)&&valid==77);
    assert(!sauti_aac_ep_crc_verify(data,512,0,0,17,&valid)&&valid==77);
    assert(!sauti_aac_ep_crc_verify(data,8,0,SIZE_MAX,8,&valid)&&valid==77);
    assert(!sauti_aac_ep_crc_verify(data,8,SIZE_MAX,0,8,&valid)&&valid==77);
    assert(!sauti_aac_ep_crc_verify(data,8,0,0,8,NULL));
    assert(sauti_aac_ep_crc_verify(NULL,0,0,0,0,&valid)&&valid==1);
}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);invalid();
    unsigned long cases=0,flips=0,truncations=0,splits=0;
    uint8_t h[24];size_t got;
    while((got=fread(h,1,sizeof h,f))!=0){
        assert(got==sizeof h);
        unsigned width=be32(h);size_t start=be32(h+4),length=be32(h+8),bits=be32(h+12),bytes=be32(h+20);
        uint32_t expected=be32(h+16);assert(bytes==(bits+7u)/8u&&bytes<1000000u);
        uint8_t *data=malloc(bytes+1);assert(data&&fread(data,1,bytes,f)==bytes);
        SautiAacEpCrc c;assert(sauti_aac_ep_crc_init(&c,width));
        assert(sauti_aac_ep_crc_update(&c,data,bits,start,length)&&c.remainder==expected);
        int valid=77;assert(sauti_aac_ep_crc_verify(data,bits,start,length,width,&valid)&&valid==1);
        SautiAacEpCrc all;assert(sauti_aac_ep_crc_init(&all,width));
        /* Undo transmission inversion before checking the zero syndrome. */
        for(unsigned i=0;i<width;i++){size_t bit=start+length+i;data[bit/8u]^=(uint8_t)(1u<<(7u-bit%8u));}
        if(width){valid=77;assert(sauti_aac_ep_crc_verify(data,bits,start,length,width,&valid)&&valid==0);}
        assert(sauti_aac_ep_crc_update(&all,data,bits,start,length+width)&&!all.remainder);
        for(unsigned i=0;i<width;i++){size_t bit=start+length+i;data[bit/8u]^=(uint8_t)(1u<<(7u-bit%8u));}
        for(size_t limit=0;limit<start+length+width;limit++){
            valid=77;assert(!sauti_aac_ep_crc_verify(data,limit,start,length,width,&valid)&&valid==77);truncations++;
        }
        if(length<=64u)for(size_t split=0;split<=length;split++){
            SautiAacEpCrc stream;assert(sauti_aac_ep_crc_init(&stream,width));
            assert(sauti_aac_ep_crc_update(&stream,data,bits,start,split));
            SautiAacEpCrc saved=stream;
            assert(sauti_aac_ep_crc_update(&stream,NULL,0,0,0)&&same(stream,saved));
            assert(sauti_aac_ep_crc_update(&stream,data,bits,start+split,length-split)&&same(stream,c));splits++;
        }
        SautiAacEpCrc stream;assert(sauti_aac_ep_crc_init(&stream,width));
        for(size_t used=0;used<length;){
            size_t take=1u+(used*17u+width)%137u;if(take>length-used)take=length-used;
            assert(sauti_aac_ep_crc_update(&stream,data,bits,start+used,take));used+=take;
        }
        assert(same(stream,c));
        size_t block=length+width;
        if(width)for(size_t trial=0;trial<(block<=160u?block:9u);trial++){
            size_t bit=start+(block<=160u?trial:trial*(block-1u)/8u);
            data[bit/8u]^=(uint8_t)(1u<<(7u-bit%8u));valid=77;
            assert(sauti_aac_ep_crc_verify(data,bits,start,length,width,&valid)&&valid==0);
            data[bit/8u]^=(uint8_t)(1u<<(7u-bit%8u));flips++;
        }
        free(data);cases++;
    }
    assert(!ferror(f));fclose(f);
    printf("EP CRC: %lu vectors, %lu single-bit errors, %lu atomic truncations, %lu split updates passed\n",cases,flips,truncations,splits);return 0;
}
