#include "sauti_aac_scalable.h"
#include "sauti_aac_tables.h"
#include <aacdecoder_lib.h>
#include <assert.h>
#include <math.h>
#include <stdio.h>
_Static_assert(sizeof(INT_PCM)==2,"requires 16-bit FDK output");

typedef struct { unsigned pos; unsigned char data[128]; } Writer;
static void put(Writer *w,unsigned n,unsigned value){
    assert(w->pos+n<=sizeof(w->data)*8);
    while(n--){
        w->data[w->pos/8]|=((value>>n)&1u)<<(7-w->pos%8);
        ++w->pos;
    }
}

static int check(unsigned rate,unsigned small,unsigned mode,unsigned tns,unsigned path){
    unsigned channels=mode?2:1, n=small?960:1024;
    UCHAR asc[]={160u+(rate>>1),((rate&1)<<7)|(channels<<3)|(small<<2)|1,0,0};
    unsigned resilient=path>=3;
    if(resilient)asc[2]=0x10;
    UCHAR *ptr=asc;
    UINT len=sizeof asc;
    SautiAacScalableState st;
    SautiAacErScalableConfig cfg;
    assert(sauti_aac_scalable_er_config(asc,len,&cfg,NULL)==1);
    assert(cfg.vcb11==resilient);
    assert(sauti_aac_scalable_init(&st,channels,rate,0));
    HANDLE_AACDECODER dec=aacDecoder_Open(TT_MP4_RAW,1);
    assert(dec);
    /* Disable additional lookahead, no post-hoc shift or gain fit. */
    assert(aacDecoder_SetParam(dec,AAC_CONCEAL_METHOD,0)==AAC_DEC_OK);
    assert(aacDecoder_SetParam(dec,AAC_PCM_LIMITER_ENABLE,0)==AAC_DEC_OK);
    AAC_DECODER_ERROR error=aacDecoder_ConfigRaw(dec,&ptr,&len);
    double signal=0,noise=0,peak=0;
    unsigned frames=path==2?133:resilient?17:8;
    for(unsigned frame=0;frame<frames && !error;frame++){
        Writer w={0};
        static const unsigned sequences[]={0,1,2,2,2,3,0,0};
        unsigned seq=0;
        if(path==1)seq=sequences[frame];
        if(path==2)seq=frame==1?1:frame>=2 && frame<130?2:frame==130?3:0;
        if(path==4)seq=frame==0?1:frame<16?2:3;
        unsigned short_win=seq==2;
        unsigned bands=(path==2 && short_win)?3:1;
        unsigned windows=short_win?8:1,groups=1;
        put(&w,1,0); put(&w,2,seq); put(&w,1,path && (frame&1));
        put(&w,short_win?4:6,bands);
        if(short_win){
            unsigned grouping=path==2?frame-2:frame==2?0:frame==3?0x55:0x7f;
            put(&w,7,grouping);
            for(unsigned i=0;i<7;i++)groups+=!(grouping&(1u<<i));
        }
        if(mode)put(&w,2,mode==2?2:mode==3?1:0);
        if(mode==3)for(unsigned g=0;g<groups*bands;g++)put(&w,1,(frame+g)&1);
        for(unsigned c=0;c<channels;c++){
            unsigned use_tns=(tns>>c)&1u;
            put(&w,1,use_tns); put(&w,1,0);
            put(&w,8,180+(frame%8)-8*c-(bands>1?17:12)*short_win);
            for(unsigned g=0;g<groups;g++){
                if(resilient){
                    unsigned book=(frame+g)%17;
                    put(&w,5,book?15+book:11);
                }else{
                    put(&w,4,1); put(&w,short_win?3:5,bands);
                }
            }
            for(unsigned g=0;g<groups*bands;g++){
                unsigned symbol=60;
                if(path==2 && short_win)symbol=((g+c)&1)?61:59;
                uint32_t code;
                uint8_t bits;
                assert(sauti_aac_standard_codeword(0,symbol,&code,&bits));
                put(&w,bits,code);
            }
            if(use_tns)for(unsigned i=0;i<windows;i++){
                put(&w,short_win?1:2,1); put(&w,1,0);
                put(&w,short_win?4:6,short_win?14:49); put(&w,short_win?3:5,1);
                put(&w,2,0); put(&w,3,2-c);
            }
            for(unsigned i=0;i<windows*bands;i++){
                /* Vary the spectral quads to expose grouped band ordering. */
                unsigned symbol=bands>1?(i*17+frame+c*11)%81:0;
                uint32_t code;
                uint8_t bits;
                if(resilient){
                    assert(sauti_aac_standard_codeword(11,18,&code,&bits));
                    for(unsigned pair=0;pair<2;pair++){
                        put(&w,bits,code); put(&w,2,3);
                    }
                    continue;
                }
                assert(sauti_aac_standard_codeword(1,symbol,&code,&bits));
                put(&w,bits,code);
            }
        }
        float pcm[2048];
        INT_PCM out[2048];
        ptr=w.data;
        UINT valid=len=(w.pos+7)/8;
        assert(sauti_aac_scalable_er_frame(&st,ptr,len,&cfg,pcm,NULL)==1);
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
    fprintf(stderr,"rate=%u n=%u mode=%u tns=%u path=%u error=%x peak=%.4f snr=%.2f\n",
            rate,n,mode,tns,path,error,peak,10*log10(signal/noise));
    return error || signal<=0 || peak>3 || noise>signal*1e-7;
}
int main(void){
    int failed=0;
    for(unsigned path=0;path<5;path++)for(unsigned r=3;r<=4;r++)for(unsigned s=0;s<2;s++)
        for(unsigned m=0;m<4;m++)for(unsigned t=0;t<(m?4u:2u);t++)failed+=check(r,s,m,t,path);
    return failed!=0;
}
