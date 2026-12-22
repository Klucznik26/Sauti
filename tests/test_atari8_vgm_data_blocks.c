#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vgm_extra_fixture.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);exit(1);}}while(0)
static size_t insert(uint8_t *dst,const uint8_t *src,size_t size,size_t at,unsigned type,unsigned length,bool second)
{
    memcpy(dst,src,at);dst[at]=0x67;dst[at+1]=0x66;dst[at+2]=(uint8_t)type;
    vgm_x32(dst+at+3,length|(second?0x80000000u:0));
    /* Include every byte, especially write/wait/EOF/another-block markers. */
    for(unsigned i=0;i<length;++i)dst[at+7+i]=(uint8_t)i;
    memcpy(dst+at+7+length,src+at,size-at);
    size_t result=size+7+length;vgm_x32(dst+4,(uint32_t)result-4);
    unsigned loop=src[0x1c]|(unsigned)src[0x1d]<<8|(unsigned)src[0x1e]<<16|(unsigned)src[0x1f]<<24;
    if(loop&&at<loop+0x1cu)vgm_x32(dst+0x1c,loop+7+length);
    return result;
}
static void metadata(void)
{
    uint8_t base[1024],data[2048];size_t size=vgm_extra_fixture(base,1789772,1773447,128,128);
    const unsigned versions[]={0x161,0x170,0x171},lengths[]={0,1,7,256};
    const size_t positions[]={256,268,269,size-1};
    unsigned cases=0;
    for(unsigned v=0;v<3;++v){
        vgm_x32(base+8,versions[v]);
        if(versions[v]==0x161){memset(base+0xbc,0,256-0xbc);}
        else size=vgm_extra_fixture(base,1789772,1773447,128,128),vgm_x32(base+8,versions[v]);
        Atari8VgmInfo old;CHECK(atari8_vgm_parse(base,size,&old)==ATARI8_VGM_OK);
        for(unsigned type=0;type<256;++type)for(unsigned l=0;l<4;++l)for(unsigned flag=0;flag<2;++flag)for(unsigned at=0;at<4;++at){
            size_t n=insert(data,base,size,positions[at],type,lengths[l],flag!=0);Atari8VgmInfo info;
            CHECK(atari8_vgm_parse(data,n,&info)==ATARI8_VGM_OK);
            CHECK(info.ticks==old.ticks&&info.loop_ticks==old.loop_ticks&&info.commands==old.commands+1);
            CHECK(info.loop_commands==old.loop_commands+(positions[at]>=old.loop?1u:0u));++cases;
        }
    }
    printf("PASS: VGM opaque blocks: %u version/type/length/chip-flag/placement profiles; payload markers never execute\n",cases);
}
static void malformed(void)
{
    uint8_t base[1024],data[2048];size_t size=vgm_extra_fixture(base,1789772,1773447,128,128);
    size_t n=insert(data,base,size,256,0xfe,256,true);
    for(unsigned offset=1;offset<263;++offset){
        Atari8VgmInfo out,before;memset(&out,0xa5,sizeof out);before=out;
        vgm_x32(data+0x1c,256+offset-0x1c);
        CHECK(atari8_vgm_parse(data,n,&out)==ATARI8_VGM_BAD_FORMAT&&!memcmp(&out,&before,sizeof out));
    }
    for(unsigned prefix=0;prefix<263;++prefix){
        n=insert(data,base,size,256,0xfe,256,true);vgm_x32(data+4,256+prefix-4);
        Atari8Vgm s,before;memset(&s,0x5a,sizeof s);before=s;
        CHECK(atari8_vgm_open(&s,data,256+prefix,44100)==ATARI8_VGM_BAD_FORMAT&&!memcmp(&s,&before,sizeof s));
    }
    n=insert(data,base,size,256,0xfe,256,true);data[257]=0;
    Atari8VgmInfo info;CHECK(atari8_vgm_parse(data,n,&info)==ATARI8_VGM_BAD_FORMAT);
    n=insert(data,base,size,256,0xfe,256,true);vgm_x32(data+259,0xffffffffu);
    CHECK(atari8_vgm_parse(data,n,&info)==ATARI8_VGM_BAD_FORMAT);
    printf("PASS: VGM data block bounds: 262 interior loop pointers, 263 truncated envelopes/payloads, bad marker and oversized length; atomic errors\n");
}
static void playback(void)
{
    const uint32_t rates[]={8000,44100,48000};unsigned cases=0;
    for(unsigned separate=0;separate<2;++separate)for(unsigned rate=0;rate<3;++rate)for(unsigned at=0;at<4;++at){
        uint8_t base[1024],data[2048];size_t size=vgm_extra_fixture(base,1789772,separate?1773447:1789772,128,128);
        const size_t positions[]={256,268,269,size-1};size_t n=insert(data,base,size,positions[at],0xfe,256,true);
        Atari8Vgm a,b;CHECK(atari8_vgm_open(&a,base,size,rates[rate])==ATARI8_VGM_OK);
        CHECK(atari8_vgm_open(&b,data,n,rates[rate])==ATARI8_VGM_OK);
        CHECK(a.separate==(separate!=0)&&b.separate==a.separate);
        CHECK(atari8_vgm_set_loops(&a,2)==ATARI8_VGM_OK&&atari8_vgm_set_loops(&b,2)==ATARI8_VGM_OK);
        uint64_t frames=0;int16_t x[2],y[2];
        while(atari8_vgm_next(&a,x)==ATARI8_VGM_OK){CHECK(atari8_vgm_next(&b,y)==ATARI8_VGM_OK&&!memcmp(x,y,sizeof x));++frames;}
        CHECK(frames==a.length&&frames==b.length&&atari8_vgm_next(&b,y)==ATARI8_VGM_EOF);
        const uint64_t targets[]={0,17,frames-1,frames};
        for(unsigned i=0;i<4;++i){
            CHECK(atari8_vgm_seek(&a,targets[i])==ATARI8_VGM_OK&&atari8_vgm_seek(&b,targets[i])==ATARI8_VGM_OK);
            Atari8VgmResult ra=atari8_vgm_next(&a,x),rb=atari8_vgm_next(&b,y);CHECK(ra==rb&&(ra==ATARI8_VGM_EOF||!memcmp(x,y,sizeof x)));
        }
        CHECK(atari8_vgm_seek(&a,0)==ATARI8_VGM_OK&&atari8_vgm_seek(&b,0)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_set_infinite(&a)==ATARI8_VGM_OK&&atari8_vgm_set_infinite(&b)==ATARI8_VGM_OK);
        for(uint64_t i=0;i<frames+37;++i)CHECK(atari8_vgm_next(&a,x)==ATARI8_VGM_OK&&atari8_vgm_next(&b,y)==ATARI8_VGM_OK&&!memcmp(x,y,sizeof x));
        ++cases;
    }
    printf("PASS: VGM opaque block playback: %u shared/separate-clock rate/placement profiles, finite/infinite loops, exact PCM, seek/reset/EOF\n",cases);
}
int main(void){metadata();malformed();playback();return 0;}
