/* Band-limited PCM: frequency response, image rejection, frame timing and
 * the FIR kernel against its C reference. */
#include "../src/decoders/retro/atari8/atari8_pcm.h"
#include "../src/decoders/retro/atari8/atari8_pcm_fir_kernel.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
#define PI 3.14159265358979323846
static uint32_t seed=1;
static uint32_t rnd(void) { seed=seed*1664525u+1013904223u; return seed>>8; }
static void kernel(void)
{
    float x[257],c[257];
    for (unsigned n=0;n<20000u;++n) {
        for (unsigned i=0;i<257;++i) { x[i]=((float)rnd()-8388608.0f)/(float)(1u<<(rnd()%24u)); c[i]=((float)rnd()-8388608.0f)/8388608.0f; }
        float a=sauti_pcm_fir(x+(n&1u),c+(n>>1&1u)),b=atari8_pcm_fir_c(x+(n&1u),c+(n>>1&1u));
        CHECK(!memcmp(&a,&b,sizeof a));
    }
    for (unsigned i=0;i<256;++i) {                  /* every place is used once */
        memset(x,0,sizeof x); for (unsigned k=0;k<256;++k) c[k]=(float)(k+1u);
        x[i]=2.0f; CHECK(sauti_pcm_fir(x,c)==2.0f*(float)(i+1u));
    }
    puts("PASS: PCM FIR kernel equals its C reference bit for bit");
}
/* Amplitude of a tone in the output, relative to the tone fed in. */
static double response(uint32_t rate,double input_hz,double output_hz,bool band)
{
    Atari8Pcm p; int16_t frame[2]; double re=0,im=0,norm=0; unsigned n=0,skip=64,count=rate/20u;
    CHECK(atari8_pcm_init(&p,1773447u,rate,1,false)); atari8_pcm_set_band_limited(&p,band);
    for (uint64_t k=0;n<skip+count;++k) {
        uint16_t level[2]={(uint16_t)lrint(32767.5+30000.0*sin(2*PI*input_hz*(double)k/1773447.0)),0};
        if (!atari8_pcm_feed_u16(&p,level,frame)) continue;
        if (n>=skip) {
            double w=0.5-0.5*cos(2*PI*(n-skip)/(double)count),t=2*PI*output_hz*n/(double)rate;
            re+=w*(frame[0]-16383.5)*cos(t); im+=w*(frame[0]-16383.5)*sin(t); norm+=w;
        }
        ++n;
    }
    return 20*log10(2*sqrt(re*re+im*im)/norm/(30000.0*32767/65535)+1e-9);
}
static void bands(void)
{
    static const uint32_t rates[]={8000,44100,48000,192000};
    for (unsigned r=0;r<4;++r) {
        double worst=0,image=-200;
        for (unsigned i=1;i<=43;++i) { double x=fabs(response(rates[r],rates[r]*i*0.01,rates[r]*i*0.01,true)); if (x>worst) worst=x; }
        for (unsigned i=0;i<60;++i) {               /* tones above the band, up to four times the rate */
            double f=rates[r]*(0.57+0.057*i),folded=fabs(f-rates[r]*floor(f/rates[r]+0.5));
            if (folded<rates[r]*0.01) continue;
            double x=response(rates[r],f,folded,true); if (x>image) image=x;
        }
        printf("rate %u: ripple %.3f dB, images %.1f dB\n",(unsigned)rates[r],worst,image);
        CHECK(worst<0.1 && image<-60.0);
    }
    CHECK(response(44100,19000,19000,false)<-2.5 && response(44100,50000,5900,false)>-25);   /* what the plain mode does */
    puts("PASS: band-limited PCM is flat to 0.43 of the rate and rejects images");
}
static void timing(void)
{
    static const uint32_t clocks[]={1773447u,1789773u,200000u};
    for (unsigned k=0;k<3;++k) for (unsigned dc=0;dc<2;++dc) {
        Atari8Pcm plain,band,wide; unsigned frames=0; int16_t last[2]={0,0};
        CHECK(atari8_pcm_init_clock(&plain,clocks[k],192000,2,dc!=0)); band=plain; atari8_pcm_set_band_limited(&band,true); wide=band;
        for (uint32_t n=0;n<clocks[k]/4u;++n) {
            uint16_t l[2]={65535,(uint16_t)rnd()}; int32_t s[2]={l[0],l[1]}; int16_t a[2]={7,7},b[2]={7,7},c[2]={7,7};
            bool ready=atari8_pcm_feed_u16(&plain,l,a);
            CHECK(ready==atari8_pcm_feed_u16_gain(&band,l,1.0,b) && ready==atari8_pcm_feed_s32(&wide,s,c));
            CHECK(plain.phase==band.phase);
            CHECK(!memcmp(b,c,sizeof b) && (ready || b[0]==7));
            if (ready) { ++frames; last[0]=b[0]; if (!dc && frames>32) CHECK(b[0]==32767); }
        }
        CHECK(frames>=47999u && frames<=48000u && (!dc || abs(last[0])<200));
    }
    puts("PASS: band-limited PCM keeps the frame timing and the level");
}
int main(void) { kernel(); bands(); timing(); return 0; }
