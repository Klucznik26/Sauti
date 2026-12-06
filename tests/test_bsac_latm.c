#include "sauti_aac_latm.h"
#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t bytes[8192];size_t bits; } Writer;
static void put(Writer *w,unsigned width,unsigned value){
    assert(w->bits+width<=sizeof w->bytes*8u);
    for(unsigned i=width;i;i--,w->bits++)if((value>>(i-1u))&1u)w->bytes[w->bits/8u]|=(uint8_t)(0x80u>>(w->bits%8u));
}
static Writer asc(unsigned rate,unsigned small,unsigned channels,unsigned extension,unsigned explicit_rate,unsigned ep){
    Writer w={{0},0};put(&w,5,22);put(&w,4,explicit_rate?15:rate);
    if(explicit_rate)put(&w,24,44100);
    put(&w,4,channels);put(&w,1,small);put(&w,1,0);put(&w,1,extension);
    if(extension){put(&w,5,3);put(&w,11,321);put(&w,1,0);}
    put(&w,2,ep);return w;
}
static Writer element_impl(const Writer *a,unsigned version,unsigned frames,unsigned same,unsigned fill,unsigned asc_short,unsigned fixed_size){
    Writer w={{0},0};put(&w,1,same);
    if(!same){
        put(&w,1,version);if(version){put(&w,1,0);put(&w,2,0);put(&w,8,0);}
        put(&w,1,1);put(&w,6,frames-1u);put(&w,4,0);put(&w,3,0);
        if(version){put(&w,2,0);put(&w,8,(unsigned)a->bits+fill-asc_short);}
        for(size_t i=0;i<a->bits;i++)put(&w,1,(a->bytes[i/8u]>>(7u-i%8u))&1u);
        for(unsigned i=0;i<fill;i++)put(&w,1,1);
        put(&w,3,fixed_size?1:0);
        if(fixed_size){assert(fixed_size>=20&&fixed_size<=531);put(&w,9,fixed_size-20);}
        else put(&w,8,255);
        put(&w,1,0);put(&w,1,0);
    }
    for(unsigned f=0;f<frames;f++){
        if(!fixed_size)put(&w,8,2);
        unsigned size=fixed_size?fixed_size:2;
        for(unsigned i=0;i<size;i++)put(&w,8,i==0?0x80u+f:i==1?0x31:(i+f)&255u);
    }
    return w;
}
static Writer element(const Writer *a,unsigned version,unsigned frames,unsigned same,unsigned fill,unsigned asc_short){
    return element_impl(a,version,frames,same,fill,asc_short,0);
}
static int convert(SautiAacLatmState *st,const Writer *w,uint8_t *out,uint16_t *lens,unsigned *n){
    return sauti_aac_latm_convert_element(st,w->bytes,(w->bits+7u)/8u,out,1024,lens,64,n);
}
static void verify_asc(const SautiAacLatmState *st,const Writer *a){
    const uint8_t *bytes=NULL;size_t size=0;SautiAacBsacConfig c;
    assert(sauti_aac_latm_bsac_asc(st,&bytes,&size)&&size==(a->bits+7u)/8u);
    assert(!memcmp(bytes,a->bytes,size));
    assert(sauti_aac_bsac_asc_parse(bytes,size,&c)==1&&c.bits==a->bits);
}
static void fixed_frames(void){
    static const unsigned sizes[]={20,64,255,256,531},groups[]={1,2,64};unsigned cases=0;
    for(unsigned version=0;version<2;version++)for(unsigned small=0;small<2;small++)for(unsigned ch=1;ch<=2;ch++)
    for(unsigned ext=0;ext<2;ext++)for(unsigned j=0;j<5;j++)for(unsigned k=0;k<3;k++){
        unsigned size=sizes[j],frames=groups[k],n;uint8_t out[8192];uint16_t lens[64];SautiAacLatmState st,before;
        if(size*frames>8000)continue;
        Writer a=asc(3,small,ch,ext,0,0),w=element_impl(&a,version,frames,0,version?5:0,0,size);
        sauti_aac_latm_state_init(&st);
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,sizeof out,lens,64,&n)==1&&n==frames);
        verify_asc(&st,&a);
        for(unsigned f=0;f<frames;f++){
            assert(lens[f]==size+7&&out[f*(size+7)+6]==0x60);
            for(unsigned i=0;i<size;i++)assert(out[f*(size+7)+7+i]==(uint8_t)(i==0?0x80u+f:i==1?0x31:(i+f)&255u));
        }
        before=st;
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,sizeof out,lens,64,&n)==1&&!memcmp(&st,&before,sizeof st));
        w=element_impl(&a,version,frames,1,0,0,size);
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,sizeof out,lens,64,&n)==1&&n==frames);
        /* Fixed length is part of the stream configuration, even when ASC is unchanged. */
        unsigned other=size==531?20:size+1;
        w=element_impl(&a,version,1,0,version?5:0,0,other);before=st;
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,sizeof out,lens,64,&n)==-2&&!memcmp(&st,&before,sizeof st));
        w=element(&a,version,frames,0,version?5:0,0);
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,sizeof out,lens,64,&n)==-2&&!memcmp(&st,&before,sizeof st));
        /* Payload truncation and insufficient output/lens capacities never succeed. */
        w=element_impl(&a,version,frames,1,0,0,size);
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u-1,out,sizeof out,lens,64,&n)==-1&&!n);
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,size+6,lens,64,&n)==-1&&!n);
        assert(sauti_aac_latm_convert_element(&st,w.bytes,(w.bits+7u)/8u,out,sizeof out,lens,frames-1,&n)==-1&&!n);
        cases++;
    }
    printf("BSAC fixed LATM: %u configurations, 20..531 bytes, reuse, changes and truncations passed\n",cases);
}
int main(void){
    fixed_frames();
    unsigned cases=0;
    for(unsigned rate=0;rate<13;rate++)for(unsigned small=0;small<2;small++)for(unsigned ch=1;ch<=2;ch++)
    for(unsigned version=0;version<2;version++)for(unsigned extension=0;extension<2;extension++)for(unsigned grouping=0;grouping<3;grouping++){
        static const unsigned groups[3]={1,2,64};unsigned frames=groups[grouping],n=0;
        uint8_t out[1024];uint16_t lens[64];SautiAacLatmState st,before;
        Writer a=asc(rate,small,ch,extension,0,0),w=element(&a,version,frames,0,version?5:0,0);
        sauti_aac_latm_state_init(&st);
        assert(convert(&st,&w,out,lens,&n)==1&&n==frames);verify_asc(&st,&a);
        for(unsigned f=0;f<frames;f++){
            assert(lens[f]==9&&out[f*9u]==255&&out[f*9u+1]==0xf3&&out[f*9u+6]==0x60);
            assert(((out[f*9u+2]>>2)&15u)==rate&&((out[f*9u+3]>>4)&1u)==small);
            assert(out[f*9u+7]==0x80u+f&&out[f*9u+8]==0x31);
        }
        before=st;assert(convert(&st,&w,out,lens,&n)==1&&!memcmp(&st,&before,sizeof st));
        w=element(&a,version,frames,1,0,0);
        assert(convert(&st,&w,out,lens,&n)==1&&n==frames);verify_asc(&st,&a);
        if(extension){
            Writer changed=a;changed.bytes[3]^=0x40; /* layer_length only: same rate, channels and frame size */
            w=element(&changed,version,frames,0,version?5:0,0);before=st;
            assert(convert(&st,&w,out,lens,&n)==-2&&!memcmp(&st,&before,sizeof st));
        }
        /* A bit-identical canonical configuration must survive reuse. */
        a.bytes[1]^=4;w=element(&a,version,frames,0,version?5:0,0);before=st;
        assert(convert(&st,&w,out,lens,&n)==-2&&!memcmp(&st,&before,sizeof st));cases++;
    }
    for(unsigned version=0;version<2;version++)for(unsigned extension=0;extension<2;extension++){
        SautiAacLatmState st;uint8_t out[1024];uint16_t lens[64];unsigned n;
        Writer a=asc(4,1,2,extension,1,0),w=element(&a,version,1,0,0,0);
        sauti_aac_latm_state_init(&st);assert(convert(&st,&w,out,lens,&n)==1);verify_asc(&st,&a);
    }
    for(unsigned bad=0;bad<3;bad++){
        SautiAacLatmState st;uint8_t out[1024];uint16_t lens[64];unsigned n;const uint8_t *data;size_t size;
        Writer a=asc(4,0,bad==0?3:2,0,0,bad==1?1:0),w=element(&a,1,1,0,0,bad==2?1:0);
        sauti_aac_latm_state_init(&st);assert(convert(&st,&w,out,lens,&n)==0);
        assert(!sauti_aac_latm_bsac_asc(&st,&data,&size));
    }
    {Writer a=asc(4,0,1,0,0,0),w=element(&a,0,1,0,0,0);SautiAacLatmState st;uint8_t stream[2051],*adts=NULL;size_t length;SautiAacLatmInfo info;
     length=(w.bits+7u)/8u;stream[0]=0x56;stream[1]=(uint8_t)(0xe0|(length>>8));stream[2]=(uint8_t)length;memcpy(stream+3,w.bytes,length);
     assert(!sauti_aac_latm_to_adts(stream,length+3,&adts,&length,&info)&&!adts);
     sauti_aac_latm_state_init(&st);assert(!sauti_aac_latm_bsac_asc(&st,(const uint8_t **)&adts,&length));}
    printf("BSAC LATM: %u configurations, exact ASC bits, 1/2/64 subframes, reuse and rejection passed\n",cases);return 0;
}
