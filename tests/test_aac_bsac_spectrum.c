#include "sauti_aac_bsac.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned fail_alloc;
void *__real_calloc(size_t count,size_t size);
void *__wrap_calloc(size_t count,size_t size) {
    if (fail_alloc) { fail_alloc=0; return NULL; }
    return __real_calloc(count,size);
}
typedef struct { uint8_t bytes[128];size_t pos; } Writer;
static void put(Writer *w,unsigned width,unsigned value) {
    for (unsigned i=width;i>0;i--) {
        uint8_t mask=(uint8_t)(1u<<(7u-w->pos%8u));
        w->bytes[w->pos/8u]=(uint8_t)((w->bytes[w->pos/8u]&~mask)|((value>>(i-1u))&1u?mask:0u));
        w->pos++;
    }
}
static Writer frame(unsigned channels,unsigned sequence,unsigned bands,unsigned stereo,unsigned sba,unsigned noise) {
    Writer w={{0},0};
    put(&w,11,64);put(&w,4,0);put(&w,1,sba);put(&w,6,0);put(&w,2,0);
    for(unsigned ch=0;ch<channels;ch++)put(&w,8,100);
    put(&w,5,31);
    for(unsigned ch=0;ch<channels;ch++){put(&w,5,0);put(&w,3,0);put(&w,3,0);put(&w,4,0);}
    put(&w,1,0);put(&w,2,sequence);put(&w,1,0);put(&w,sequence==2?4:6,bands);
    if(sequence==2)put(&w,7,0x55);
    put(&w,1,noise);if(noise)put(&w,6,0);
    if(channels==2)put(&w,2,stereo);
    for(unsigned ch=0;ch<channels;ch++){put(&w,1,0);put(&w,1,0);}
    return w;
}
static void quiet(void) {
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    for(unsigned rate=0;rate<13;rate++)for(unsigned small=0;small<2;small++)
    for(unsigned channels=1;channels<=2;channels++)for(unsigned sequence=0;sequence<4;sequence++)
    for(unsigned bands=0;bands<2;bands++)for(unsigned stereo=0;stereo<4;stereo++)
    for(unsigned noise=0;noise<2;noise++)for(unsigned sba=0;sba<2;sba++) {
        SautiAacBsacConfig c={0};SautiAacBsacSpectrum out;
        Writer w=frame(channels,sequence,bands,stereo,sba,noise);
        c.rate_index=rate;c.sample_rate=rates[rate];c.channels=channels;c.frame_samples=small?960:1024;
        assert(sauti_aac_bsac_spectrum_decode(&c,w.bytes,64,0,&out)==1);
        assert(out.channels==channels&&out.frame_samples==c.frame_samples);
        for(unsigned ch=0;ch<2;ch++)for(unsigned i=0;i<1024;i++)assert(out.quantized[ch][i]==0);
        if(bands) {
            unsigned noisy=noise&&(channels==1||stereo==0||stereo==3);
            assert(out.noise[0][0][0]==noisy && out.scalefactor[0][0][0]==(noisy?511:100));
            if(channels==2)assert(out.scalefactor[1][0][0]==(noisy?511:stereo==3?0:100));
        }
    }
}
static void failures(void) {
    SautiAacBsacConfig c={0};SautiAacBsacSpectrum out,before;
    Writer w=frame(1,0,1,0,0,0);
    c.rate_index=4;c.sample_rate=44100;c.channels=1;c.frame_samples=1024;
    memset(&out,0xa5,sizeof out);before=out;
    fail_alloc=1;
    assert(sauti_aac_bsac_spectrum_decode(&c,w.bytes,64,0,&out)==0&&!fail_alloc&&!memcmp(&out,&before,sizeof out));
    for(size_t n=0;n<64;n++)assert(sauti_aac_bsac_spectrum_decode(&c,w.bytes,n,0,&out)==0&&!memcmp(&out,&before,sizeof out));
    assert(sauti_aac_bsac_spectrum_decode(&c,w.bytes,64,15,&out)==0&&!memcmp(&out,&before,sizeof out));
    assert(sauti_aac_bsac_spectrum_decode(&c,w.bytes,64,80,&out)==0&&!memcmp(&out,&before,sizeof out));
    assert(sauti_aac_bsac_spectrum_decode(NULL,w.bytes,64,0,&out)==0&&!memcmp(&out,&before,sizeof out));
    w=frame(1,0,1,0,1,0);fail_alloc=1;
    assert(!sauti_aac_bsac_spectrum_decode(&c,w.bytes,64,0,&out)&&!fail_alloc&&!memcmp(&out,&before,sizeof out));
    for(size_t n=0;n<64;n++)assert(!sauti_aac_bsac_spectrum_decode(&c,w.bytes,n,0,&out)&&!memcmp(&out,&before,sizeof out));
}
static void many_segments(void){
    SautiAacBsacConfig c={0};SautiAacBsacHeader h;SautiAacBsacPlan p;SautiAacBsacSpectrum out;
    Writer w=frame(2,0,40,0,1,0);
    /* Exercise more contexts than the old VM's unsafe 64-element array. */
    w.pos=16;put(&w,6,63);
    c.rate_index=12;c.sample_rate=7350;c.channels=2;c.frame_samples=1024;
    assert(sauti_aac_bsac_header_parse(&c,w.bytes,64,&h)==1);
    assert(sauti_aac_bsac_plan(&c,&h,0,&p)&&p.layer_count>64);
    assert(sauti_aac_bsac_spectrum_decode(&c,w.bytes,64,0,&out)==1);
    for(unsigned ch=0;ch<2;ch++)for(unsigned i=0;i<1024;i++)assert(out.quantized[ch][i]==0);
}
static void malformed_sba(void){
    /* A generated payload lands in the unused Q14 rounding tail, not an
     * arithmetic code interval: 865388320 >= 865386496. The old VM silently
     * continues. Native decoding must reject it and preserve the caller. */
    uint8_t bytes[512]={0x40,0x01,0x18,0x64,0x64,0x08,0x0a,0xf0,0x15,0xe0,0xa0,0x00};
    uint32_t rng=61;SautiAacBsacConfig c={0};SautiAacBsacSpectrum out,before;
    for(unsigned i=12;i<sizeof bytes;i++){rng=rng*1664525u+1013904223u;bytes[i]=(uint8_t)(rng>>24);}
    c.rate_index=10;c.sample_rate=11025;c.channels=2;c.frame_samples=960;
    memset(&out,0xa5,sizeof out);before=out;
    assert(!sauti_aac_bsac_spectrum_decode(&c,bytes,sizeof bytes,0,&out)&&!memcmp(&out,&before,sizeof out));
}
static uint32_t next(uint32_t *s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s;}
static void ms_ignores_pns(void) {
    /* ISO 14496-3:2001 Table 4.39 disables PNS for optional M/S.
     * The same arithmetic payload must decode identically when only the
     * ignored header flag is toggled (also check the all-M/S mode).
     * Relocate payload and grow AU equally to preserve every layer budget. */
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    uint32_t rng=123;unsigned passed=0,nonzero=0;
    for(unsigned r=0;r<13;r++)for(unsigned small=0;small<2;small++)
    for(unsigned seq=0;seq<4;seq++)for(unsigned mode=1;mode<=2;mode++)for(unsigned trial=0;trial<8;trial++) {
        SautiAacBsacConfig c={0};SautiAacBsacSpectrum plain,noisy;
        Writer a=frame(2,seq,3,mode,0,0),b=frame(2,seq,3,mode,0,1);
        size_t start_a=(a.pos+7u)/8u,start_b=(b.pos+7u)/8u,bytes_a=1024,bytes_b=bytes_a+start_b-start_a;
        uint8_t input_a[1025]={0},input_b[1025]={0};
        a.pos=b.pos=0;put(&a,11,(unsigned)bytes_a);put(&b,11,(unsigned)bytes_b);
        memcpy(input_a,a.bytes,start_a);memcpy(input_b,b.bytes,start_b);
        for(size_t i=0;i<bytes_a-start_a;i++)input_a[start_a+i]=input_b[start_b+i]=(uint8_t)next(&rng);
        c.rate_index=r;c.sample_rate=rates[r];c.channels=2;c.frame_samples=small?960:1024;
        int x=sauti_aac_bsac_spectrum_decode(&c,input_a,bytes_a,0,&plain);
        int y=sauti_aac_bsac_spectrum_decode(&c,input_b,bytes_b,0,&noisy);
        assert(x==y);
        if(x==1){
            passed++;assert(!memcmp(&plain,&noisy,sizeof plain));
            for(unsigned ch=0;ch<2;ch++)for(unsigned i=0;i<c.frame_samples;i++)if(plain.quantized[ch][i]){nonzero++;break;}
        }
    }
    assert(passed>1000&&nonzero>1000);
    printf("BSAC M/S ignores PNS: %u matching payload pairs, %u nonzero channel spectra\n",passed,nonzero);
}
static void fuzz(void) {
    uint32_t rng=77;
    SautiAacBsacConfig c={0};c.rate_index=4;c.sample_rate=44100;c.channels=2;c.frame_samples=1024;
    for(unsigned trial=0;trial<4000;trial++) {
        uint8_t bytes[128];SautiAacBsacSpectrum out,before;
        size_t length=8u+next(&rng)%120u;
        for(size_t i=0;i<length;i++)bytes[i]=(uint8_t)next(&rng);
        bytes[0]=(uint8_t)(length>>3);bytes[1]=(uint8_t)((bytes[1]&31u)|((length&7u)<<5));
        memset(&out,0xa5,sizeof out);before=out;
        int result=sauti_aac_bsac_spectrum_decode(&c,bytes,length,0,&out);
        if(result!=1)assert(!memcmp(&out,&before,sizeof out));
        else for(unsigned ch=0;ch<c.channels;ch++)for(unsigned i=0;i<c.frame_samples;i++)assert(out.quantized[ch][i]>=-32767&&out.quantized[ch][i]<=32767);
    }
}
int main(void){quiet();many_segments();malformed_sba();ms_ignores_pns();failures();fuzz();puts("native BSAC spectrum: all passed");return 0;}
