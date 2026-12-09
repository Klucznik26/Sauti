/* libFuzzer for MIX1 / YMT1 / YMT2.  Bounded reads and seeks: file length does not set the iteration time.  Both interpolation modes and the ST-Sound compatibility model are exercised. */
#include "sauti_decoder_ymt.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void check(int ok){if(!ok)abort();}

int LLVMFuzzerTestOneInput(const uint8_t *data,size_t size){
    SautiDecoder d={0};
    float pcm[256],again[256];
    const SautiDecoderOps *ops[]={&sauti_decoder_ymt_ops};
    if(!size||size>65536u)return 0;
    (void)sauti_decoder_ymt_ops.probe(data,size);
    if(!sauti_legacy_decoder_open(&d,ops,1,data,size))return 0;
    check(d.info.channels==1&&d.info.sample_rate==44100&&d.info.total_frames>0);
    check(sauti_decoder_ymt_variant(&d)!=NULL);
    for(unsigned i=0;i<3;i++){
        const char *t=sauti_decoder_ymt_text(&d,i);
        check(t!=NULL);
        {   uintptr_t a=(uintptr_t)data,b=(uintptr_t)t;                          /* borrowed text stays inside the input, NUL terminated */
            check(b>=a&&b-a<size);
            check(memchr(t,0,size-(size_t)(b-a))!=NULL);
        }
    }
    check(!sauti_decoder_ymt_text(&d,3));
    if(data[size-1]&1u)check(sauti_decoder_ymt_set_interpolation(&d,0));
    if(data[size-1]&2u){
        if(!sauti_decoder_ymt_set_stsound_compat(&d,1)){sauti_legacy_decoder_close(&d);return 0;}          /* a mode the file cannot use is refused with the old mode kept */
        check(d.info.total_frames>0);
    }
    {   size_t got=sauti_legacy_decoder_read(&d,pcm,256);
        check(got==(d.info.total_frames<256u?(size_t)d.info.total_frames:256u));
        for(size_t i=0;i<got;i++)check(isfinite(pcm[i])&&pcm[i]<=1.0f&&pcm[i]>=-1.0f);
        check(sauti_legacy_decoder_seek(&d,0));
        check(sauti_legacy_decoder_read(&d,again,256)==got&&!memcmp(pcm,again,got*sizeof(float)));
        {   uint64_t target=((uint64_t)data[size-1]*977u+(uint64_t)data[0]*13u)%20000u;
            size_t want;
            if(target>d.info.total_frames)target=d.info.total_frames;
            want=d.info.total_frames-target<256u?(size_t)(d.info.total_frames-target):256u;
            check(sauti_legacy_decoder_seek(&d,target));
            got=sauti_legacy_decoder_read(&d,pcm,256);
            check(got==want);
            for(size_t i=0;i<got;i++)check(isfinite(pcm[i]));
        }
        check(!sauti_legacy_decoder_seek(&d,d.info.total_frames+1u));
    }
    sauti_legacy_decoder_close(&d);
    return 0;
}
