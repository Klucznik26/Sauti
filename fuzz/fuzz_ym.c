/* Autorski libFuzzer dla surowych YM2/3/3b/5/6. Bez obcych bibliotek.
 * Ograniczony odczyt i seek: czas pliku nie wyznacza czasu pojedynczej iteracji. */
#include "sauti_decoder_ym.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void check(int ok){if(!ok)abort();}

int LLVMFuzzerTestOneInput(const uint8_t *data,size_t size){
    const SautiDecoderOps *ops[]={&sauti_decoder_ym_ops};
    SautiDecoder d={0};
    float pcm[256],again[256];
    if(!size||size>65536u)return 0;
    (void)sauti_decoder_ym_ops.probe(data,size);
    if(!sauti_legacy_decoder_open(&d,ops,1,data,size))return 0;
    check(d.info.channels==1 && d.info.sample_rate==44100 && d.info.total_frames>0);
    for(unsigned i=0;i<3;i++){
        const char *tag=sauti_decoder_ym_text(&d,i);
        if(tag){
            /* Borrowed metadata must stay inside the input, with a NUL. */
            uintptr_t a=(uintptr_t)data,b=(uintptr_t)tag;
            check(b>=a && b-a<size);
            check(memchr(tag,0,size-(size_t)(b-a))!=NULL);
        }
    }
    check(!sauti_decoder_ym_text(&d,3));
    uint64_t loop=0;
    if(sauti_decoder_ym_loop_start(&d,&loop))check(loop<d.info.total_frames);
    size_t got=sauti_legacy_decoder_read(&d,pcm,256);
    check(got==(d.info.total_frames<256u?(size_t)d.info.total_frames:256u));
    for(size_t i=0;i<got;i++)check(isfinite(pcm[i]));
    check(sauti_legacy_decoder_seek(&d,0));
    check(sauti_legacy_decoder_read(&d,again,256)==got);
    check(!memcmp(pcm,again,got*sizeof(float)));
    uint64_t target=((uint64_t)data[size-1]*17u+(uint64_t)data[0])%4096u;
    if(target>d.info.total_frames)target=d.info.total_frames;
    check(sauti_legacy_decoder_seek(&d,target));
    size_t want=d.info.total_frames-target<256u?(size_t)(d.info.total_frames-target):256u;
    got=sauti_legacy_decoder_read(&d,pcm,256);
    check(got==want);
    for(size_t i=0;i<got;i++)check(isfinite(pcm[i]));
    check(sauti_legacy_decoder_seek(&d,target));
    check(sauti_legacy_decoder_read(&d,again,256)==got);
    check(!memcmp(pcm,again,got*sizeof(float)));
    check(!sauti_legacy_decoder_seek(&d,d.info.total_frames+1u));
    if(target==d.info.total_frames)check(!sauti_legacy_decoder_read(&d,pcm,1));
    sauti_legacy_decoder_close(&d);
    return 0;
}
