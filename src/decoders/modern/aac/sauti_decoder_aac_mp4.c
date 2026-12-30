/* Natywny AAC w MP4/M4A/M4B: demuxer ISO BMFF (sauti_aac_mp4) owija jednostki dostepu w ADTS i oddaje strumien pierwszemu natywnemu adapterowi ADTS, ktory go przyjmie
 * (LC stereo, LC mono, LC wielokanalowy; HE tylko po walidacji).  Przyciecie z listy edycji jak w FFmpeg.  Nic nie jest zastepowane: ALAC, fragmentowane MP4 i nieobslugiwane
 * konfiguracje odrzuca `open` (NULL), a rejestr przechodzi do kolejnego dekodera (np. FFmpeg). */
#include "sauti_decoder_aac_native.h"
#include "sauti_aac_mp4.h"
#include "sauti_aac_scalable.h"
#include "sauti_aac_syntax.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *data;
    SautiAacMp4Index *index;
    SautiAacErScalableConfig cfg;
    SautiAacScalableState state;
    float plane[2048];
    uint64_t next;
    unsigned n, er, ep1;
} ScTrack;

/* Predictors and filter overlap depend on all preceding AUs. */
static int sc_load(ScTrack *t,uint64_t unit){
    if(t->next && unit==t->next-1)return 1;
    if(!t->next || unit<t->next){
        if(!sauti_aac_scalable_init(&t->state,t->cfg.base.channels,t->cfg.base.rate_index,0))return 0;
        t->next=0;
    }
    const SautiAacErScalableConfig *configs;
    unsigned layers=sauti_aac_mp4_er_stack(t->index,&configs);
    while(t->next<=unit){
        uint64_t off;
        uint32_t bytes;
        if(layers){
            const uint8_t *au[8];
            size_t sizes[8];
            for(unsigned i=0;i<layers;i++){
                if(!sauti_aac_mp4_layer_get(t->index,i,t->next,&off,&bytes))return 0;
                au[i]=t->data+off;
                sizes[i]=bytes;
            }
            if(sauti_aac_scalable_er_layers(&t->state,au,sizes,layers,configs,t->plane,NULL)!=1)return 0;
        }else if(!sauti_aac_mp4_index_get(t->index,t->next,&off,&bytes) ||
           (t->er?(t->ep1?sauti_aac_scalable_ep1_frame:sauti_aac_scalable_er_frame)(&t->state,t->data+off,bytes,&t->cfg,t->plane,NULL)
                 :sauti_aac_scalable_decode(&t->state,t->data+off,bytes,&t->cfg.base,t->plane,NULL))!=1)return 0;
        t->next++;
    }
    return 1;
}

typedef struct {
    ScTrack *sc;
    uint8_t *adts;
    SautiDecoder inner;
    uint64_t skip,total,position;
} Mp4Aac;

static int mp4_probe(const uint8_t *data,size_t size){return sauti_aac_mp4_probe(data,size);}
static void mp4_close(void *ctx){
    Mp4Aac *s=ctx;
    if(!s)return;
    sauti_legacy_decoder_close(&s->inner);
    if(s->sc){sauti_aac_mp4_index_free(s->sc->index);free(s->sc);}
    free(s->adts);
    free(s);
}
static void *mp4_open(const uint8_t *data,size_t length,SautiPcmInfo *info){
    if(!info)return NULL;
    uint8_t *adts=NULL;size_t adts_len=0;SautiAacMp4Info mi;
    int wrapped=sauti_aac_mp4_to_adts(data,length,&adts,&adts_len,&mi);
    Mp4Aac *s=calloc(1,sizeof(*s));
    if(!s){free(adts);return NULL;}
    s->adts=adts;
    /* LC (zwalidowane wzgledem FFmpeg) oraz HE-AAC: SBR mono/stereo i HE-AAC v2 z PS (SBR-82..86, zgodnosc z FFmpeg do zaokraglen float).  Adaptery HE otwieraja
     * tylko strumien, ktorego pierwsza ramka dekoduje sie z SBR, wiec zwykle LC trafia do adapterow LC; reszta konfiguracji dalej oddaje plik rejestrowi (FFmpeg). */
    const SautiDecoderOps *const inner[]={&sauti_decoder_aac_native_ops,&sauti_decoder_aac_mono_native_ops,
                                          &sauti_decoder_aac_multi_native_ops,&sauti_decoder_aac_he_native_ops,
                                          &sauti_decoder_aac_he_cpe_native_ops};
    if(wrapped){
        if(!sauti_legacy_decoder_open(&s->inner,inner,sizeof(inner)/sizeof(inner[0]),adts,adts_len)){mp4_close(s);return NULL;}
    }else{
        SautiAacMp4Index *idx=sauti_aac_mp4_scalable_index(data,length,&mi);
        if(!idx){mp4_close(s);return NULL;}
        ScTrack *t=calloc(1,sizeof *t);
        if(!t){sauti_aac_mp4_index_free(idx);mp4_close(s);return NULL;}
        s->sc=t;
        t->data=data;t->index=idx;t->er=mi.aot==20u;t->n=mi.frame480?960u:1024u;
        if(t->er){
            t->ep1=mi.ep_config;
            if((t->ep1?sauti_aac_scalable_ep1_config:sauti_aac_scalable_er_config)(mi.asc,mi.asc_len,&t->cfg,NULL)!=1){mp4_close(s);return NULL;}
        }else t->cfg.base=(SautiAacScalableConfig){mi.rate_index,mi.channel_config,mi.frame480,0};
        uint64_t units=sauti_aac_mp4_index_count(idx);
        if(units>UINT64_MAX/t->n||!sc_load(t,0)){mp4_close(s);return NULL;}
        s->inner.info=(SautiPcmInfo){mi.sample_rate,mi.channel_config,units*t->n};
    }
    /* skip/duration z elst sa w probkach rdzenia; HE podwaja czestotliwosc wyjscia */
    const uint64_t out_rate=s->inner.info.sample_rate;
    const uint64_t scale_num=out_rate,scale_den=mi.sample_rate;
    uint64_t skip=mi.skip_samples*scale_num/scale_den;
    uint64_t total=s->inner.info.total_frames;
    if(total==0u||skip>=total){mp4_close(s);return NULL;}
    uint64_t available=total-skip;
    if(mi.duration_samples){
        const uint64_t d=mi.duration_samples*scale_num/scale_den;
        if(d&&d<available)available=d;
    }
    /* no edit list: iTunSMPB. Its values are in samples of the CORE stream (a 24 kHz HE-AAC file stores 2048 / 768 / 288000 for 4096 / 1536 / 576000 output
     * samples, and FFmpeg doubles them the same way), so they scale like the edit list. */
    if(mi.gapless&&!mi.skip_samples&&!mi.duration_samples){
        skip=mi.gapless_priming*scale_num/scale_den;
        if(skip>=total){mp4_close(s);return NULL;}
        available=total-skip;
        const uint64_t d=mi.gapless_samples*scale_num/scale_den;
        if(d&&d<available)available=d;
    }
    if(skip&&!s->sc&&!sauti_legacy_decoder_seek(&s->inner,skip)){mp4_close(s);return NULL;}
    s->skip=skip;s->total=available;s->position=0;
    *info=s->inner.info;
    info->total_frames=available;
    return s;
}
static size_t mp4_read(void *ctx,float *out,size_t frames){
    Mp4Aac *s=ctx;
    if(!s||!out||!frames||s->position>=s->total)return 0;
    if((uint64_t)frames>s->total-s->position)frames=(size_t)(s->total-s->position);
    if(s->sc){
        ScTrack *t=s->sc;
        size_t got=0;
        while(got<frames){
            uint64_t pos=s->position+s->skip;
            if(!sc_load(t,pos/t->n))break;
            unsigned start=(unsigned)(pos%t->n);
            size_t take=t->n-start;
            if(take>frames-got)take=frames-got;
            if(t->cfg.base.channels==1u)memcpy(out+got,t->plane+start,take*sizeof *out);
            else sauti_aac_interleave_asm(t->plane+start,t->plane+t->n+start,out+2*got,take);
            s->position+=take;got+=take;
        }
        return got;
    }
    const size_t got=sauti_legacy_decoder_read(&s->inner,out,frames);
    s->position+=got;
    return got;
}
static int mp4_seek(void *ctx,uint64_t position){
    Mp4Aac *s=ctx;
    if(!s||position>s->total)return 0;
    if(s->sc){
        if(position<s->total&&!sc_load(s->sc,(position+s->skip)/s->sc->n))return 0;
    }else if(!sauti_legacy_decoder_seek(&s->inner,position+s->skip))return 0;
    s->position=position;
    return 1;
}
const SautiDecoderOps sauti_decoder_aac_mp4_native_ops={
    "aac-native-mp4",mp4_probe,mp4_open,mp4_read,mp4_seek,mp4_close
};
