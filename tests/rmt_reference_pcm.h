#ifndef SAUTI_TEST_RMT_REFERENCE_PCM_H
#define SAUTI_TEST_RMT_REFERENCE_PCM_H
/* Test only. Convert the external chip's negative DAC level into positive
 * S16 units. Use absolute fine-sample boundaries, a double precision
 * symmetric FIR and a tracked DC estimate. No Sauti DSP tables or kernels. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    double fir[128], history[2][256], dc[2], squares[2];
    int64_t area[2];
    uint64_t fine,frames;
    unsigned peak[2],channels,rate,period,width;
} RmtReferencePcm;

static double reference_i0(double x)
{
    double s=1.0;
    for (int n=32;n>0;--n) s=1.0+s*x*x/(4.0*n*n);
    return s;
}

static void reference_pcm_init(RmtReferencePcm *p,unsigned channels,unsigned rate,bool ntsc)
{
    memset(p,0,sizeof *p);
    p->channels=channels;
    p->rate=rate;
    /* NTSC master clock = 3579545/2. Keep the half Hz in both
     * boundary calculations and integration, even on long runs. */
    p->period=ntsc ? 3579545u : 1773447u;
    p->width=rate*8u*(ntsc ? 2u : 1u);
    double sum=0;
    for (unsigned i=0;i<128;++i) {
        double offset=127.5-i, z=offset/127.5, rad=acos(-1.0)*offset/8.0;
        p->fir[i]=sin(rad)/rad*reference_i0(6.8*sqrt(1.0-z*z));
        sum+=2.0*p->fir[i];
    }
    for (unsigned i=0;i<128;++i) p->fir[i]/=sum;
}

static int reference_pcm_sample(RmtReferencePcm *p,unsigned ch)
{
    double signal=0;
    for (unsigned i=0;i<128;++i) {
        unsigned left=(unsigned)(p->fine+i)&255u, right=(unsigned)(p->fine-1u-i)&255u;
        signal+=p->fir[i]*(p->history[ch][left]+p->history[ch][right]);
    }
    double cutoff=40.0*acos(-1.0);
    p->dc[ch]+=(signal-p->dc[ch])*cutoff/(p->rate+cutoff);
    double sample=signal-p->dc[ch];
    return sample>32767 ? 32767 : sample< -32768 ? -32768 : (int)round(sample);
}

/* Both clocks use a common integer time base. Each DAC value applies for
 * one master clock, including the clock immediately after a write. */
static bool reference_pcm_clock(RmtReferencePcm *p,uint64_t cycle,const int32_t level[2],
                                bool ready,const int16_t actual[2])
{
    const uint64_t width=p->width, period=p->period;
    uint64_t begin=cycle*width,end=begin+width,boundary=(p->fine+1)*period;
    bool complete=end>=boundary;
    for (unsigned ch=0;ch<p->channels;++ch) {
        if (level[ch]>0 || level[ch]<-32767) return false;
        int64_t magnitude=-(int64_t)level[ch];
        p->area[ch]+=magnitude*(int64_t)((complete?boundary:end)-begin);
        if (complete) {
            p->history[ch][p->fine&255u]=(double)p->area[ch]/period;
            p->area[ch]=magnitude*(int64_t)(end-boundary);
        }
    }
    if (!complete || (++p->fine&7u)) return !ready;
    if (!ready) return false;
    for (unsigned ch=0;ch<p->channels;++ch) {
        int expected=reference_pcm_sample(p,ch);
        int delta=expected-actual[ch];
        unsigned error=(unsigned)(delta<0 ? -delta : delta);
        if (error>p->peak[ch]) p->peak[ch]=error;
        p->squares[ch]+=(double)delta*delta;
        if (error>7u) {
            fprintf(stderr,"PCM mismatch frame=%llu channel=%u expected=%d actual=%d\n",
                    (unsigned long long)p->frames,ch,expected,actual[ch]);
            return false;
        }
    }
    ++p->frames;
    return true;
}
#endif
