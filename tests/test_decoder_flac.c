#include "sauti_decoder.h"
#include "sauti_decoder_flac.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    const SautiDecoderOps *registry[]={&sauti_decoder_flac_ops};
    SautiDecoder decoder={0};
    static const uint8_t broken[]={'f','L','a','C',0,0,0,0};
    assert(sauti_legacy_decoder_ops_valid(registry[0]));
    assert(!sauti_legacy_decoder_open(&decoder,registry,1,broken,sizeof(broken)));
    if(argc!=2)return 0;
    FILE *file=fopen(argv[1],"rb");
    if(!file){perror("FLAC fopen");return 1;}
    if(fseek(file,0,SEEK_END)!=0){fclose(file);return 1;}
    long len=ftell(file);
    if(len<=0 || fseek(file,0,SEEK_SET)!=0){fclose(file);return 1;}
    uint8_t *data=malloc((size_t)len);
    if(!data){fclose(file);return 1;}
    int ok=fread(data,1,(size_t)len,file)==(size_t)len;
    fclose(file);
    if(ok)ok=sauti_legacy_decoder_open(&decoder,registry,1,data,(size_t)len);
    if(ok){
        float pcm[4096];
        size_t frames=sauti_legacy_decoder_read(&decoder,pcm,4096/decoder.info.channels);
        printf("FLAC: %u Hz, %u channels, %llu frames, decoded %zu\n",
               decoder.info.sample_rate,decoder.info.channels,
               (unsigned long long)decoder.info.total_frames,frames);
        ok=frames>0 && sauti_legacy_decoder_seek(&decoder,0) &&
           sauti_legacy_decoder_read(&decoder,pcm,4096/decoder.info.channels)>0;
        unsigned ch = decoder.info.channels;
        size_t count = 0, got;
        if (!sauti_legacy_decoder_seek(&decoder,0)) ok = 0;
        while ((got = sauti_legacy_decoder_read(&decoder,pcm,4096/ch))) count += got;
        if (!count || (decoder.info.total_frames && count != decoder.info.total_frames)) ok = 0;
        for (unsigned j = 0; j < 5 && ok; j++) {
            size_t at = count * (4-j) / 4;
            float expected[64], actual[64];
            if (!sauti_legacy_decoder_seek(&decoder,0)) { ok = 0; break; }
            for (size_t left = at; left;) {
                size_t ask = left < 4096/ch ? left : 4096/ch;
                if (sauti_legacy_decoder_read(&decoder,pcm,ask) != ask) { ok = 0; break; }
                left -= ask;
            }
            size_t have = sauti_legacy_decoder_read(&decoder,expected,32);
            if (!sauti_legacy_decoder_seek(&decoder,at) ||
                sauti_legacy_decoder_read(&decoder,actual,32) != have ||
                memcmp(expected,actual,have*ch*sizeof(float))) ok = 0;
        }
        sauti_legacy_decoder_close(&decoder);
    }
    free(data);
    return ok?0:1;
}
