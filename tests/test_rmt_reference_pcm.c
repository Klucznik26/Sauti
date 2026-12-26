#include <stdbool.h>
#include "rmt_reference_pcm.h"
#include <stdlib.h>
#include "../src/decoders/retro/atari8/atari8_pcm.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static void compare(unsigned channels,unsigned rate,bool ntsc)
{
    RmtReferencePcm ref;
    Atari8Pcm output;
    reference_pcm_init(&ref,channels,rate,ntsc);
    CHECK(ntsc ? atari8_pcm_init_ntsc_exact(&output,rate,channels,true) :
                 atari8_pcm_init(&output,1773447,rate,channels,true));
    atari8_pcm_set_band_limited(&output,true);
    double norm=0,sum=0;
    for (unsigned i=0;i<128;++i) {
        norm+=2*fabs(ref.fir[i]);
        sum+=2*ref.fir[i];
    }
    CHECK(fabs(sum-1)<1e-12 && norm<1.937);
    uint32_t random=1;
    for (uint64_t clock=0;clock<(ntsc ? 1789773u : 1773447u);++clock) {
        random=1664525u*random+1013904223u;
        uint16_t dac[2]={(uint16_t)(random>>16),(clock%101u)<50 ? 65535u : 0u};
        if (clock<8192) dac[0]=clock<4096 ? 65535 : 0;
        int32_t reference[2];
        for (unsigned i=0;i<2;++i)
            reference[i]=-(int32_t)(((uint32_t)dac[i]*32767u+32767u)/65535u);
        int16_t pcm[2];
        bool ready=atari8_pcm_feed_u16(&output,dac,pcm);
        CHECK(reference_pcm_clock(&ref,clock,reference,ready,pcm));
    }
    CHECK(ref.frames==rate && ref.fine==8u*rate);
    for (unsigned ch=0;ch<channels;++ch) CHECK(ref.peak[ch]<=2);
}

int main(void)
{
    const unsigned rates[]={8000,44100,48000,96000,192000};
    for (unsigned i=0;i<sizeof rates/sizeof rates[0];++i)
        for (unsigned mode=0;mode<4;++mode)
            compare(1+(mode&1),rates[i],mode>=2);
    RmtReferencePcm ref;
    const int32_t zero[2]={0};
    int16_t pcm[2]={0,0};
    reference_pcm_init(&ref,2,48000,false);
    CHECK(!reference_pcm_clock(&ref,0,zero,true,pcm));
    reference_pcm_init(&ref,2,48000,false);
    for (unsigned i=0;i<36;++i) CHECK(reference_pcm_clock(&ref,i,zero,false,pcm));
    RmtReferencePcm saved=ref;
    CHECK(!reference_pcm_clock(&ref,36,zero,false,pcm));
    ref=saved;
    pcm[1]=7;
    CHECK(reference_pcm_clock(&ref,36,zero,true,pcm));
    ref=saved;
    pcm[1]=8;
    CHECK(!reference_pcm_clock(&ref,36,zero,true,pcm));
    puts("PASS independent RMT PCM: PAL/NTSC 8..192 kHz, mono/stereo, early/late, 7 accepted and 8 rejected");
    return 0;
}
