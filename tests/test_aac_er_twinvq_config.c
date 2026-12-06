/* Independent ASC bit writer; metadata tests, not ER TwinVQ PCM evidence. */
#include "sauti_aac_twinvq.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t bytes[128];size_t pos; } Writer;
static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
static unsigned long cases,cuts,rejections;
static void put(Writer *w,unsigned width,unsigned value){
    assert(width<=24u&&w->pos+width<=sizeof w->bytes*8u);
    for(unsigned i=width;i>0;i--,w->pos++){
        uint8_t mask=(uint8_t)(1u<<(7u-w->pos%8u));
        w->bytes[w->pos/8u]=(uint8_t)((w->bytes[w->pos/8u]&~mask)|(((value>>(i-1u))&1u)?mask:0u));
    }
}
static void replace(Writer *w,size_t at,unsigned width,unsigned value){
    size_t saved=w->pos;w->pos=at;put(w,width,value);w->pos=saved;
}
static Writer asc(unsigned index,unsigned explicit_rate,unsigned channels,unsigned small,
    unsigned ext,unsigned ep,unsigned offset){
    Writer w={{0},0};put(&w,offset,0x55);put(&w,5,21);put(&w,4,explicit_rate?15u:index);
    if(explicit_rate)put(&w,24,rates[index]);
    put(&w,4,channels);put(&w,1,small);put(&w,1,0);put(&w,1,ext);
    if(ext)put(&w,1,0); /* AOT 21: extensionFlag3, no AAC resilience flags. */
    put(&w,2,ep);
    if(ep>=2u){
        unsigned mode=index%3u,frames=1u+index%7u;
        put(&w,8,1);put(&w,2,mode);put(&w,3,1);put(&w,3,frames);
        put(&w,6,1);put(&w,3,0);
        if(frames!=1u)put(&w,1,1);
        put(&w,2,0);put(&w,1,1);
        if(mode==2u)put(&w,2,2);
        put(&w,1,0);put(&w,16,24);put(&w,5,8);put(&w,5,5);
        put(&w,1,0);put(&w,1,index%2u);
        if(index%2u){put(&w,5,8);put(&w,5,5);}
        if(ep==3u)put(&w,1,1);
    }
    return w;
}
static void failure(const Writer *w,size_t offset,size_t bits,int expected){
    SautiAacTwinVqErConfig out,before;memset(&out,0xa5,sizeof out);before=out;
    size_t pos=offset;
    int status=sauti_aac_twinvq_er_asc_parse(w->bytes,bits,&pos,&out);
    if(status!=expected){fprintf(stderr,"case %lu failure %lu offset %zu bits %zu: got %d expected %d\n",cases,rejections,offset,bits,status,expected);assert(status==expected);}
    assert(pos==offset&&!memcmp(&out,&before,sizeof out));rejections++;
}
int main(void){
    for(unsigned index=0;index<13u;index++)for(unsigned explicit_rate=0;explicit_rate<2u;explicit_rate++)
    for(unsigned channels=1;channels<=2u;channels++)for(unsigned small=0;small<2u;small++)
    for(unsigned ext=0;ext<2u;ext++)for(unsigned ep=0;ep<4u;ep++)for(unsigned offset=0;offset<8u;offset++){
        Writer w=asc(index,explicit_rate,channels,small,ext,ep,offset);
        SautiAacTwinVqErConfig c;size_t pos=offset,end=w.pos;
        put(&w,8,0xff); /* Caller-owned following data must not be consumed. */
        assert(sauti_aac_twinvq_er_asc_parse(w.bytes,w.pos,&pos,&c)==1);
        assert(pos==end&&c.bits==end&&c.start_bit==offset);
        assert(c.rate_index==index&&c.sample_rate==rates[index]&&c.channels==channels);
        assert(c.frame_samples==(small?960u:1024u)&&c.extension==ext&&c.ep_config==ep);
        assert(c.core_bits==offset+18u+24u*explicit_rate+ext&&c.direct_mapping==(ep==3u));
        if(ep>=2u){
            assert(c.protection.start_bit==c.core_bits&&c.protection.set_count==1u&&c.protection.class_count==1u);
            assert(c.protection.interleave==index%3u&&c.protection.concatenated_frames==1u+index%7u);
            assert(c.protection.header_protection==index%2u&&c.protection.bits==end-(ep==3u));
            SautiAacEpConfig parsed;SautiAacEpSet set;SautiAacEpClass cl;size_t at=c.core_bits;
            assert(sauti_aac_ep_config_parse(w.bytes,end,&at,&parsed,&set,1,&cl,1));
            assert(at==c.protection.bits&&cl.length==24u&&cl.rate==8u&&cl.crc==5u&&cl.termination==1u);
            assert(set.class_count==1u&&set.first_class==0u);
        }else{
            SautiAacEpConfig zero;memset(&zero,0,sizeof zero);
            assert(!memcmp(&c.protection,&zero,sizeof zero)&&c.core_bits==end);
        }
        for(size_t cut=offset;cut<end;cut++){failure(&w,offset,cut,0);cuts++;}
        cases++;
    }
    for(unsigned offset=0;offset<8u;offset++){
        Writer w=asc(4,0,1,0,1,0,offset),bad;
        bad=w;replace(&bad,offset,5,7);failure(&bad,offset,bad.pos,-1);
        bad=w;replace(&bad,offset,5,31);failure(&bad,offset,offset+5u,0);
        failure(&bad,offset,offset+10u,0);failure(&bad,offset,offset+11u,-1);
        for(unsigned i=13;i<=14u;i++){bad=w;replace(&bad,offset+5u,4,i);failure(&bad,offset,bad.pos,0);}
        for(unsigned ch=0;ch<16u;ch++)if(ch!=1u&&ch!=2u){
            bad=w;replace(&bad,offset+9u,4,ch);failure(&bad,offset,bad.pos,ch>=8u?0:-1);
        }
        bad=w;replace(&bad,offset+16u,1,1);failure(&bad,offset,bad.pos,-1);
        bad=w;replace(&bad,offset+14u,1,1);failure(&bad,offset,bad.pos,0);
        /* Complete core dependency is unsupported; an incomplete delay is malformed. */
        bad=w;replace(&bad,offset+14u,1,1);bad.pos=offset+15u;put(&bad,14,511);failure(&bad,offset,bad.pos,-1);
        bad=asc(4,1,1,0,0,0,offset);replace(&bad,offset+9u,24,0);failure(&bad,offset,bad.pos,0);
        replace(&bad,offset+9u,24,12345);failure(&bad,offset,bad.pos,-1);
        bad=asc(4,0,1,0,0,3,offset);replace(&bad,bad.pos-1u,1,0);failure(&bad,offset,bad.pos,-1);
        bad=asc(4,0,1,0,0,2,offset);replace(&bad,offset+18u+8u,2,3);failure(&bad,offset,bad.pos,0);
    }
    Writer w=asc(4,0,1,0,0,0,0);SautiAacTwinVqErConfig out,before;
    memset(&out,0xa5,sizeof out);before=out;size_t pos=0;
    assert(!sauti_aac_twinvq_er_asc_parse(NULL,w.pos,&pos,&out));
    assert(!sauti_aac_twinvq_er_asc_parse(w.bytes,w.pos,NULL,&out));
    assert(!sauti_aac_twinvq_er_asc_parse(w.bytes,w.pos,&pos,NULL));
    assert(pos==0&&!memcmp(&out,&before,sizeof out));
    pos=w.pos+1u;assert(!sauti_aac_twinvq_er_asc_parse(w.bytes,w.pos,&pos,&out));
    assert(pos==w.pos+1u&&!memcmp(&out,&before,sizeof out));
    printf("ER TwinVQ ASC: %lu configurations, %lu bit truncations, %lu atomic failures passed\n",cases,cuts,rejections);
    return 0;
}
