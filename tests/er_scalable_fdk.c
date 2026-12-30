#include "sauti_aac_scalable.h"
#include <aacdecoder_lib.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
_Static_assert(sizeof(INT_PCM)==2,"requires 16-bit FDK output");

typedef struct { unsigned pos; unsigned char data[64]; } Writer;
static void put(Writer *w,unsigned n,unsigned value){
    assert(w->pos+n<=sizeof(w->data)*8);
    while(n--){
        w->data[w->pos/8]|=((value>>n)&1u)<<(7-w->pos%8);
        ++w->pos;
    }
}

static int check(unsigned rate,unsigned small,unsigned mode,unsigned tns){
    unsigned channels=mode?2:1, n=small?960:1024;
    UCHAR asc[]={160u+(rate>>1),((rate&1)<<7)|(channels<<3)|(small<<2)|1,0,0};
    UCHAR *ptr=asc;
    UINT len=sizeof asc;
    SautiAacScalableState st;
    SautiAacScalableConfig cfg;
    assert(sauti_aac_scalable_er_asc_parse(asc,len,&cfg,NULL)==1);
    assert(sauti_aac_scalable_init(&st,channels,rate,0));
    HANDLE_AACDECODER dec=aacDecoder_Open(TT_MP4_RAW,1);
    assert(dec);
    /* Disable additional lookahead, no post-hoc shift or gain fit. */
    assert(aacDecoder_SetParam(dec,AAC_CONCEAL_METHOD,0)==AAC_DEC_OK);
    assert(aacDecoder_SetParam(dec,AAC_PCM_LIMITER_ENABLE,0)==AAC_DEC_OK);
    AAC_DECODER_ERROR error=aacDecoder_ConfigRaw(dec,&ptr,&len);
    double signal=0,noise=0,peak=0;
    for(unsigned frame=0;frame<8 && !error;frame++){
        Writer w={0};
        put(&w,10,1); /* long sine window, one band */
        if(mode)put(&w,2,mode==2?2:mode==3?1:0);
        if(mode==3)put(&w,1,frame&1);
        for(unsigned c=0;c<channels;c++){
            unsigned use_tns=(tns>>c)&1u;
            put(&w,1,use_tns); put(&w,1,0);
            put(&w,8,180+frame-8*c);
            put(&w,4,1); put(&w,5,1); put(&w,1,0);
            if(use_tns){
                put(&w,2,1); put(&w,1,0); put(&w,6,49); put(&w,5,1);
                put(&w,2,0); put(&w,3,2-c);
            }
            put(&w,11,0x7f8);
        }
        float pcm[2048];
        INT_PCM out[2048];
        ptr=w.data;
        UINT valid=len=(w.pos+7)/8;
        assert(sauti_aac_scalable_er_decode(&st,ptr,len,&cfg,pcm,NULL)==1);
        error=aacDecoder_Fill(dec,&ptr,&len,&valid);
        if(error)break;
        assert(!valid);
        error=aacDecoder_DecodeFrame(dec,out,2048,0);
        if(error)break;
        CStreamInfo *info=aacDecoder_GetStreamInfo(dec);
        assert(info->sampleRate==(rate==3?48000:44100));
        assert(info->aot==20 && info->numChannels==(int)channels && info->frameSize==(int)n);
        for(unsigned i=0;i<n;i++)for(unsigned c=0;c<channels;c++){
            double x=pcm[c*n+i]*32768.0,y=out[i*channels+c],delta=x-y;
            assert(isfinite(x) && fabs(x)<32767);
            signal+=y*y;noise+=delta*delta;
            if(fabs(delta)>peak)peak=fabs(delta);
        }
    }
    aacDecoder_Close(dec);
    fprintf(stderr,"rate=%u n=%u mode=%u tns=%u error=%x peak=%.4f snr=%.2f\n",
            rate,n,mode,tns,error,peak,10*log10(signal/noise));
    return error || signal<=0 || peak>3 || noise>signal*1e-7;
}
int main(void){
    int failed=0;
    for(unsigned r=3;r<=4;r++)for(unsigned s=0;s<2;s++)
        for(unsigned m=0;m<4;m++)for(unsigned t=0;t<(m?4u:2u);t++)failed+=check(r,s,m,t);
    return failed!=0;
}
