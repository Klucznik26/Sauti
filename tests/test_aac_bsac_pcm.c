#include "sauti_aac_bsac.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned fail_at,calls;
void *__real_calloc(size_t count,size_t size);
void *__wrap_calloc(size_t count,size_t size){if(fail_at&&++calls==fail_at)return NULL;return __real_calloc(count,size);}
static void put(uint8_t *b,size_t *p,unsigned width,unsigned value){
    for(unsigned i=width;i>0;i--,(*p)++){
        uint8_t mask=(uint8_t)(1u<<(7u-*p%8u));
        b[*p/8u]=(uint8_t)((b[*p/8u]&~mask)|((value>>(i-1u))&1u?mask:0u));
    }
}
static void frame(uint8_t *b,unsigned channels,unsigned sequence,unsigned sba,unsigned pns){
    size_t p=0;memset(b,0,64);
    put(b,&p,11,64);put(b,&p,4,0);put(b,&p,1,sba);put(b,&p,6,0);put(b,&p,2,0);
    for(unsigned c=0;c<channels;c++)put(b,&p,8,100);
    put(b,&p,5,31);
    for(unsigned c=0;c<channels;c++){put(b,&p,5,0);put(b,&p,3,0);put(b,&p,3,0);put(b,&p,4,0);}
    put(b,&p,1,0);put(b,&p,2,sequence);put(b,&p,1,sequence%2);put(b,&p,sequence==2?4:6,1);
    if(sequence==2)put(b,&p,7,0x55);
    put(b,&p,1,pns);if(pns)put(b,&p,6,0);
    if(channels==2)put(b,&p,2,pns?0:2);
    for(unsigned c=0;c<channels;c++){put(b,&p,1,0);put(b,&p,1,0);}
}
static int esc_decode(SautiAacBsacState *state,const uint8_t *au,size_t bytes,unsigned target,float *pcm){
    uint8_t storage[6][2047];SautiAacBsacEsc cls[6];size_t pos=0;
    for(unsigned c=0;c<6;c++){
        size_t n=c==5?bytes*8u-pos:1u+2u*c;
        memset(storage[c],0xff,sizeof storage[c]);
        for(size_t b=0;b<n;b++){
            unsigned value=(au[(pos+b)/8u]>>(7u-(pos+b)%8u))&1u;
            uint8_t mask=(uint8_t)(1u<<(7u-b%8u));
            storage[c][b/8u]=(uint8_t)((storage[c][b/8u]&~mask)|(value?mask:0));
        }
        cls[c].data=storage[c];cls[c].bytes=(n+7u)/8u;cls[c].bits=n;pos+=n;
    }
    return sauti_aac_bsac_esc_decode(state,cls,6,target,pcm);
}
static void atomic_case(SautiAacBsacState *state,const uint8_t *b,size_t length,unsigned target,int expected){
    SautiAacBsacState before=*state;float pcm[2048],saved[2048];
    for(unsigned i=0;i<2048;i++)pcm[i]=13.0f;
    memcpy(saved,pcm,sizeof pcm);
    assert(sauti_aac_bsac_decode(state,b,length,target,pcm)==expected);
    assert(!memcmp(state,&before,sizeof before)&&!memcmp(pcm,saved,sizeof pcm));
    if(length>=8u){
        if(fail_at)calls=0;
        assert(esc_decode(state,b,length,target,pcm)==expected);
        assert(!memcmp(state,&before,sizeof before)&&!memcmp(pcm,saved,sizeof pcm));
    }
}
static void correlated_frames(void){
    /* Self-generated arithmetic payloads: stereo_info=3, both noise flags=1.
     * Prefixes found by a deterministic payload search; all remaining bytes 0.
     * ISO 14496-3:2001 4.6.4.3.2 defines modes 0/1/2, with mode 3 reserved. */
    static const uint8_t prefixes[4][17]={
        {0x08,0,0,0x64,0x64,0xf8,0,0,0,0,0x0c,0x0c,0x14,0xe4,0x4a,0x77,0x80},
        {0x08,0,0,0x64,0x64,0xf8,0,0,0,0,0x0c,0x0c,0x15,0xfe,0xbc,0xb0,0x80},
        {0x08,0,0,0x64,0x64,0xf8,0,0,0,0,0x0c,0x0c,0x28,0xa4,0x47,0xbe,0},
        {0x08,0,0,0x64,0x64,0xf8,0,0,0,0,0x0c,0x0c,0x10,0x7d,0xa2,0x61,0x40}
    };
    SautiAacBsacConfig config={0};
    config.rate_index=4;config.sample_rate=44100;config.channels=2;config.frame_samples=1024;
    for(unsigned mode=0;mode<4;mode++){
        SautiAacBsacState state,copy;SautiAacBsacSpectrum q;uint8_t b[64]={0};float pcm[2048],again[2048];uint32_t expected=0;
        memcpy(b,prefixes[mode],sizeof prefixes[mode]);
        assert(sauti_aac_bsac_state_init(&state,&config));
        assert(sauti_aac_bsac_spectrum_decode(&config,b,sizeof b,0,&q)==1);
        assert(q.intensity[0][0]==2&&q.noise[0][0][0]&&q.noise[1][0][0]&&q.noise_mode[0][0]==mode);
        if(mode==3){atomic_case(&state,b,sizeof b,0,-1);continue;}
        for(unsigned frame_index=0;frame_index<3;frame_index++){
            double energy=0,error=0;copy=state;
            assert(sauti_aac_bsac_decode(&state,b,sizeof b,0,pcm)==1);
            assert(esc_decode(&copy,b,sizeof b,0,again)==1);
            assert(!memcmp(&state,&copy,sizeof state)&&!memcmp(pcm,again,sizeof pcm));
            /* First SFB at 44.1 kHz contains four spectral coefficients. */
            for(unsigned i=0;i<(mode?4u:8u);i++)expected=expected*1664525u+1013904223u;
            assert(state.noise_seed==expected);
            double ratio=exp2(0.25*(q.scalefactor[1][0][0]-q.scalefactor[0][0][0]));
            if(mode==2)ratio=-ratio;
            for(unsigned i=0;i<1024;i++){
                double left=pcm[2*i],right=pcm[2*i+1];assert(isfinite(left)&&isfinite(right));
                energy+=right*right;error+=(right-left*ratio)*(right-left*ratio);
            }
            assert(energy>0);
            if(mode)assert(error/energy<1e-12);
        }
        state.channel[0].overlap[0]=NAN;
        atomic_case(&state,b,sizeof b,0,0);
    }
}
int main(void){
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    for(unsigned r=0;r<13;r++)for(unsigned small=0;small<2;small++)for(unsigned ch=1;ch<=2;ch++){
        SautiAacBsacConfig config={0};SautiAacBsacState state,copy,initial;uint8_t b[64];float pcm[2048],again[2048];
        config.rate_index=r;config.sample_rate=rates[r];config.channels=ch;config.frame_samples=small?960:1024;
        assert(sauti_aac_bsac_state_init(&state,&config));initial=state;
        for(unsigned seq=0;seq<4;seq++)for(unsigned sba=0;sba<2;sba++){
            frame(b,ch,seq,sba,0);
            for(unsigned c=0;c<ch;c++)for(unsigned i=0;i<config.frame_samples;i++)state.channel[c].overlap[i]=0.125f;
            copy=state;
            assert(sauti_aac_bsac_decode(&state,b,64,0,pcm)==1);
            assert(esc_decode(&copy,b,64,0,again)==1);
            assert(!memcmp(&state,&copy,sizeof state)&&!memcmp(pcm,again,ch*config.frame_samples*sizeof(float)));
            for(unsigned i=0;i<ch*config.frame_samples;i++)assert(isfinite(pcm[i])&&pcm[i]==0.125f/65536.0f);
            assert(sauti_aac_bsac_state_init(&state,&config)&&!memcmp(&state,&initial,sizeof state));
            assert(sauti_aac_bsac_decode(&state,b,64,0,pcm)==1);
            for(unsigned i=0;i<ch*config.frame_samples;i++)assert(pcm[i]==0.0f);
        }
        frame(b,ch,0,0,0);
        for(unsigned nth=1;nth<=2;nth++){
            calls=0;fail_at=nth;atomic_case(&state,b,64,0,0);fail_at=0;
        }
        for(size_t n=0;n<64;n++)atomic_case(&state,b,n,0,0);
        atomic_case(&state,b,64,15,0);atomic_case(&state,b,64,80,0);
        frame(b,ch,0,1,0);
        assert(sauti_aac_bsac_decode(&state,b,64,0,pcm)==1);
        for(unsigned i=0;i<ch*config.frame_samples;i++)assert(pcm[i]==0.0f);
        for(unsigned sba=0;sba<2;sba++){
            frame(b,ch,0,sba,1);copy=state;
            assert(sauti_aac_bsac_decode(&state,b,64,0,pcm)==1);
            assert(esc_decode(&copy,b,64,0,again)==1);
            assert(!memcmp(&state,&copy,sizeof state)&&!memcmp(pcm,again,ch*config.frame_samples*sizeof(float)));
            assert(state.noise_seed!=initial.noise_seed);
        }
        if(ch==2){
            /* Long-window stereo header: ms_mask_present occupies bits 92/93.
             * Optional M/S disables PNS even with pns_data_present set. */
            state=initial;frame(b,2,0,0,1);b[11]|=4u;
            assert(sauti_aac_bsac_decode(&state,b,64,0,pcm)==1&&state.noise_seed==0);
            for(unsigned i=0;i<ch*config.frame_samples;i++)assert(pcm[i]==0.0f);
        }
        state.channel[0].overlap[0]=NAN;
        frame(b,ch,0,0,0);atomic_case(&state,b,64,0,0);
        frame(b,ch,0,0,1);atomic_case(&state,b,64,0,0);
        frame(b,ch,0,1,1);atomic_case(&state,b,64,0,0);
    }
    correlated_frames();puts("native BSAC PCM: all passed");return 0;
}
