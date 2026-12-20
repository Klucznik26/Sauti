#include "sauti_decoder.h"
#include "sauti_decoder_opus.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
    const SautiDecoderOps *ops[]={&sauti_decoder_opus_ops};
    SautiDecoder decoder={0};
    const unsigned char invalid[]={'O','g','g','S',0,0,0,0};
    const unsigned char ebml[]={0x1A,0x45,0xDF,0xA3,0,0,0,0,0,0,0,0,0,0,0,0};
    assert(sauti_legacy_decoder_ops_valid(ops[0]));
    assert(!ops[0]->probe(ebml,sizeof ebml));
    assert(!sauti_legacy_decoder_open(&decoder,ops,1,invalid,sizeof invalid));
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
