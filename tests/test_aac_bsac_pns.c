#include "sauti_aac_bsac.h"
#include "sauti_aac_bands.h"
#include "sauti_aac_layout.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void cases(void){
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    for(unsigned r=0;r<13;r++)for(unsigned small=0;small<2;small++)for(unsigned ch=1;ch<=2;ch++)for(unsigned shortwin=0;shortwin<2;shortwin++){
        SautiAacBsacConfig c={0};SautiAacBsacHeader h={0};SautiAacBsacSpectrum q={0};
        float out[2][1024],again[2][1024];uint32_t seed=1,repeat=1,expected=1;const uint16_t *offset;unsigned bands;
        c.rate_index=r;c.sample_rate=rates[r];c.channels=ch;c.frame_samples=small?960:1024;
        h.ics.window_sequence=shortwin?2:0;h.ics.window_count=shortwin?8:1;h.ics.group_count=shortwin?4:1;
        for(unsigned g=0;g<h.ics.group_count;g++)h.ics.group_length[g]=(uint8_t)(shortwin?2:1);
        h.ics.max_sfb=3;q.channels=ch;q.frame_samples=c.frame_samples;
        unsigned idx=SAUTI_AAC_IDX(r,small?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024);
        assert(sauti_aac_band_offsets(idx,shortwin,&offset,&bands)&&bands>=3);
        for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned channel=0;channel<ch;channel++){
            q.noise[channel][g][0]=q.noise[channel][g][2]=1;
            q.scalefactor[channel][g][0]=-12;q.scalefactor[channel][g][2]=4;
        }
        for(unsigned channel=0;channel<2;channel++)for(unsigned i=0;i<1024;i++)out[channel][i]=again[channel][i]=0.125f;
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==1);
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&repeat,again)==1&&seed==repeat&&!memcmp(out,again,sizeof out));
        for(unsigned channel=0;channel<ch;channel++)for(unsigned w=0;w<h.ics.window_count;w++){
            unsigned start=w*(shortwin?c.frame_samples/8:c.frame_samples);
            for(unsigned b=0;b<3;b++){
                double energy=0;
                for(unsigned i=offset[b];i<offset[b+1];i++){
                    double v=out[channel][start+i];energy+=v*v;
                    if(b==1)assert(v==0.125);
                    else expected=expected*1664525u+1013904223u;
                }
                if(b!=1){double target=b==0?exp2(-6):exp2(2);assert(fabs(energy-target)<target*2e-7);}
            }
            for(unsigned i=offset[3];i<(shortwin?c.frame_samples/8:c.frame_samples);i++)assert(out[channel][start+i]==0.125f);
        }
        assert(seed==expected);
        for(unsigned i=c.frame_samples;i<1024;i++)assert(out[0][i]==0.125f);
        if(ch==2)assert(memcmp(out[0],out[1],c.frame_samples*sizeof(float))!=0);
        else for(unsigned i=0;i<1024;i++)assert(out[1][i]==0.125f);
        memcpy(again,out,sizeof out);repeat=seed;
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==1&&seed!=repeat&&memcmp(out,again,sizeof out)!=0);
        for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned channel=0;channel<ch;channel++)memset(q.noise[channel][g],0,64);
        memcpy(again,out,sizeof out);repeat=seed;
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==1&&seed==repeat&&!memcmp(out,again,sizeof out));
    }
}
static void errors(void){
    SautiAacBsacConfig c={0};SautiAacBsacHeader h={0};SautiAacBsacSpectrum q={0};float out[2][1024],before[2][1024];uint32_t seed=9;
    c.rate_index=4;c.sample_rate=44100;c.channels=2;c.frame_samples=1024;
    h.ics.window_count=h.ics.group_count=h.ics.group_length[0]=1;h.ics.max_sfb=1;
    q.channels=2;q.frame_samples=1024;q.noise[0][0][0]=1;
    for(unsigned channel=0;channel<2;channel++)for(unsigned i=0;i<1024;i++)out[channel][i]=0.125f;
    memcpy(before,out,sizeof out);
    q.noise_mode[0][0]=3;
    assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==-1&&seed==9&&!memcmp(out,before,sizeof out));
    q.noise_mode[0][0]=1;
    assert(!sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)&&seed==9&&!memcmp(out,before,sizeof out));
    q.noise_mode[0][0]=0;q.noise[0][0][0]=2;
    assert(!sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)&&seed==9&&!memcmp(out,before,sizeof out));
    q.noise[0][0][0]=1;q.scalefactor[0][0][0]=32767;
    assert(!sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)&&seed==9&&!memcmp(out,before,sizeof out));
    q.scalefactor[0][0][0]=0;h.ics.group_length[0]=2;
    assert(!sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)&&seed==9&&!memcmp(out,before,sizeof out));
    h.ics.group_length[0]=1;out[0][100]=NAN;memcpy(before,out,sizeof out);
    assert(!sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)&&seed==9&&!memcmp(out,before,sizeof out));
    out[0][100]=0.125f;memcpy(before,out,sizeof out);c.sample_rate=48000;
    assert(!sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)&&seed==9&&!memcmp(out,before,sizeof out));

}
static void correlation(void){
    static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
    for(unsigned r=0;r<13;r++)for(unsigned small=0;small<2;small++)for(unsigned shortwin=0;shortwin<2;shortwin++)for(unsigned mode=1;mode<=2;mode++){
        SautiAacBsacConfig c={0};SautiAacBsacHeader h={0};SautiAacBsacSpectrum q={0},mono_q;
        float out[2][1024]={{0}},left[2][1024]={{0}},copy[2][1024];uint32_t seed=UINT32_MAX,mono_seed=seed,repeat=seed;
        const uint16_t *offset;unsigned bands;
        c.rate_index=r;c.sample_rate=rates[r];c.channels=2;c.frame_samples=small?960:1024;
        h.ics.window_sequence=shortwin?2:0;h.ics.window_count=shortwin?8:1;h.ics.group_count=shortwin?3:1;
        h.ics.group_length[0]=(uint8_t)(shortwin?3:1);if(shortwin){h.ics.group_length[1]=1;h.ics.group_length[2]=4;}
        h.ics.max_sfb=3;q.channels=2;q.frame_samples=c.frame_samples;
        assert(sauti_aac_band_offsets(SAUTI_AAC_IDX(r,small?SAUTI_AAC_LAYOUT_960:SAUTI_AAC_LAYOUT_1024),shortwin,&offset,&bands));
        for(unsigned g=0;g<h.ics.group_count;g++)for(unsigned b=0;b<3;b++){
            q.noise[0][g][b]=q.noise[1][g][b]=1;q.noise_mode[g][b]=(uint8_t)mode;
            q.scalefactor[0][g][b]=(int16_t)(-12+(int)g+(int)b);q.scalefactor[1][g][b]=q.scalefactor[0][g][b]+4;
        }
        memcpy(copy,out,sizeof out);
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==1);
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&repeat,copy)==1&&seed==repeat&&!memcmp(out,copy,sizeof out));
        mono_q=q;mono_q.channels=1;memset(mono_q.noise_mode,0,sizeof mono_q.noise_mode);c.channels=1;
        assert(sauti_aac_bsac_pns_apply(&c,&h,&mono_q,&mono_seed,left)==1&&seed==mono_seed&&!memcmp(out[0],left[0],sizeof out[0]));
        for(unsigned w=0;w<h.ics.window_count;w++)for(unsigned b=0;b<3;b++){
            unsigned at=w*(shortwin?c.frame_samples/8:c.frame_samples)+offset[b];
            for(unsigned i=0;i<(unsigned)(offset[b+1]-offset[b]);i++)assert(out[1][at+i]==(mode==1?2.0f:-2.0f)*out[0][at+i]);
        }
        if(shortwin)assert(memcmp(out[0],out[0]+c.frame_samples/8,offset[1]*sizeof(float))!=0);
        /* Following independent bands must start at the once-advanced seed. */
        c.channels=2;memset(q.noise_mode,0,sizeof q.noise_mode);memcpy(copy,out,sizeof out);repeat=seed;
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==1&&seed!=repeat);
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&repeat,copy)==1&&seed==repeat&&!memcmp(out,copy,sizeof out));
        /* Interleaved modes and grouped windows must keep separate vector
         * starts: independent right-channel bands consume fresh RNG values. */
        for(unsigned g=0;g<h.ics.group_count;g++){
            q.noise_mode[g][0]=1;q.noise_mode[g][1]=0;q.noise_mode[g][2]=2;
        }
        repeat=seed;
        for(unsigned w=0;w<h.ics.window_count;w++)for(unsigned i=0;i<(unsigned)(offset[3]+offset[2]-offset[1]);i++)
            repeat=repeat*1664525u+1013904223u;
        assert(sauti_aac_bsac_pns_apply(&c,&h,&q,&seed,out)==1&&seed==repeat);
        for(unsigned w=0;w<h.ics.window_count;w++)for(unsigned b=0;b<3;b++){
            unsigned at=w*(shortwin?c.frame_samples/8:c.frame_samples)+offset[b];
            if(b==1)assert(memcmp(out[0]+at,out[1]+at,(offset[b+1]-offset[b])*sizeof(float))!=0);
            else for(unsigned i=0;i<(unsigned)(offset[b+1]-offset[b]);i++)assert(out[1][at+i]==(b==0?2.0f:-2.0f)*out[0][at+i]);
        }
    }
}
int main(void){cases();correlation();errors();puts("native BSAC PNS: all passed");return 0;}
