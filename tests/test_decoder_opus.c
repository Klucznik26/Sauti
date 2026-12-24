#include "sauti_decoder.h"
#include "sauti_decoder_opus.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void check_stereo_to_mono(const SautiDecoderOps **ops) {
    const char *names[] = {"celt_st_20", "celt_mo_20"};
    unsigned char *data = NULL;
    size_t bytes = 0, frames[2];
    float reference[32], pcm[32];
    SautiDecoder d = {0};
    for (unsigned i = 0; i < 2; i++) {
        char path[128];
        snprintf(path, sizeof path, "tests/data/opus/%s.opus", names[i]);
        FILE *f = fopen(path, "rb");
        assert(f && !fseek(f, 0, SEEK_END));
        long len = ftell(f);
        assert(len > 0);
        rewind(f);
        data = realloc(data, bytes + (size_t)len);
        assert(data && fread(data + bytes, 1, (size_t)len, f) == (size_t)len);
        bytes += (size_t)len;
        fclose(f);

        snprintf(path, sizeof path, "tests/data/opus/%s.f32", names[i]);
        f = fopen(path, "rb");
        assert(f && !fseek(f, 0, SEEK_END));
        frames[i] = (size_t)ftell(f) / sizeof(float) / (2 - i);
        assert(frames[i] >= 16);
        if (i == 0) {
            assert(!fseek(f, -(long)(16 * sizeof(float)), SEEK_END));
        } else {
            rewind(f);
        }
        assert(fread(reference + 16*i, sizeof(float), 16, f) == 16);
        fclose(f);
    }
    assert(sauti_legacy_decoder_open(&d, ops, 1, data, bytes));
    assert(d.info.channels == 2 && d.info.total_frames == frames[0] + frames[1]);
    assert(sauti_legacy_decoder_seek(&d, frames[0] - 8));
    assert(sauti_legacy_decoder_read(&d, pcm, 16) == 16);
    for (unsigned j = 0; j < 8; j++) {
        assert(pcm[16+2*j] == pcm[17+2*j]);
        assert(fabsf(pcm[16+2*j] - reference[16+j]) <= 2e-6f);
    }
    for (unsigned j = 0; j < 16; j++) assert(fabsf(pcm[j] - reference[j]) <= 2e-6f);
    {
        assert(sauti_legacy_decoder_seek(&d, frames[0]));
        assert(sauti_legacy_decoder_read(&d, pcm, 16) == 16);
        for (unsigned j = 0; j < 16; j++) {
            assert(pcm[2*j] == pcm[2*j+1]);
            assert(fabsf(pcm[2*j] - reference[16+j]) <= 2e-6f);
        }
    }
    /* Repeat the stereo link after mono. One read must span both boundaries. */
    sauti_legacy_decoder_close(&d);
    FILE *stereo = fopen("tests/data/opus/celt_st_20.opus", "rb");
    assert(stereo && !fseek(stereo, 0, SEEK_END));
    long extra = ftell(stereo);
    assert(extra > 0);
    rewind(stereo);
    data = realloc(data, bytes + (size_t)extra);
    assert(data && fread(data + bytes, 1, (size_t)extra, stereo) == (size_t)extra);
    fclose(stereo);
    assert(sauti_legacy_decoder_open(&d, ops, 1, data, bytes + (size_t)extra));
    assert(d.info.total_frames == 2 * frames[0] + frames[1]);
    size_t count = frames[1] + 16;
    float *span = malloc(count * 2 * sizeof(float));
    assert(span && sauti_legacy_decoder_seek(&d, frames[0] - 8));
    assert(sauti_legacy_decoder_read(&d, span, count) == count);
    assert(sauti_legacy_decoder_seek(&d, frames[0]));
    assert(sauti_legacy_decoder_read(&d, pcm, 16) == 16);
    for (unsigned j = 0; j < 16; j++) {
        assert(fabsf(span[j] - reference[j]) <= 2e-6f);
        assert(fabsf(pcm[2*j] - reference[16+j]) <= 2e-6f);
        assert(pcm[2*j] == pcm[2*j+1]);
    }
    assert(sauti_legacy_decoder_seek(&d, 0));
    assert(sauti_legacy_decoder_read(&d, pcm, 8) == 8);
    for (unsigned j = 0; j < 16; j++)
        assert(fabsf(span[2*count-16+j] - pcm[j]) <= 2e-6f);
    free(span);
    sauti_legacy_decoder_close(&d);
    free(data);
}

int main(int argc,char **argv){
    const SautiDecoderOps *ops[]={&sauti_decoder_opus_ops};
    SautiDecoder decoder={0};
    const unsigned char invalid[]={'O','g','g','S',0,0,0,0};
    const unsigned char ebml[]={0x1A,0x45,0xDF,0xA3,0,0,0,0,0,0,0,0,0,0,0,0};
    assert(sauti_legacy_decoder_ops_valid(ops[0]));
    assert(!ops[0]->probe(ebml,sizeof ebml));
    assert(!sauti_legacy_decoder_open(&decoder,ops,1,invalid,sizeof invalid));
    {
        const char *chains[] = {"chain_same", "chain_diff", "chain_surr"};
        for (unsigned i = 0; i < 3; i++) {
            char path[128];
            snprintf(path, sizeof path, "tests/data/opus/%s.opus", chains[i]);
            FILE *f = fopen(path, "rb");
            assert(f);
            int err = fseek(f, 0, SEEK_END);
            assert(!err);
            long len = ftell(f);
            assert(len > 0);
            rewind(f);
            unsigned char *data = malloc((size_t)len);
            assert(data);
            size_t bytes = fread(data, 1, (size_t)len, f);
            fclose(f);
            assert(bytes == (size_t)len);
            int opened = sauti_legacy_decoder_open(&decoder, ops, 1, data, bytes);
            assert(opened);
            unsigned ch = decoder.info.channels;
            assert(ch == 2);
            size_t total = 0, n;
            float pcm[2048];
            while ((n = sauti_legacy_decoder_read(&decoder, pcm, 1024))) total += n;
            assert(total == decoder.info.total_frames && total > 1024);
            assert(!sauti_legacy_decoder_seek(&decoder, total + 1));
            assert(sauti_legacy_decoder_seek(&decoder, total - 64));
            assert(sauti_legacy_decoder_read(&decoder, pcm, 1024) == 64);
            const char *ref = i == 0 ? "silk_mb_st_20" : "celt_st_20";
            snprintf(path, sizeof path, "tests/data/opus/%s.f32", ref);
            f = fopen(path, "rb");
            assert(f && !fseek(f, -(long)(64 * ch * sizeof(float)), SEEK_END));
            float tail[128];
            assert(fread(tail, sizeof(float), 64 * ch, f) == 64 * ch);
            fclose(f);
            for (unsigned j = 0; j < 64 * ch; j++)
                assert(fabsf(tail[j] - pcm[j]) <= 2e-6f);
            assert(sauti_legacy_decoder_seek(&decoder, 0));
            assert(sauti_legacy_decoder_read(&decoder, pcm, 1024) == 1024);
            if (i == 1) {
                f = fopen("tests/data/opus/celt_mo_20.f32", "rb");
                assert(f && fread(tail, sizeof(float), 128, f) == 128);
                fclose(f);
                for (unsigned j = 0; j < 128; j++) {
                    assert(pcm[2*j] == pcm[2*j+1]);
                    assert(fabsf(pcm[2*j] - tail[j]) <= 2e-6f);
                }
            }
            sauti_legacy_decoder_close(&decoder);
            free(data);
        }
    }
    check_stereo_to_mono(ops);
    if(argc==2){
        const char *path=argv[1];
        FILE *f=fopen(path,"rb");
        uint8_t *bytes;
        long len;
        int ok;
        float pcm[4096];
        size_t frames;
        if(!f){perror("Opus fopen");return 1;}
        if(fseek(f,0,SEEK_END)!=0){fclose(f);return 1;}
        len=ftell(f);
        if(len<=0 || fseek(f,0,SEEK_SET)!=0){fclose(f);return 1;}
        bytes=malloc((size_t)len);
        if(!bytes){fclose(f);return 1;}
        ok=fread(bytes,1,(size_t)len,f)==(size_t)len;
        fclose(f);
        if(ok)ok=sauti_legacy_decoder_open(&decoder,ops,1,bytes,(size_t)len);
        if(!ok){free(bytes);return 1;}
        frames=sauti_legacy_decoder_read(&decoder,pcm,2048);
        printf("Opus: %u Hz, %u channels, %zu decoded frames\n",
               decoder.info.sample_rate,decoder.info.channels,frames);
        ok=frames>0 && sauti_legacy_decoder_seek(&decoder,0) &&
           sauti_legacy_decoder_read(&decoder,pcm,2048)>0;
        sauti_legacy_decoder_close(&decoder);
        free(bytes);
        return ok?0:1;
    }
    {
        static const char *const paths[]={
            "tests/data/opus/celt_mo_20.opus",
            "tests/data/opus/celt_mo_20.webm",
            "tests/data/opus/celt_st_20.opus"
        };
        static const unsigned chans[]={1u,1u,2u};
        const char *refs[]={
            "tests/data/opus/celt_mo_20.f32",
            "tests/data/opus/celt_mo_20.f32",
            "tests/data/opus/celt_st_20.f32"
        };
        unsigned i;
        for(i=0;i<3u;i++){
            FILE *af=fopen(paths[i],"rb");
            FILE *rf=fopen(refs[i],"rb");
            long alen,rlen;
            uint8_t *bytes;
            float *ref,*got,*head;
            size_t frames=0,cap=0,samples;
            int ok;
            if(!af || !rf){perror("Opus fopen");if(af)fclose(af);if(rf)fclose(rf);return 1;}
            if(fseek(af,0,SEEK_END)||fseek(rf,0,SEEK_END)){fclose(af);fclose(rf);return 1;}
            alen=ftell(af); rlen=ftell(rf);
            if(alen<=0 || rlen<=0 || (size_t)rlen%(sizeof(float)*chans[i]) ||
               fseek(af,0,SEEK_SET)||fseek(rf,0,SEEK_SET)){fclose(af);fclose(rf);return 1;}
            bytes=malloc((size_t)alen);
            ref=malloc((size_t)rlen);
            if(!bytes || !ref){free(bytes);free(ref);fclose(af);fclose(rf);return 1;}
            ok=fread(bytes,1,(size_t)alen,af)==(size_t)alen &&
               fread(ref,1,(size_t)rlen,rf)==(size_t)rlen;
            fclose(af); fclose(rf);
            if(!ok || !sauti_legacy_decoder_open(&decoder,ops,1,bytes,(size_t)alen)){
                free(bytes); free(ref); return 1;
            }
            if(decoder.info.sample_rate!=48000u || decoder.info.channels!=chans[i]){
                sauti_legacy_decoder_close(&decoder); free(bytes); free(ref); return 1;
            }
            got=NULL;
            for(;;){
                float buf[2048];
                size_t n=sauti_legacy_decoder_read(&decoder,buf,2048);
                float *grown;
                if(!n)break;
                if(frames+n>cap){
                    cap=cap?cap*2u:4096u;
                    while(cap<frames+n)cap*=2u;
                    grown=realloc(got,cap*chans[i]*sizeof(float));
                    if(!grown){free(got);sauti_legacy_decoder_close(&decoder);free(bytes);free(ref);return 1;}
                    got=grown;
                }
                memcpy(got+frames*chans[i],buf,n*chans[i]*sizeof(float));
                frames+=n;
            }
            samples=(size_t)rlen/sizeof(float);
            ok=got && frames==samples/chans[i];
            if(ok){
                size_t k;
                for(k=0;k<samples;k++){
                    float d=got[k]-ref[k];
                    if(d<0.f)d=-d;
                    if(d>2e-6f){ok=0;break;}
                }
            }
            head=malloc(64u*chans[i]*sizeof(float));
            if(!head)ok=0;
            if(ok)ok=sauti_legacy_decoder_seek(&decoder,0) &&
                    sauti_legacy_decoder_read(&decoder,head,64)==64;
            if(ok){
                size_t k,n=64u*chans[i];
                for(k=0;k<n;k++){
                    float d=head[k]-ref[k];
                    if(d<0.f)d=-d;
                    if(d>2e-6f){ok=0;break;}
                }
            }
            sauti_legacy_decoder_close(&decoder);
            free(head); free(got); free(bytes); free(ref);
            if(!ok){fprintf(stderr,"Opus PCM mismatch: %s\n",paths[i]);return 1;}
            printf("Opus PCM: %s\n",paths[i]);
        }
        {
            /* Family 1, 3 channels. The player only queues 1 or 2 channels,
             * so the adapter asks for a stereo downmix. */
            static const float cf[3][2]={
                {1.f,0.f},{0.7071067811865476f,0.7071067811865476f},{0.f,1.f}
            };
            FILE *af=fopen("tests/data/opus/surr_3.opus","rb");
            FILE *rf=fopen("tests/data/opus/surr_3.f32","rb");
            long alen,rlen;
            uint8_t *bytes;
            float *ref,*fold,*got;
            size_t frames=0,cap=0,src_frames,t;
            int ok,c;
            if(!af || !rf){perror("Opus fopen");if(af)fclose(af);if(rf)fclose(rf);return 1;}
            if(fseek(af,0,SEEK_END)||fseek(rf,0,SEEK_END)){fclose(af);fclose(rf);return 1;}
            alen=ftell(af); rlen=ftell(rf);
            if(alen<=0 || rlen<=0 || (size_t)rlen%(sizeof(float)*3u) ||
               fseek(af,0,SEEK_SET)||fseek(rf,0,SEEK_SET)){fclose(af);fclose(rf);return 1;}
            bytes=malloc((size_t)alen);
            ref=malloc((size_t)rlen);
            src_frames=(size_t)rlen/(sizeof(float)*3u);
            fold=malloc(src_frames*2u*sizeof(float));
            if(!bytes || !ref || !fold){free(bytes);free(ref);free(fold);fclose(af);fclose(rf);return 1;}
            ok=fread(bytes,1,(size_t)alen,af)==(size_t)alen &&
               fread(ref,1,(size_t)rlen,rf)==(size_t)rlen;
            fclose(af); fclose(rf);
            for(t=0;t<src_frames;t++){
                float L=0.f,R=0.f;
                for(c=0;c<3;c++){
                    float x=ref[t*3u+(size_t)c];
                    L+=x*cf[c][0]; R+=x*cf[c][1];
                }
                fold[t*2u]=L; fold[t*2u+1]=R;
            }
            if(ok)ok=sauti_legacy_decoder_open(&decoder,ops,1,bytes,(size_t)alen);
            if(!ok || decoder.info.sample_rate!=48000u || decoder.info.channels!=2u){
                if(decoder.state)sauti_legacy_decoder_close(&decoder);
                free(bytes); free(ref); free(fold); return 1;
            }
            got=NULL;
            for(;;){
                float buf[2048];
                size_t n=sauti_legacy_decoder_read(&decoder,buf,2048);
                float *grown;
                if(!n)break;
                if(frames+n>cap){
                    cap=cap?cap*2u:4096u;
                    while(cap<frames+n)cap*=2u;
                    grown=realloc(got,cap*2u*sizeof(float));
                    if(!grown){free(got);sauti_legacy_decoder_close(&decoder);free(bytes);free(ref);free(fold);return 1;}
                    got=grown;
                }
                memcpy(got+frames*2u,buf,n*2u*sizeof(float));
                frames+=n;
            }
            ok=got && frames==src_frames;
            if(ok){
                size_t k,n=src_frames*2u;
                for(k=0;k<n;k++){
                    float d=got[k]-fold[k];
                    if(d<0.f)d=-d;
                    if(d>2e-6f){ok=0;break;}
                }
            }
            sauti_legacy_decoder_close(&decoder);
            free(got); free(fold); free(bytes); free(ref);
            if(!ok){fprintf(stderr,"Opus PCM mismatch: surr_3.opus\n");return 1;}
            printf("Opus PCM: tests/data/opus/surr_3.opus\n");
        }
    }
    printf("PASS decoder opus\n");
    return 0;
}
