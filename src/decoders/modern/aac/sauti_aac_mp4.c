/* ISO BMFF -> ADTS dla AAC (patrz sauti_aac_mp4.h).  Kazdy odczyt jest sprawdzany wzgledem rozmiaru pliku; zadnych wskaznikow poza bufor, zadnych przepelnien rozmiarow. */
#include "sauti_aac_mp4.h"
#include "sauti_aac_bsac.h"
#include "sauti_aac_scalable.h"
#include "sauti_aac_twinvq.h"
#include "sauti_usac.h"
#include "sauti_aac_er.h"
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *p; size_t n; } View;
static uint32_t be32(const uint8_t *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static uint64_t be64(const uint8_t *p){return (uint64_t)be32(p)<<32|be32(p+4);}
static uint16_t be16(const uint8_t *p){return (uint16_t)(p[0]<<8|p[1]);}

/* Nastepny box w widoku [*pos, v.n): zwraca 1 i ustawia type, payload (po naglowku) i koniec; 0 = koniec albo blad. */
typedef struct { uint32_t type; size_t start,payload,end; } Box;
static int next_box(View v,size_t *pos,Box *b){
    if(*pos>v.n||v.n-*pos<8u)return 0;
    const uint8_t *q=v.p+*pos;
    uint64_t size=be32(q);const uint32_t type=be32(q+4);
    size_t header=8u;
    if(size==1u){ if(v.n-*pos<16u)return 0; size=be64(q+8);header=16u; }
    else if(size==0u)size=v.n-*pos;
    if(size<header||size>v.n-*pos)return 0;
    b->type=type;b->start=*pos;b->payload=*pos+header;b->end=*pos+(size_t)size;
    *pos=b->end;
    return 1;
}
#define FOURCC(a,b,c,d) ((uint32_t)(a)<<24|(uint32_t)(b)<<16|(uint32_t)(c)<<8|(uint32_t)(d))
static int find_child(View v,uint32_t type,View *out){
    size_t pos=0;Box b;
    while(next_box(v,&pos,&b))
        if(b.type==type){out->p=v.p+b.payload;out->n=b.end-b.payload;return 1;}
    return 0;
}
int sauti_aac_mp4_probe(const uint8_t *data,size_t size){
    return data&&size>=12u&&memcmp(data+4,"ftyp",4)==0;
}
#define MAX_SAMPLES 20000000u
typedef struct { uint64_t off; uint32_t size,padding; } Sample;
static int add_sample(Sample **v,size_t *n,size_t *cap,uint64_t off,uint32_t size){
    if(*n>=MAX_SAMPLES)return 0;
    if(*n==*cap){
        const size_t nc=*cap?*cap*2u:4096u;
        Sample *t=realloc(*v,nc*sizeof(**v));
        if(!t)return 0;
        *v=t;*cap=nc;
    }
    (*v)[*n].off=off;(*v)[*n].size=size;(*v)[*n].padding=0;(*n)++;
    return 1;
}
static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};

/* Deskryptory MPEG-4 (esds): tag + rozmiar zmiennej dlugosci (7 bitow na bajt). */
static int descriptor(View v,size_t *pos,unsigned *tag,View *body){
    if(*pos>=v.n)return 0;
    *tag=v.p[(*pos)++];
    size_t len=0;
    for(unsigned i=0;i<4;i++){
        if(*pos>=v.n)return 0;
        const uint8_t b=v.p[(*pos)++];
        len=(len<<7)|(b&0x7fu);
        if(!(b&0x80u))break;
        if(i==3u)return 0;
    }
    if(len>v.n-*pos)return 0;
    body->p=v.p+*pos;body->n=len;*pos+=len;
    return 1;
}
/* esds -> AudioSpecificConfig (kopia bajtow w asc[], dlugosc w *asc_len). */
static int parse_esds(View e,uint8_t asc[256],size_t *asc_len){
    if(e.n<4u)return 0;
    View d={e.p+4,e.n-4};size_t pos=0;unsigned tag;View body;
    if(!descriptor(d,&pos,&tag,&body)||tag!=0x03u||body.n<3u)return 0;       /* ES_Descriptor: ES_ID(2), flagi(1) [opcjonalne pola] */
    size_t p=3;const unsigned flags=body.p[2];
    if(flags&0x80u){ if(body.n-p<2u)return 0; p+=2; }                         /* streamDependenceFlag */
    if(flags&0x40u){ if(body.n-p<1u)return 0; const unsigned l=body.p[p]; if(body.n-p<1u+l)return 0; p+=1u+l; }   /* URL */
    if(flags&0x20u){ if(body.n-p<2u)return 0; p+=2; }                         /* OCRstreamFlag */
    View sub={body.p+p,body.n-p};size_t sp=0;View dcd;
    if(!descriptor(sub,&sp,&tag,&dcd)||tag!=0x04u||dcd.n<13u)return 0;       /* DecoderConfigDescriptor */
    if(dcd.p[0]!=0x40u)return 0;                                              /* MPEG-4 Audio */
    View in={dcd.p+13,dcd.n-13};size_t ip=0;View dsi;
    if(!descriptor(in,&ip,&tag,&dsi)||tag!=0x05u||dsi.n<2u||dsi.n>256u)return 0;
    memcpy(asc,dsi.p,dsi.n);*asc_len=dsi.n;
    return 1;
}
static unsigned getbits(const uint8_t *p,size_t n,size_t *bit,unsigned count){
    unsigned v=0;
    for(unsigned i=0;i<count;i++){
        const size_t byte=*bit>>3;
        if(byte>=n)return 0xffffffffu;
        v=(v<<1)|((p[byte]>>(7u-(*bit&7u)))&1u);(*bit)++;
    }
    return v;
}
/* program_config_element() in an AudioSpecificConfig -> the standard channel_configuration (1..7) with the same element order, 0 otherwise: one front SCE / CPE, then more front CPEs, side and back
 * elements, then the LFE ("S", "C", "SC", "SCS", "SCC", "SCCL", "SCCCL" as in sauti_aac_lcm.c).  `bit` is the position of the PCE and moves past it. */
static unsigned pce_standard_config(const uint8_t *asc,size_t n,size_t *bit){
    unsigned v[12];
    for(unsigned i=0;i<9u;i++){static const uint8_t w[9]={4,2,4,4,4,4,2,3,4};v[i]=getbits(asc,n,bit,w[i]);if(v[i]==0xffffffffu)return 0;}
    const unsigned nf=v[3],ns=v[4],nb=v[5],nl=v[6],na=v[7],ncc=v[8];
    for(unsigned k=0;k<3u;k++){const unsigned f=getbits(asc,n,bit,1);if(f==0xffffffffu)return 0;if(f&&getbits(asc,n,bit,k==2u?3u:4u)==0xffffffffu)return 0;}
    char kinds[16];unsigned count=0;
    for(unsigned part=0;part<3u;part++){
        const unsigned num=part==0u?nf:part==1u?ns:nb;
        for(unsigned i=0;i<num;i++){
            const unsigned is_cpe=getbits(asc,n,bit,1),tag=getbits(asc,n,bit,4);
            if(is_cpe==0xffffffffu||tag==0xffffffffu||count>=15u)return 0;
            kinds[count++]=is_cpe?'C':'S';
        }
    }
    for(unsigned i=0;i<nl;i++){if(getbits(asc,n,bit,4)==0xffffffffu||count>=15u)return 0;kinds[count++]='L';}
    for(unsigned i=0;i<na;i++)if(getbits(asc,n,bit,4)==0xffffffffu)return 0;
    for(unsigned i=0;i<ncc;i++)if(getbits(asc,n,bit,5)==0xffffffffu)return 0;
    kinds[count]=0;
    static const char *const layout[8]={"","S","C","SC","SCS","SCC","SCCL","SCCCL"};
    for(unsigned c=1;c<8u;c++)if(!strcmp(kinds,layout[c]))return c;
    return 0;
}
/* GASpecificConfig after frameLengthFlag: dependsOnCoreCoder (+14 bits of delay), extensionFlag, then for channelConfiguration 0 a program_config_element that must be a standard layout.
 * Returns the channel configuration 1..7 or 0 when it cannot be resolved. */
static unsigned ga_channel_config(const uint8_t *asc,size_t n,size_t *bit,unsigned cc){
    if(cc!=0u)return cc;
    const unsigned core=getbits(asc,n,bit,1);
    if(core==0xffffffffu)return 0;
    if(core&&getbits(asc,n,bit,14)==0xffffffffu)return 0;
    if(getbits(asc,n,bit,1)==0xffffffffu)return 0;
    return pce_standard_config(asc,n,bit);
}
/* GASpecificConfig after frameLengthFlag for channelConfiguration 0: dependsOnCoreCoder (+14 bits), extensionFlag, the program_config_element as a layout of sauti_aac_lcw (1 / 0 / -1). */
static int ga_pce_layout(const uint8_t *asc,size_t n,size_t *bit,SautiAacLcwLayout *layout){
    const unsigned core=getbits(asc,n,bit,1);
    if(core==0xffffffffu)return 0;
    if(core&&getbits(asc,n,bit,14)==0xffffffffu)return 0;
    if(getbits(asc,n,bit,1)==0xffffffffu)return 0;
    return sauti_aac_lcw_pce_parse(asc,n,bit,layout);
}
/* Backward compatible explicit SBR signalling after the GASpecificConfig of an AAC-LC ASC (cc != 0): syncExtensionType 0x2b7, extensionAudioObjectType 5, sbrPresentFlag, extensionSamplingFrequencyIndex.
 * `bit` is the position of the frameLengthFlag already read.  Returns the extension index (0..12), or -1 when there is no explicit SBR signalling. */
static int asc_sbr_ext_index(const uint8_t *asc,size_t n,size_t bit){
    unsigned v=getbits(asc,n,&bit,1);                                     /* dependsOnCoreCoder */
    if(v==0xffffffffu)return -1;
    if(v&&getbits(asc,n,&bit,14)==0xffffffffu)return -1;
    v=getbits(asc,n,&bit,1);                                              /* extensionFlag: the flags that follow it are not handled */
    if(v!=0u)return -1;
    if(getbits(asc,n,&bit,11)!=0x2b7u)return -1;
    if(getbits(asc,n,&bit,5)!=5u)return -1;
    if(getbits(asc,n,&bit,1)!=1u)return -1;
    v=getbits(asc,n,&bit,4);
    return v<13u?(int)v:-1;
}
/* The SBR extension that follows a program_config_element (`bit` just after the element's last list): byte_alignment, comment_field_bytes and the comment, then the 0x2b7 sync, AOT 5, sbrPresentFlag and the extension
 * sampling frequency index; -1 when there is no explicit SBR signalling. */
static int asc_sbr_ext_at(const uint8_t *asc,size_t n,size_t bit){
    if(getbits(asc,n,&bit,11)!=0x2b7u)return -1;
    if(getbits(asc,n,&bit,5)!=5u)return -1;
    if(getbits(asc,n,&bit,1)!=1u)return -1;
    const unsigned v=getbits(asc,n,&bit,4);
    return v!=0xffffffffu&&v<13u?(int)v:-1;
}
static int asc_sbr_ext_after_pce(const uint8_t *asc,size_t n,size_t bit){
    bit=(bit+7u)&~(size_t)7u;
    const unsigned len=getbits(asc,n,&bit,8);
    if(len==0xffffffffu)return -1;
    return asc_sbr_ext_at(asc,n,bit+(size_t)len*8u);
}
static int parse_asc(const uint8_t *asc,size_t n,SautiAacMp4Info *info,unsigned layer){
    size_t bit=0;
    info->ep_config=0u;
    unsigned aot=getbits(asc,n,&bit,5);
    if(aot==31u){ unsigned e=getbits(asc,n,&bit,6); if(e==0xffffffffu)return 0; aot=32u+e; }
    if(aot==6u||aot==20u){
        SautiAacScalableConfig sc;
        if(aot==20u){
            SautiAacErScalableConfig er;
            if(sauti_aac_scalable_er_layer_config(asc,n,layer,&er,NULL)!=1){
                if(layer)return 0;
                if(sauti_aac_scalable_ep1_config(asc,n,&er,NULL)!=1)return 0;
                info->ep_config=1u;
            }
            sc=er.base;
        }else if(sauti_aac_scalable_asc_parse(asc,n,&sc,NULL)!=1)return 0;
        /* Do not silently discard a trailing sync extension. */
        if(n > sizeof info->asc)return 0;
        bit=sc.bits;
        while(bit<n*8u)if(getbits(asc,n,&bit,1u)!=0u)return 0;
        if(aot==20u){memcpy(info->asc,asc,n);info->asc_len=(unsigned)n;}
        info->aot=aot;info->rate_index=sc.rate_index;info->sample_rate=rates[sc.rate_index];
        info->channel_config=sc.channels;info->frame480=sc.frame960;
        info->sbr_explicit=info->sbr_downsampled=info->has_pce=0u;
        return 1;
    }
    if(aot==22u){
        SautiAacBsacConfig bs;
        if(n>sizeof info->asc||sauti_aac_bsac_asc_parse(asc,n,&bs)!=1)return 0;
        info->aot=22u;info->rate_index=bs.rate_index;info->sample_rate=bs.sample_rate;
        info->channel_config=bs.channels;info->frame480=bs.frame_samples==960u;
        info->sbr_explicit=info->sbr_downsampled=info->has_pce=0u;
        memcpy(info->asc,asc,n);info->asc_len=(unsigned)n;
        return 1;
    }
    if(aot==42u){                                                             /* USAC (xHE-AAC): UsacConfig() niesie czestotliwosc, kanaly i uklad ramki; jednostki dostepu nie sa ADTS */
        SautiUsacConfig uc;
        if(sauti_usac_asc_parse(asc,n,&uc)!=1||uc.out_channels<1u||uc.out_channels>SAUTI_USAC_MAX_CHANNELS||uc.channel_config>7u||n>sizeof(info->asc))return 0;
        info->aot=42u;info->rate_index=uc.aac_rate_index;info->sample_rate=uc.sample_rate;info->channel_config=uc.channel_config;info->frame480=0u;
        memcpy(info->asc,asc,n);info->asc_len=(unsigned)n;
        return 1;
    }
    /* TwinVQ is not restricted by the ADTS rate-index representation:
     * normalize explicitly signalled standard rates before wrapping the AU.
     * Match the base-only LATM contract and do not ignore extensionFlag. */
    if(aot==7u){
        unsigned index=getbits(asc,n,&bit,4);
        if(index==15u){
            const unsigned rate=getbits(asc,n,&bit,24);
            for(index=0;index<13u&&rates[index]!=rate;index++){}
        }
        if(index>=13u)return 0;
        const unsigned channels=getbits(asc,n,&bit,4),small=getbits(asc,n,&bit,1);
        if(channels<1u||channels>2u||small>1u||
           getbits(asc,n,&bit,1)!=0u||getbits(asc,n,&bit,1)!=0u)return 0;
        info->aot=7u;info->rate_index=index;info->sample_rate=rates[index];
        info->channel_config=channels;info->frame480=small;
        return 1;
    }
    /* ER TwinVQ. epConfig 0 is one access unit. epConfig 1 is stored so the
     * two-track MP4 index can select it; sauti_aac_asc_info still rejects it.
     * epConfig 2/3 stay closed. */
    if(aot==21u){
        SautiAacTwinVqErConfig er;size_t cursor=0;
        if(sauti_aac_twinvq_er_asc_parse(asc,n*8u,&cursor,&er)!=1||er.extension||er.ep_config>1u||er.channels<1u||er.channels>2u)return 0;
        info->aot=21u;info->rate_index=er.rate_index;info->sample_rate=er.sample_rate;
        info->channel_config=er.channels;info->frame480=er.frame_samples==960u;
        info->ep_config=er.ep_config;
        return 1;
    }
    const unsigned ri=getbits(asc,n,&bit,4);
    if(aot==0xffffffffu||ri==0xffffffffu||ri>=13u)return 0;                  /* 15 (jawna czestotliwosc) nie mieści sie w ADTS */
    const unsigned cc=getbits(asc,n,&bit,4);
    if(cc==0xffffffffu||cc>7u)return 0;
    if(aot==17u||aot==19u||aot==23u||aot==39u){                               /* ER AAC LC / LTP, AAC-LD / AAC-ELD: ASC wg sauti_aac_er_asc_parse; jednostki dostepu nie sa ADTS (patrz aac_er_wrap w silniku) */
        SautiAacErAsc er;
        if(sauti_aac_er_asc_parse(asc,n,&er)!=1||(aot==19u&&er.frame480))return 0;                 /* ER AAC LTP nie ma wariantu 960 */
        if(er.ld_sbr&&(aot!=39u||er.channel_config<1u||er.channel_config>2u||n>sizeof(info->asc)))return 0;       /* ELD z SBR niskoopoznieniowym: mono i stereo; konfiguracja (ld_sbr_header) jest czescia ASC */
        info->aot=aot;info->rate_index=er.rate_index;info->sample_rate=rates[er.rate_index];info->channel_config=er.channel_config;info->frame480=er.frame480;
        if(er.ld_sbr){memcpy(info->asc,asc,n);info->asc_len=(unsigned)n;}
        return 1;
    }
    if(aot==3u){                                                              /* AAC SSR: GASpecificConfig (frameLengthFlag 0, no core coder), channel_configuration or a program_config_element that is one of the standard layouts */
        if(getbits(asc,n,&bit,1)!=0u||getbits(asc,n,&bit,1)!=0u||getbits(asc,n,&bit,1)!=0u)return 0;
        unsigned config=cc;
        if(cc==0u&&(config=pce_standard_config(asc,n,&bit))==0u)return 0;
        if(config<1u||config>7u)return 0;
        info->aot=3u;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=config;info->frame480=0u;
        return 1;
    }
    if(aot!=1u&&aot!=2u&&aot!=5u&&aot!=29u&&aot!=4u)return 0;                         /* Main, LC, albo HE/HEv2 (rdzen LC + SBR w FIL) */
    info->frame480=0u;
    if(cc==0u&&aot==2u){                                                      /* LC with a program_config_element that is a standard layout and an explicit SBR extension: HE-AAC with that channel configuration (the element tags do not matter) */
        size_t at=bit;
        const unsigned flag=getbits(asc,n,&at,1);
        if(flag==0u){
            const unsigned cfg=ga_channel_config(asc,n,&at,0u);
            const int eri=cfg>=1u&&cfg<=2u?asc_sbr_ext_after_pce(asc,n,at):-1;      /* more channels: the PCE layout (element order by tag, as lcw) */
            if(eri>=0){
                info->aot=2u;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=cfg;info->frame480=0u;
                if((int)ri==eri)info->sbr_downsampled=1u;
                info->sbr_explicit=1u;
                return 1;
            }
        }
    }
    if(cc==0u&&(aot==1u||aot==2u)){                                           /* Main / LC with a program_config_element: any layout (sauti_aac_lcw) */
        const unsigned flag=getbits(asc,n,&bit,1);
        if(flag==0xffffffffu||ga_pce_layout(asc,n,&bit,&info->pce)!=1)return 0;
        info->aot=aot;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=0u;info->frame480=flag;info->has_pce=1u;
        if(aot==2u&&flag==0u){const int eri=asc_sbr_ext_at(asc,n,bit);if(eri>=0){info->sbr_explicit=1u;if((int)ri==eri)info->sbr_downsampled=1u;}}
        return 1;
    }
    if(aot==1u||aot==4u){                                                    /* AAC Main / AAC LTP: 1024 linii (frameLengthFlag 1 nie jest obslugiwane), mono i stereo */
        const unsigned flag=getbits(asc,n,&bit,1);
        const unsigned cfg=ga_channel_config(asc,n,&bit,cc);
        if(flag==1u&&(aot!=1u||cfg<1u||cfg>2u))return 0;                       /* 960 linii: tylko Main mono / stereo (AAC LTP nie ma wariantu 960) */
        info->aot=aot;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=cfg;info->frame480=flag;return cfg>=1u&&cfg<=7u;      /* wielokanalowy: sauti_aac_lcm */
    }
    if(aot==2u){                                                              /* GASpecificConfig: frameLengthFlag 1 = 960 linii (tylko LC bez SBR) */
        const unsigned flag=getbits(asc,n,&bit,1);
        const size_t after_flag=bit;
        const unsigned cfg=ga_channel_config(asc,n,&bit,cc);
        if(cfg<1u||cfg>7u)return 0;
        info->aot=aot;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=cfg;info->frame480=flag;
        if(cc!=0u&&flag==0u){const int eri=asc_sbr_ext_index(asc,n,after_flag);if(eri>=0)info->sbr_explicit=1u;if((int)ri==eri)info->sbr_downsampled=1u;}     /* SBR output at the core rate */
        return 1;                                                             /* 960 multichannel goes through lcm */
    }
    if(aot==5u||aot==29u){                                                    /* jawny SBR: nastepna jest czestotliwosc wyjsciowa i AOT rdzenia */
        const unsigned eri=getbits(asc,n,&bit,4);
        if(eri==0xffffffffu)return 0;
        if(eri==15u)bit+=24u;
        unsigned core=getbits(asc,n,&bit,5);
        if(core!=2u)return 0;
        const unsigned flag=getbits(asc,n,&bit,1);
        const unsigned cfg=ga_channel_config(asc,n,&bit,cc);
        if(cfg<1u||cfg>7u)return 0;
        if(flag==1u){                                                         /* HE-AAC z ramka 960: rdzen LC 960 bez SBR; AU z SBR odrzuca dekoder (E_UNSUPPORTED_FEATURE), nie dekoduje ich jako 1024 */
            info->aot=2u;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=cfg;info->frame480=1u;return cfg<=2u;
        }
        info->aot=aot;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=cfg;info->frame480=0u;
        info->sbr_explicit=1u;
        if(eri==ri)info->sbr_downsampled=1u;                                  /* explicit extension rate = core rate */
        return 1;
    }
    info->aot=aot;info->rate_index=ri;info->sample_rate=rates[ri];info->channel_config=cc;info->frame480=0u;
    return 1;
}
int sauti_aac_asc_info(const uint8_t *asc,size_t n,SautiAacMp4Info *info){return asc&&info&&n&&parse_asc(asc,n,info,0)&&!info->ep_config;}
/* iTunSMPB: ----/mean/name("iTunSMPB")/data(text): " 00000000 <priming> <remainder> <samples> ..." (hex fields).  Searched as bytes inside moov, bounded. */
static int hex_field(const uint8_t *p,size_t n,size_t *pos,uint64_t *out){
    while(*pos<n&&p[*pos]==' ')(*pos)++;
    uint64_t v=0;unsigned digits=0;
    while(*pos<n&&digits<17u){
        const uint8_t c=p[*pos];unsigned d;
        if(c>='0'&&c<='9')d=(unsigned)(c-'0');else if(c>='a'&&c<='f')d=(unsigned)(c-'a'+10);else if(c>='A'&&c<='F')d=(unsigned)(c-'A'+10);else break;
        v=(v<<4)|d;digits++;(*pos)++;
    }
    if(!digits||digits>16u)return 0;
    *out=v;return 1;
}
static void gapless_parse(View moov,SautiAacMp4Info *inf){
    static const char key[]="iTunSMPB";
    for(size_t i=0;i+sizeof(key)+24u<moov.n;i++){
        if(memcmp(moov.p+i,key,sizeof(key)-1u))continue;
        for(size_t j=i+8u;j+16u<moov.n&&j<i+8u+48u;j++){
            if(memcmp(moov.p+j,"data",4))continue;
            size_t pos=j+4u+8u;                                   /* 'data': version+flags(4), locale(4), then the text */
            uint64_t zero,priming,remainder,samples;
            if(!hex_field(moov.p,moov.n,&pos,&zero)||!hex_field(moov.p,moov.n,&pos,&priming)||
               !hex_field(moov.p,moov.n,&pos,&remainder)||!hex_field(moov.p,moov.n,&pos,&samples))return;
            (void)zero;(void)remainder;
            if(priming>(1u<<20))return;                           /* not plausible: ignore rather than cut audio */
            inf->gapless=1u;inf->gapless_priming=priming;inf->gapless_samples=samples;
            return;
        }
        return;
    }
}
int sauti_aac_mp4_to_adts(const uint8_t *data,size_t size,uint8_t **adts,size_t *adts_length,SautiAacMp4Info *info){
    if(!data||!adts||!adts_length||!info||!sauti_aac_mp4_probe(data,size))return 0;
    *adts=NULL;*adts_length=0;
    View file={data,size},moov;
    if(!find_child(file,FOURCC('m','o','o','v'),&moov))return 0;
    uint32_t movie_timescale=1000;
    {View mvhd;if(find_child(moov,FOURCC('m','v','h','d'),&mvhd)&&mvhd.n>=20u){
        movie_timescale=mvhd.p[0]==1u?(mvhd.n>=28u?be32(mvhd.p+20):0u):be32(mvhd.p+12);}}
    size_t pos=0;Box b;
    while(next_box(moov,&pos,&b)){
        if(b.type!=FOURCC('t','r','a','k'))continue;
        View trak={moov.p+b.payload,b.end-b.payload},mdia,hdlr,minf,stbl,stsd,mdhd;
        if(!find_child(trak,FOURCC('m','d','i','a'),&mdia)||!find_child(mdia,FOURCC('h','d','l','r'),&hdlr)||hdlr.n<12u||
           be32(hdlr.p+8)!=FOURCC('s','o','u','n'))continue;
        if(!find_child(mdia,FOURCC('m','i','n','f'),&minf)||!find_child(minf,FOURCC('s','t','b','l'),&stbl)||
           !find_child(stbl,FOURCC('s','t','s','d'),&stsd)||!find_child(mdia,FOURCC('m','d','h','d'),&mdhd))continue;
        uint32_t media_timescale=0;
        if(mdhd.n>=24u)media_timescale=mdhd.p[0]==1u?(mdhd.n>=32u?be32(mdhd.p+20):0u):be32(mdhd.p+12);
        if(stsd.n<16u)continue;
        /* stsd: wersja/flagi(4), liczba wpisow(4), wpis: rozmiar(4) typ(4) ... */
        size_t ep=8u;Box e;View ent={stsd.p,stsd.n};
        if(!next_box(ent,&ep,&e)||e.type!=FOURCC('m','p','4','a'))continue;   /* ALAC i inne: nie nasze */
        /* AudioSampleEntry: 6 zarezerwowane + 2 dref + wersja(2) ... Wersja 1/2 (QuickTime) maja dluzszy naglowek. */
        const size_t base=e.payload+8u;
        if(e.end<base+20u)continue;
        const unsigned ver=be16(stsd.p+base);
        size_t extra=ver==1u?16u:(ver==2u?36u:0u);
        const size_t children=base+20u+extra;
        if(children>e.end)continue;
        View esds_parent={stsd.p+children,e.end-children},esds;
        uint8_t asc[256];size_t asc_len=0;
        /* esds jest dzieckiem wpisu mp4a; QuickTime (wersja 1/2 wpisu, stare M4A/MOV) chowa go w pudelku `wave` (frma, mp4a, esds, terminator) */
        int have_esds=find_child(esds_parent,FOURCC('e','s','d','s'),&esds);
        if(!have_esds){
            View wave;
            have_esds=find_child(esds_parent,FOURCC('w','a','v','e'),&wave)&&find_child(wave,FOURCC('e','s','d','s'),&esds);
        }
        if(!have_esds||!parse_esds(esds,asc,&asc_len))continue;
        SautiAacMp4Info inf;memset(&inf,0,sizeof(inf));
        if(!parse_asc(asc,asc_len,&inf,0))continue;
        if(inf.aot==1u||inf.aot==3u||inf.aot==4u||inf.aot==17u||inf.aot==19u||inf.aot==6u||inf.aot==20u||inf.aot==22u||inf.aot==23u||inf.aot==39u||inf.aot==42u||inf.aot==7u||inf.aot==21u||(inf.aot==2u&&inf.frame480)||inf.has_pce)continue;                              /* AAC-LD / ELD nie da sie zapisac jako ADTS (sciezka strumieniowa silnika owija je wlasnym naglowkiem) */
        /* Lista jednostek dostepu: z tablic probek (stbl) i z fragmentow (moof/trun) - plik moze miec jedno, drugie albo oba. */
        Sample *list=NULL;size_t nlist=0,caplist=0;
        {
            View stsz,stsc,stco;int co64=0;
            /* rozmiary jednostek: stsz (staly albo tabela 32-bitowa) albo stz2 (zwarta: 4, 8 albo 16 bitow na wpis, Nero i inne) */
            uint32_t fixed=0,count=0,field=32;int have_sizes=0;View table={NULL,0};
            if(find_child(stbl,FOURCC('s','t','s','z'),&stsz)&&stsz.n>=12u){
                fixed=be32(stsz.p+4);count=be32(stsz.p+8);table.p=stsz.p+12;table.n=stsz.n-12u;have_sizes=1;
                if(!fixed&&(size_t)count>table.n/4u)have_sizes=0;
            }else if(find_child(stbl,FOURCC('s','t','z','2'),&stsz)&&stsz.n>=12u){
                field=stsz.p[7];count=be32(stsz.p+8);table.p=stsz.p+12;table.n=stsz.n-12u;
                have_sizes=(field==4u||field==8u||field==16u)&&(size_t)count<=table.n*8u/field;
            }
            if(have_sizes&&find_child(stbl,FOURCC('s','t','s','c'),&stsc)&&
               (find_child(stbl,FOURCC('s','t','c','o'),&stco)||(find_child(stbl,FOURCC('c','o','6','4'),&stco)&&(co64=1)))&&
               stsc.n>=8u&&stco.n>=8u){
                const uint32_t stsc_n=be32(stsc.p+4),chunks=be32(stco.p+4);
                const size_t esz=co64?8u:4u;
                if(count>0u&&count<=MAX_SAMPLES&&
                   stsc_n>0u&&(size_t)stsc_n<=(stsc.n-8u)/12u&&chunks>0u&&(size_t)chunks<=(stco.n-8u)/esz){
                    uint32_t sample=0;int ok=1;
                    for(uint32_t g=0;g<stsc_n&&ok&&sample<count;g++){
                        const uint32_t first=be32(stsc.p+8+(size_t)g*12u),per=be32(stsc.p+12+(size_t)g*12u);
                        const uint32_t last=(g+1u<stsc_n)?be32(stsc.p+8+(size_t)(g+1u)*12u):chunks+1u;
                        if(first<1u||last<first||last>chunks+1u||per==0u){ok=0;break;}
                        for(uint32_t c=first;c<last&&ok&&sample<count;c++){
                            uint64_t off=co64?be64(stco.p+8+(size_t)(c-1u)*8u):be32(stco.p+8+(size_t)(c-1u)*4u);
                            for(uint32_t s2=0;s2<per&&sample<count;s2++,sample++){
                                uint32_t sz=fixed;
                                if(!fixed){
                                    if(field==32u)sz=be32(table.p+(size_t)sample*4u);
                                    else if(field==16u)sz=be16(table.p+(size_t)sample*2u);
                                    else if(field==8u)sz=table.p[sample];
                                    else sz=(sample&1u)?(table.p[sample/2u]&15u):(table.p[sample/2u]>>4);
                                }
                                if(!add_sample(&list,&nlist,&caplist,off,sz)){ok=0;break;}
                                off+=sz;
                            }
                        }
                    }
                    if(!ok||sample!=count){free(list);list=NULL;nlist=caplist=0;}
                }
            }
        }
        {   /* fragmenty: moof na poziomie pliku, traf dla tej sciezki */
            View tkhd,mvex;uint32_t track_id=0,trex_size=0;
            if(find_child(trak,FOURCC('t','k','h','d'),&tkhd)&&tkhd.n>=24u)
                track_id=tkhd.p[0]==1u?(tkhd.n>=28u?be32(tkhd.p+20):0u):be32(tkhd.p+12);
            if(find_child(moov,FOURCC('m','v','e','x'),&mvex)){
                size_t tp=0;Box tb;
                while(next_box(mvex,&tp,&tb))
                    if(tb.type==FOURCC('t','r','e','x')&&tb.end-tb.payload>=24u&&be32(mvex.p+tb.payload+4)==track_id)
                        trex_size=be32(mvex.p+tb.payload+16);
                size_t fp=0;Box fb;
                while(track_id&&next_box(file,&fp,&fb)){
                    if(fb.type!=FOURCC('m','o','o','f'))continue;
                    View moof={data+fb.payload,fb.end-fb.payload};
                    size_t mp=0;Box tf;
                    while(next_box(moof,&mp,&tf)){
                        if(tf.type!=FOURCC('t','r','a','f'))continue;
                        View traf={moof.p+tf.payload,tf.end-tf.payload};
                        size_t hp=0;Box hb;uint64_t base=fb.start,cursor=0;int have_cursor=0;
                        uint32_t def_size=trex_size;int mine=0;
                        while(next_box(traf,&hp,&hb)){
                            const uint8_t *q=traf.p+hb.payload;const size_t qn=hb.end-hb.payload;
                            if(hb.type==FOURCC('t','f','h','d')&&qn>=8u){
                                const uint32_t flags=be32(q)&0xffffffu;size_t o=8u;
                                if(be32(q+4)!=track_id)break;
                                mine=1;
                                if(flags&0x1u){if(qn<o+8u)break;base=be64(q+o);o+=8u;}
                                if(flags&0x2u)o+=4u;
                                if(flags&0x8u)o+=4u;
                                if(flags&0x10u){if(qn<o+4u)break;def_size=be32(q+o);o+=4u;}
                            }else if(hb.type==FOURCC('t','r','u','n')&&mine&&qn>=8u){
                                const uint32_t flags=be32(q)&0xffffffu,cnt=be32(q+4);size_t o=8u;
                                if(flags&0x1u){if(qn<o+4u)break;cursor=(uint64_t)((int64_t)base+(int32_t)be32(q+o));have_cursor=1;o+=4u;}
                                else if(!have_cursor){cursor=base;have_cursor=1;}
                                if(flags&0x4u)o+=4u;
                                const size_t per=((flags&0x100u)?4u:0u)+((flags&0x200u)?4u:0u)+((flags&0x400u)?4u:0u)+((flags&0x800u)?4u:0u);
                                if(per&&(size_t)cnt>(qn-o)/per)break;
                                for(uint32_t i=0;i<cnt;i++){
                                    const uint8_t *r=q+o+(size_t)i*per;size_t ro=0;
                                    if(flags&0x100u)ro+=4u;
                                    uint32_t sz=def_size;
                                    if(flags&0x200u){sz=be32(r+ro);}
                                    if(!add_sample(&list,&nlist,&caplist,cursor,sz)){nlist=0;break;}
                                    cursor+=sz;
                                }
                            }
                        }
                    }
                }
            }
        }
        if(!nlist){free(list);continue;}
        const size_t count=nlist;
        /* wymiar wyjscia: suma (7 + rozmiar AU), AU <= 8184 */
        uint64_t total=0;
        for(size_t i=0;i<count;i++){
            const uint32_t sz=list[i].size;
            if(sz>8184u||sz==0u||list[i].off>size||sz>size-list[i].off){total=0;break;}
            total+=7u+sz;
        }
        if(!total||total>(uint64_t)512u*1024u*1024u){free(list);continue;}
        uint8_t *out=malloc((size_t)total);
        if(!out){free(list);return 0;}
        size_t w=0;
        for(size_t i=0;i<count;i++){
            const uint32_t sz=list[i].size;const unsigned len=7u+sz;
            out[w+0]=0xff;out[w+1]=0xf1;
            out[w+2]=(uint8_t)(0x40u|(inf.rate_index<<2)|((inf.channel_config>>2)&1u));
            out[w+3]=(uint8_t)(((inf.channel_config&3u)<<6)|((len>>11)&3u));
            out[w+4]=(uint8_t)(len>>3);
            out[w+5]=(uint8_t)(((len&7u)<<5)|0x1fu);
            out[w+6]=0xfc;
            memcpy(out+w+7,data+list[i].off,sz);
            w+=len;
        }
        free(list);
        if(w!=(size_t)total){free(out);continue;}
        inf.sample_count=count;
        /* lista edycji: pierwszy wpis niepusty */
        View edts,elst;
        if(find_child(trak,FOURCC('e','d','t','s'),&edts)&&find_child(edts,FOURCC('e','l','s','t'),&elst)&&elst.n>=8u&&media_timescale){
            const uint32_t n=be32(elst.p+4);const unsigned v=elst.p[0];const size_t es=v==1u?20u:12u;
            for(uint32_t i=0;i<n&&(size_t)(i+1u)*es<=elst.n-8u;i++){
                const uint8_t *q=elst.p+8+(size_t)i*es;
                const uint64_t seg=v==1u?be64(q):be32(q);
                const int64_t mt=v==1u?(int64_t)be64(q+8):(int32_t)be32(q+4);       /* v0: segment_duration(4) media_time(4) rate(4); v1: 8 + 8 + 4 */
                if(mt<0)continue;                                             /* pusta edycja (cisza na poczatku): pomijamy */
                inf.skip_samples=(uint64_t)mt*inf.sample_rate/media_timescale;
                if(seg&&movie_timescale)inf.duration_samples=seg*inf.sample_rate/movie_timescale;
                break;
            }
        }
        if(!inf.skip_samples&&!inf.duration_samples)gapless_parse(moov,&inf);
        *adts=out;*adts_length=w;*info=inf;
        return 1;
    }
    return 0;
}

/* ---- indeks probek (strumieniowo), patrz sauti_aac_mp4.h: ta sama logika co sauti_aac_mp4_to_adts, na tablicach z moov i pojedynczych moof ---- */
struct SautiAacMp4Index {
    SautiAacMp4Alloc a;
    Sample *list; size_t n,cap;
    uint32_t track_id,trex_size;
    int has_mvex,has_trex,tvq_ep1;
    unsigned layers,stack_duration,trex_duration;
    uint64_t stack_time;
    SautiAacMp4Index *extra[7];
    SautiAacErScalableConfig configs[8];
};
static int idx_add(SautiAacMp4Index *x,uint64_t off,uint32_t size){
    if(x->n>=MAX_SAMPLES)return 0;
    if(x->n==x->cap){
        const size_t nc=x->cap?x->cap*2u:4096u;
        Sample *t=(Sample *)x->a.alloc(x->a.user,nc*sizeof(*t));
        if(!t)return 0;
        if(x->n)memcpy(t,x->list,x->n*sizeof(*t));
        if(x->list)x->a.free(x->a.user,x->list);
        x->list=t;x->cap=nc;
    }
    x->list[x->n].off=off;x->list[x->n].size=size;x->list[x->n].padding=0;x->n++;
    return 1;
}
void sauti_aac_mp4_index_free(SautiAacMp4Index *x){
    if(!x)return;
    SautiAacMp4Alloc a=x->a;
    for(unsigned i=0;i<7;i++)sauti_aac_mp4_index_free(x->extra[i]);
    if(x->list)a.free(a.user,x->list);
    a.free(a.user,x);
}
uint64_t sauti_aac_mp4_index_count(const SautiAacMp4Index *x){return x?x->n:0u;}
void sauti_aac_mp4_index_forget_units(SautiAacMp4Index *x){
    if(!x)return;
    for(unsigned i=1;i<x->layers;i++)x->extra[i-1]->n=0;
    x->n=0;
}
int sauti_aac_mp4_index_has_fragments(const SautiAacMp4Index *x){return x&&x->has_mvex;}
int sauti_aac_mp4_index_get(const SautiAacMp4Index *x,uint64_t i,uint64_t *offset,uint32_t *size){
    if(!x||i>=x->n)return 0;
    *offset=x->list[i].off;*size=x->list[i].size;
    return 1;
}
static uint32_t box_track_id(View trak){
    View tkhd;
    if(!find_child(trak,FOURCC('t','k','h','d'),&tkhd)||tkhd.n<24u)return 0;
    return tkhd.p[0]==1u?(tkhd.n>=28u?be32(tkhd.p+20):0u):be32(tkhd.p+12);
}
static int box_one_dpnd(View trak,int *has,uint32_t *id){
    View tref;size_t pos=0;Box b;int seen=0;
    *has=0;*id=0;
    if(!find_child(trak,FOURCC('t','r','e','f'),&tref))return 1;
    while(next_box(tref,&pos,&b)){
        if(b.type!=FOURCC('d','p','n','d'))continue;
        if(seen||b.end<b.payload||b.end-b.payload!=4u)return 0;
        *has=1;*id=be32(tref.p+b.payload);seen=1;
    }
    return 1;
}
static int trak_is_soun(View trak){
    View mdia,hdlr;
    return find_child(trak,FOURCC('m','d','i','a'),&mdia)&&find_child(mdia,FOURCC('h','d','l','r'),&hdlr)&&hdlr.n>=12u&&be32(hdlr.p+8)==FOURCC('s','o','u','n');
}
static SautiAacMp4Index *index_new(const SautiAacMp4Alloc *a,const uint8_t *moov_data,size_t moov_size,SautiAacMp4Info *info,int esc,int *oom,uint32_t select_id,unsigned layer){
    if(!a||!a->alloc||!a->free||!moov_data||!info)return NULL;
    View moov={moov_data,moov_size};
    uint32_t movie_timescale=1000;
    {View mvhd;if(find_child(moov,FOURCC('m','v','h','d'),&mvhd)&&mvhd.n>=20u){
        movie_timescale=mvhd.p[0]==1u?(mvhd.n>=28u?be32(mvhd.p+20):0u):be32(mvhd.p+12);}}
    size_t pos=0;Box b;
    while(next_box(moov,&pos,&b)){
        if(b.type!=FOURCC('t','r','a','k'))continue;
        View trak={moov.p+b.payload,b.end-b.payload},mdia,hdlr,minf,stbl,stsd,mdhd;
        if(!find_child(trak,FOURCC('m','d','i','a'),&mdia)||!find_child(mdia,FOURCC('h','d','l','r'),&hdlr)||hdlr.n<12u||
           be32(hdlr.p+8)!=FOURCC('s','o','u','n'))continue;
        if(!find_child(mdia,FOURCC('m','i','n','f'),&minf)||!find_child(minf,FOURCC('s','t','b','l'),&stbl)||
           !find_child(stbl,FOURCC('s','t','s','d'),&stsd)||!find_child(mdia,FOURCC('m','d','h','d'),&mdhd))continue;
        uint32_t media_timescale=0;
        if(mdhd.n>=24u)media_timescale=mdhd.p[0]==1u?(mdhd.n>=32u?be32(mdhd.p+20):0u):be32(mdhd.p+12);
        if(stsd.n<16u)continue;
        size_t ep=8u;Box e;View ent={stsd.p,stsd.n};
        if(!next_box(ent,&ep,&e)||e.type!=FOURCC('m','p','4','a'))continue;
        const size_t base=e.payload+8u;
        if(e.end<base+20u)continue;
        const unsigned ver=be16(stsd.p+base);
        size_t extra=ver==1u?16u:(ver==2u?36u:0u);
        const size_t children=base+20u+extra;
        if(children>e.end)continue;
        View esds_parent={stsd.p+children,e.end-children},esds;
        uint8_t asc[256];size_t asc_len=0;
        int have_esds=find_child(esds_parent,FOURCC('e','s','d','s'),&esds);
        if(!have_esds){
            View wave;
            have_esds=find_child(esds_parent,FOURCC('w','a','v','e'),&wave)&&find_child(wave,FOURCC('e','s','d','s'),&esds);
        }
        if(!have_esds||!parse_esds(esds,asc,&asc_len))continue;
        SautiAacMp4Info inf;memset(&inf,0,sizeof(inf));
        if(esc){
            SautiAacBsacConfig c;
            if(sauti_aac_bsac_esc_asc_parse(asc,asc_len,&c)!=1)continue;
            for(size_t bit=c.bits-2u;bit<c.bits;bit++)asc[bit/8u]&=(uint8_t)~(1u<<(7u-bit%8u));
        }
        if(!parse_asc(asc,asc_len,&inf,layer))continue;
        {   const uint32_t track_id=box_track_id(trak);
            if(select_id){if(track_id!=select_id||(layer?inf.aot!=20u:inf.ep_config!=1u))continue;}
            else if(!esc&&inf.ep_config==1u){
                /* Joined raw AUs only. Never try a dependency track as a complete AU. */
                if(inf.aot!=20u)continue;
                size_t at=0;
                Box other;
                unsigned audio=0;
                View tref;
                if(find_child(trak,FOURCC('t','r','e','f'),&tref))continue;
                while(next_box(moov,&at,&other)){
                    if(other.type==FOURCC('t','r','a','k') &&
                       trak_is_soun((View){moov.p+other.payload,other.end-other.payload}))audio++;
                }
                if(audio!=1u)continue;
            }
        }
        SautiAacMp4Index *x=(SautiAacMp4Index *)a->alloc(a->user,sizeof(*x));
        if(!x){if(oom)*oom=1;return NULL;}
        memset(x,0,sizeof(*x));x->a=*a;
        {   /* tablice probek stbl */
            View stsz,stsc,stco;int co64=0;
            uint32_t fixed=0,count=0,field=32;int have_sizes=0;View table={NULL,0};
            if(find_child(stbl,FOURCC('s','t','s','z'),&stsz)&&stsz.n>=12u){
                fixed=be32(stsz.p+4);count=be32(stsz.p+8);table.p=stsz.p+12;table.n=stsz.n-12u;have_sizes=1;
                if(!fixed&&(size_t)count>table.n/4u)have_sizes=0;
            }else if(find_child(stbl,FOURCC('s','t','z','2'),&stsz)&&stsz.n>=12u){
                field=stsz.p[7];count=be32(stsz.p+8);table.p=stsz.p+12;table.n=stsz.n-12u;
                have_sizes=(field==4u||field==8u||field==16u)&&(size_t)count<=table.n*8u/field;
            }
            if(have_sizes&&find_child(stbl,FOURCC('s','t','s','c'),&stsc)&&
               (find_child(stbl,FOURCC('s','t','c','o'),&stco)||(find_child(stbl,FOURCC('c','o','6','4'),&stco)&&(co64=1)))&&
               stsc.n>=8u&&stco.n>=8u){
                const uint32_t stsc_n=be32(stsc.p+4),chunks=be32(stco.p+4);
                const size_t esz=co64?8u:4u;
                if(count>0u&&count<=MAX_SAMPLES&&
                   stsc_n>0u&&(size_t)stsc_n<=(stsc.n-8u)/12u&&chunks>0u&&(size_t)chunks<=(stco.n-8u)/esz){
                    uint32_t sample=0;int ok=1;
                    for(uint32_t g=0;g<stsc_n&&ok&&sample<count;g++){
                        const uint32_t first=be32(stsc.p+8+(size_t)g*12u),per=be32(stsc.p+12+(size_t)g*12u);
                        const uint32_t last=(g+1u<stsc_n)?be32(stsc.p+8+(size_t)(g+1u)*12u):chunks+1u;
                        if(first<1u||last<first||last>chunks+1u||per==0u){ok=0;break;}
                        for(uint32_t c=first;c<last&&ok&&sample<count;c++){
                            uint64_t off=co64?be64(stco.p+8+(size_t)(c-1u)*8u):be32(stco.p+8+(size_t)(c-1u)*4u);
                            for(uint32_t s2=0;s2<per&&sample<count;s2++,sample++){
                                uint32_t sz=fixed;
                                if(!fixed){
                                    if(field==32u)sz=be32(table.p+(size_t)sample*4u);
                                    else if(field==16u)sz=be16(table.p+(size_t)sample*2u);
                                    else if(field==8u)sz=table.p[sample];
                                    else sz=(sample&1u)?(table.p[sample/2u]&15u):(table.p[sample/2u]>>4);
                                }
                                if(off>UINT64_MAX-sz || !idx_add(x,off,sz)){ok=0;break;}
                                off+=sz;
                            }
                        }
                    }
                    if(!ok||sample!=count){x->n=0;}
                }
            }
        }
        {   View mvex;
            x->track_id=box_track_id(trak);
            if(find_child(moov,FOURCC('m','v','e','x'),&mvex)){
                x->has_mvex=1;
                size_t tp=0;Box tb;
                while(next_box(mvex,&tp,&tb))
                    if(tb.type==FOURCC('t','r','e','x')&&tb.end-tb.payload>=24u&&be32(mvex.p+tb.payload+4)==x->track_id){
                        x->trex_size=be32(mvex.p+tb.payload+16);x->has_trex=1;
                    }
            }
        }
        /* ESC validates edits against all dependency tracks separately. */
        if(!esc){   View edts,elst;
            if(find_child(trak,FOURCC('e','d','t','s'),&edts)&&find_child(edts,FOURCC('e','l','s','t'),&elst)&&elst.n>=8u&&media_timescale){
                const uint32_t n=be32(elst.p+4);const unsigned v=elst.p[0];const size_t es=v==1u?20u:12u;
                for(uint32_t i=0;i<n&&(size_t)(i+1u)*es<=elst.n-8u;i++){
                    const uint8_t *q=elst.p+8+(size_t)i*es;
                    const uint64_t seg=v==1u?be64(q):be32(q);
                    const int64_t mt=v==1u?(int64_t)be64(q+8):(int32_t)be32(q+4);
                    if(mt<0)continue;
                    inf.skip_samples=(uint64_t)mt*inf.sample_rate/media_timescale;
                    if(seg&&movie_timescale)inf.duration_samples=seg*inf.sample_rate/movie_timescale;
                    break;
                }
            }
        }
        if(!inf.skip_samples&&!inf.duration_samples)gapless_parse(moov,&inf);
        *info=inf;
        return x;
    }
    return NULL;
}
static int stack_attach(SautiAacMp4Index *,View,const SautiAacMp4Info *);
SautiAacMp4Index *sauti_aac_mp4_index_new(const SautiAacMp4Alloc *a,const uint8_t *data,size_t size,SautiAacMp4Info *info){
    SautiAacMp4Index *x=index_new(a,data,size,info,0,NULL,0,0);
    if(x && info->aot==20 && !stack_attach(x,(View){data,size},info)){
        sauti_aac_mp4_index_free(x);
        return NULL;
    }
    return x;
}
SautiAacMp4Index *sauti_aac_mp4_tvq_ep1_new(const SautiAacMp4Alloc *a,const uint8_t *moov,size_t size,SautiAacMp4Info *info,SautiAacMp4Index **shape){
    View file;size_t pos=0;Box box;unsigned n=0;int base=-1,shape_at=-1;
    uint32_t id[2],dep[2];int has[2];
    SautiAacMp4Info ib,ish;SautiAacMp4Index *left=NULL,*right=NULL;
    if(shape)*shape=NULL;
    if(!a||!a->alloc||!a->free||!moov||!info||!shape)return NULL;
    file.p=moov;file.n=size;
    while(next_box(file,&pos,&box)){
        View trak;
        if(box.type!=FOURCC('t','r','a','k'))continue;
        trak.p=file.p+box.payload;trak.n=box.end-box.payload;
        if(!trak_is_soun(trak))continue;
        if(n==2u)return NULL;
        id[n]=box_track_id(trak);
        if(!id[n]||!box_one_dpnd(trak,&has[n],&dep[n]))return NULL;
        n++;
    }
    if(n!=2u||id[0]==id[1])return NULL;
    if(!has[0]&&has[1]&&dep[1]==id[0]){base=0;shape_at=1;}
    else if(!has[1]&&has[0]&&dep[0]==id[1]){base=1;shape_at=0;}
    else return NULL;
    memset(&ib,0,sizeof ib);memset(&ish,0,sizeof ish);
    left=index_new(a,moov,size,&ib,0,NULL,id[base],0);
    right=index_new(a,moov,size,&ish,0,NULL,id[shape_at],0);
    if(!left||!right||left->has_mvex!=right->has_mvex||left->n!=right->n)goto fail;
    if(left->has_mvex){if(!left->has_trex||!right->has_trex)goto fail;}
    else if(!left->n)goto fail;
    if(ib.aot!=21u||ish.aot!=21u||ib.ep_config!=1u||ish.ep_config!=1u)goto fail;
    if(ib.rate_index!=ish.rate_index||ib.sample_rate!=ish.sample_rate||ib.channel_config!=ish.channel_config||ib.frame480!=ish.frame480)goto fail;
    if(ib.channel_config<1u||ib.channel_config>2u)goto fail;
    if(ib.skip_samples||ib.duration_samples||ib.gapless||ish.skip_samples||ish.duration_samples||ish.gapless)goto fail;
    left->tvq_ep1=right->tvq_ep1=1;
    *info=ib;*shape=right;
    return left;
fail:
    sauti_aac_mp4_index_free(left);sauti_aac_mp4_index_free(right);
    return NULL;
}
struct SautiAacMp4EscIndex { SautiAacMp4Alloc a;unsigned classes;SautiAacMp4Index *track[6];uint32_t id[6],depends[6],duration[6],flags[6];uint64_t next_time[6],edit_start,edit_duration,edit_skip;uint32_t timescale[6],frame_ticks[6],remainder[6],phase_lo[6],phase_hi[6],rate;int64_t composition;int fragmented,clock_known,composition_known; };
void sauti_aac_mp4_esc_index_free(SautiAacMp4EscIndex *x){
    if(x){SautiAacMp4Alloc a=x->a;for(unsigned c=0;c<x->classes;c++)sauti_aac_mp4_index_free(x->track[c]);a.free(a.user,x);}
}
unsigned sauti_aac_mp4_esc_index_classes(const SautiAacMp4EscIndex *x){return x?x->classes:0;}
uint64_t sauti_aac_mp4_esc_index_count(const SautiAacMp4EscIndex *x){return x&&x->classes?x->track[0]->n:0;}
int sauti_aac_mp4_esc_index_get(const SautiAacMp4EscIndex *x,unsigned c,uint64_t sample,uint64_t *offset,uint32_t *bytes,size_t *bits){
    if(!x||c>=x->classes||!offset||!bytes||!bits||sample>=x->track[c]->n)return 0;
    const Sample *s=&x->track[c]->list[sample];*offset=s->off;*bytes=s->size;*bits=(size_t)s->size*8u-s->padding;return 1;
}
/* Keep every still-possible current fractional phase, inclusively. A run
 * of q ticks can only advance without a carry; a run of q+1 ticks can only
 * retreat after carrying on every sample. Both operations preserve a single
 * interval, so even long stts runs need constant time and no allocation.
 * This admits floor/ceil/nearest or another fixed initial rounding phase,
 * without choosing a phase prematurely or resetting it at moof boundaries. */
static int esc_clock_run(uint32_t q,uint32_t rem,uint32_t rate,uint32_t count,uint32_t delta,uint32_t *lo,uint32_t *hi){
    if(delta==q){
        uint64_t advance=(uint64_t)count*rem;
        if(advance>=rate||*lo>=rate-advance)return 0;
        uint32_t limit=(uint32_t)(rate-advance-1u);
        if(*hi>limit)*hi=limit;
        *lo+=(uint32_t)advance;*hi+=(uint32_t)advance;
    }else if((uint64_t)delta==(uint64_t)q+1u){
        uint64_t retreat=(uint64_t)count*(rate-rem);
        if(retreat>*hi)return 0;
        if(*lo<retreat)*lo=(uint32_t)retreat;
        *lo-=(uint32_t)retreat;*hi-=(uint32_t)retreat;
    }else return 0;
    return 1;
}
/* Exact rescaling without overflowing value*rate or rounding an edit to
 * another PCM sample. Nonintegral edit boundaries are not supported. */
static int esc_edit_samples(uint64_t value,uint32_t scale,uint32_t rate,uint64_t *samples){
    if(!scale)return 0;
    uint64_t whole=value/scale,part=(value%scale)*rate;
    if(part%scale||whole>UINT64_MAX/rate)return 0;
    uint64_t base=whole*rate,tail=part/scale;
    if(base>UINT64_MAX-tail)return 0;
    *samples=base+tail;return 1;
}
static int esc_unique_child(View parent,uint32_t type,View *out){
    size_t pos=0;Box box;int seen=0;
    while(next_box(parent,&pos,&box))if(box.type==type){
        if(seen)return -1;
        out->p=parent.p+box.payload;out->n=box.end-box.payload;seen=1;
    }
    return pos==parent.n?seen:-1;
}
/* A fixed composition shift is shared by every AU/class. Convert signed
 * v1 or unsigned v0 ticks exactly, without implementation-defined casts. */
static int esc_composition_samples(uint32_t raw,unsigned version,uint32_t scale,uint32_t rate,int64_t *offset){
    int negative=version&&(raw&0x80000000u);uint64_t magnitude=negative?(uint64_t)(UINT32_MAX-raw)+1u:raw,value;
    if(!esc_edit_samples(magnitude,scale,rate,&value)||value>(uint64_t)INT64_MAX)return 0;
    *offset=negative?-(int64_t)value:(int64_t)value;return 1;
}
/* One AU per layer per decode time. Require exact ticks and a single
 * description per track before pairing samples by ordinal. */
static int stack_clock(View trak,const SautiAacMp4Info *mi,size_t count){
    View mdia,mdhd,minf,stbl,stsd,stts,stsc,unused;
    if(esc_unique_child(trak,FOURCC('e','d','t','s'),&unused)!=0 ||
       esc_unique_child(trak,FOURCC('m','d','i','a'),&mdia)!=1 ||
       esc_unique_child(mdia,FOURCC('m','d','h','d'),&mdhd)!=1 ||
       mdhd.n<24 || mdhd.p[0]>1 || (mdhd.p[0] && mdhd.n<36) ||
       be32(mdhd.p+(mdhd.p[0]?20:12))!=mi->sample_rate ||
       esc_unique_child(mdia,FOURCC('m','i','n','f'),&minf)!=1 ||
       esc_unique_child(minf,FOURCC('s','t','b','l'),&stbl)!=1 ||
       esc_unique_child(stbl,FOURCC('c','t','t','s'),&unused)!=0 ||
       esc_unique_child(stbl,FOURCC('s','t','s','d'),&stsd)!=1 ||
       stsd.n<8 || be32(stsd.p+4)!=1 ||
       esc_unique_child(stbl,FOURCC('s','t','s','c'),&stsc)!=1 ||
       esc_unique_child(stbl,FOURCC('s','t','t','s'),&stts)!=1 ||
       stts.n<8 || stsc.n<8 || be32(stsc.p) || be32(stts.p) ||
       (stsc.n-8)%12 || (stsc.n-8)/12!=be32(stsc.p+4) || (stts.n-8)%8 || (stts.n-8)/8!=be32(stts.p+4))return 0;
    if(!count){
        View sizes,offsets;
        return stsc.n==8 && stts.n==8 &&
               esc_unique_child(stbl,FOURCC('s','t','s','z'),&sizes)==1 &&
               sizes.n==12 && !be32(sizes.p+8) &&
               esc_unique_child(stbl,FOURCC('s','t','c','o'),&offsets)==1 &&
               offsets.n==8 && !be32(offsets.p+4);
    }
    if(stsc.n<20 || stts.n<16)return 0;
    for(size_t i=8;i<stsc.n;i+=12)
        if(be32(stsc.p+i+8)!=1 || (i==8?be32(stsc.p+i)!=1:be32(stsc.p+i)<=be32(stsc.p+i-12)))return 0;
    for(size_t i=8;i<stts.n;i+=8){
        uint32_t n=be32(stts.p+i);
        if(!n || n>count || be32(stts.p+i+4)!=(mi->frame480?960u:1024u))return 0;
        count-=n;
    }
    return count==0;
}

static int stack_sizes(const SautiAacMp4Index *base,size_t first){
    for(size_t k=first;k<base->n;k++){
        size_t used=2u*base->layers;
        for(unsigned i=0;i<base->layers;i++){
            const Sample *sample=&(i?base->extra[i-1]:base)->list[k];
            if(!sample->size || sample->size>8184 || sample->size>49152-used)return 0;
            used+=sample->size;
        }
    }
    return 1;
}

static int stack_attach(SautiAacMp4Index *base,View moov,const SautiAacMp4Info *mi){
    View tracks[8];
    uint32_t ids[8],parents[8];
    unsigned count=0;
    size_t pos=0;
    Box b;
    while(next_box(moov,&pos,&b)){
        if(b.type!=FOURCC('t','r','a','k'))continue;
        View trak={moov.p+b.payload,b.end-b.payload},tref,dpnd;
        if(!trak_is_soun(trak))continue;
        if(count==8)return 0;
        tracks[count]=trak;
        ids[count]=box_track_id(trak);
        parents[count]=0;
        int have=esc_unique_child(trak,FOURCC('t','r','e','f'),&tref);
        if(have<0)return 0;
        if(have){
            if(esc_unique_child(tref,FOURCC('d','p','n','d'),&dpnd)!=1 ||
               dpnd.n!=4 || !(parents[count]=be32(dpnd.p)))return 0;
        }
        count++;
    }
    if(pos!=moov.n || !count)return 0;
    if(count==1)return !parents[0];
    if((!base->has_mvex && !base->n) || mi->ep_config || mi->skip_samples || mi->duration_samples)return 0;
    for(unsigned i=0;i<count;i++){
        View tkhd;
        if(!ids[i] || esc_unique_child(tracks[i],FOURCC('t','k','h','d'),&tkhd)!=1 ||
           tkhd.p[0]>1 || !stack_clock(tracks[i],mi,base->n))return 0;
        for(unsigned j=0;j<i;j++)if(ids[i]==ids[j] || parents[i]==parents[j])return 0;
    }
    uint32_t parent=0;
    for(unsigned layer=0;layer<count;layer++){
        unsigned i=0;
        while(i<count && parents[i]!=parent)i++;
        if(i==count)return 0;
        parent=ids[i];
        SautiAacMp4Info child;
        if(!layer){
            if(parent!=base->track_id)return 0;
            child=*mi;
        }else{
            SautiAacMp4Index *x=index_new(&base->a,moov.p,moov.n,&child,0,NULL,parent,layer);
            if(!x)return 0;
            base->extra[layer-1]=x;
            if(x->n!=base->n || child.aot!=20 || child.ep_config ||
               child.sample_rate!=mi->sample_rate || child.channel_config!=mi->channel_config ||
               child.frame480!=mi->frame480)return 0;
        }
        if(sauti_aac_scalable_er_layer_config(child.asc,child.asc_len,layer,&base->configs[layer],NULL)!=1)return 0;
    }
    if(base->has_mvex){
        View mvex;
        if(esc_unique_child(moov,FOURCC('m','v','e','x'),&mvex)!=1)return 0;
        size_t at=0;
        unsigned seen=0;
        while(next_box(mvex,&at,&b)){
            if(b.type!=FOURCC('t','r','e','x'))continue;
            const uint8_t *q=mvex.p+b.payload;
            if(b.end-b.payload!=24 || be32(q))return 0;
            for(unsigned i=0;i<count;i++){
                SautiAacMp4Index *track=i?base->extra[i-1]:base;
                if(be32(q+4)!=track->track_id)continue;
                if((seen&(1u<<i)) || be32(q+8)!=1)return 0;
                seen|=1u<<i;
                track->trex_duration=be32(q+12);
                track->stack_duration=mi->frame480?960:1024;
            }
        }
        if(at!=mvex.n || seen!=(1u<<count)-1)return 0;
        base->stack_time=(uint64_t)base->n*base->stack_duration;
    }
    base->layers=count;
    return stack_sizes(base,0);
}

unsigned sauti_aac_mp4_er_stack(const SautiAacMp4Index *x,const SautiAacErScalableConfig **cfg){
    if(cfg)*cfg=x && x->layers?x->configs:NULL;
    return x?x->layers:0;
}
int sauti_aac_mp4_layer_get(const SautiAacMp4Index *x,unsigned layer,uint64_t sample,
                            uint64_t *offset,uint32_t *bytes){
    if(!x || (layer && layer>=x->layers))return 0;
    return sauti_aac_mp4_index_get(layer?x->extra[layer-1]:x,sample,offset,bytes);
}

static int esc_track_composition(View stbl,size_t samples,uint32_t scale,uint32_t rate,int64_t *offset){
    View ctts;*offset=0;
    int have=esc_unique_child(stbl,FOURCC('c','t','t','s'),&ctts);
    if(have<=0)return have==0;
    if(ctts.n<8u||(be32(ctts.p)!=0u&&be32(ctts.p)!=0x1000000u))return 0;
    uint32_t entries=be32(ctts.p+4);uint64_t units=0;
    if((size_t)entries!=(ctts.n-8u)/8u||(ctts.n-8u)%8u)return 0;
    for(uint32_t i=0;i<entries;i++){
        uint32_t n=be32(ctts.p+8u+(size_t)i*8u);int64_t value;
        if(!n||n>samples-units||!esc_composition_samples(be32(ctts.p+12u+(size_t)i*8u),ctts.p[0],scale,rate,&value)||
           (i&&value!=*offset))return 0;
        *offset=value;units+=n;
    }
    return units==samples;
}
/* edit_start - (decode_origin + composition), including negative first PTS,
 * without forming a signed/overflowing absolute presentation timestamp. */
static int esc_relative_edit(uint64_t start,uint64_t origin,int64_t composition,uint64_t duration,uint64_t *skip){
    uint64_t value;
    if(composition>=0){
        uint64_t shift=(uint64_t)composition;
        if(start<origin||start-origin<shift)return 0;
        value=start-origin-shift;
    }else{
        uint64_t shift=(uint64_t)(-(composition+1))+1u;
        if(start>=origin){if(start-origin>UINT64_MAX-shift)return 0;value=start-origin+shift;}
        else{if(origin-start>shift)return 0;value=shift-(origin-start);}
    }
    if(value>UINT64_MAX-duration)return 0;
    *skip=value;return 1;
}
/* Positive contiguous unit-rate segments collapse to one PCM range. Each
 * boundary must resolve exactly; no empty/dwell/repeated/reordered audio. */
static int esc_track_edit(View moov,View trak,uint32_t media_scale,uint32_t rate,uint64_t *skip,uint64_t *duration){
    View edts,elst,mvhd;*skip=*duration=0;
    int have=esc_unique_child(trak,FOURCC('e','d','t','s'),&edts);
    if(have<=0)return have==0;
    if(esc_unique_child(edts,FOURCC('e','l','s','t'),&elst)!=1||elst.n<8u||
       (be32(elst.p)!=0u&&be32(elst.p)!=0x1000000u)||
       esc_unique_child(moov,FOURCC('m','v','h','d'),&mvhd)!=1||mvhd.n<20u||
       (be32(mvhd.p)!=0u&&be32(mvhd.p)!=0x1000000u)||
       (mvhd.p[0]&&mvhd.n<32u))return 0;
    uint32_t movie_scale=be32(mvhd.p+(mvhd.p[0]?20u:12u));
    unsigned v=elst.p[0];size_t width=v?20u:12u;uint32_t count=be32(elst.p+4);
    if(!count||(size_t)count!=(elst.n-8u)/width||(elst.n-8u)%width)return 0;
    uint64_t movie_total=0;
    for(uint32_t i=0;i<count;i++){
        const uint8_t *q=elst.p+8u+(size_t)i*width;
        uint64_t segment=v?be64(q):be32(q),start=v?be64(q+8u):be32(q+4u),begin,length;
        if((v?(start>>63):(start>>31))||be32(q+(v?16u:8u))!=0x10000u||!segment||
           !esc_edit_samples(start,media_scale,rate,&begin)||
           !esc_edit_samples(segment,movie_scale,rate,&length)||!length||
           segment>UINT64_MAX-movie_total||begin>UINT64_MAX-length)return 0;
        if(!i)*skip=begin;
        else if(*skip>UINT64_MAX-*duration||begin!=*skip+*duration)return 0;
        if(length>UINT64_MAX-*duration)return 0;
        *duration+=length;movie_total+=segment;
    }
    return 1;
}
SautiAacMp4EscIndex *sauti_aac_mp4_esc_index_new(const SautiAacMp4Alloc *a,const uint8_t *data,size_t size,SautiAacMp4Info *info){
    View moov={data,size},v;size_t pos=0;Box box;SautiAacMp4Info common={0};
    if(!a||!a->alloc||!a->free||!data||!info)return NULL;
    SautiAacMp4EscIndex *x=a->alloc(a->user,sizeof *x);if(!x)return NULL;
    memset(x,0,sizeof *x);x->a=*a;x->fragmented=find_child(moov,FOURCC('m','v','e','x'),&v);
    while(next_box(moov,&pos,&box)){
        if(box.type!=FOURCC('t','r','a','k'))continue;
        SautiAacMp4Info mi={0};int oom=0;SautiAacMp4Index *t=index_new(a,data+box.start,box.end-box.start,&mi,1,&oom,0,0);
        if(oom)goto fail;
        if(!t)continue;
        if(x->classes==6){sauti_aac_mp4_index_free(t);goto fail;}
        unsigned c=x->classes++;x->track[c]=t;x->id[c]=t->track_id;
        if(!t->track_id||(!t->n&&!x->fragmented)||mi.aot!=22u)goto fail;
        for(unsigned j=0;j<c;j++)if(x->id[j]==x->id[c])goto fail;
        if(!c)common=mi;
        else if(common.asc_len!=mi.asc_len||memcmp(common.asc,mi.asc,mi.asc_len)||t->n!=x->track[0]->n)goto fail;
        View trak={data+box.payload,box.end-box.payload},mdia,minf,stbl,mdhd,stts,tref,dpnd;
        if(!find_child(trak,FOURCC('m','d','i','a'),&mdia)||
           !find_child(mdia,FOURCC('m','d','h','d'),&mdhd)||mdhd.n<4u||(be32(mdhd.p)&0xffffffu)||
           (mdhd.p[0]==0?mdhd.n<24u:mdhd.p[0]==1?mdhd.n<36u:1)||
           !find_child(mdia,FOURCC('m','i','n','f'),&minf)||!find_child(minf,FOURCC('s','t','b','l'),&stbl)||
           !find_child(stbl,FOURCC('s','t','t','s'),&stts)||stts.n<8u||be32(stts.p)!=0)goto fail;
        x->timescale[c]=be32(mdhd.p+(mdhd.p[0]?20u:12u));
        uint64_t ticks=(uint64_t)(mi.frame480?960u:1024u)*x->timescale[c];
        if(!x->timescale[c]||ticks/mi.sample_rate>UINT32_MAX)goto fail;
        x->frame_ticks[c]=(uint32_t)(ticks/mi.sample_rate);x->remainder[c]=(uint32_t)(ticks%mi.sample_rate);
        /* Coarse clocks may assign zero ticks to an AU. Count/byte progress
         * is independent of DTS; the phase interval still enforces cadence. */
        x->phase_hi[c]=mi.sample_rate-1u;
        uint64_t skip=0,duration=0;
        if(!esc_track_edit(moov,trak,x->timescale[c],mi.sample_rate,&skip,&duration)||
           (duration&&skip>UINT64_MAX-duration))goto fail;
        if(c&&(skip!=common.skip_samples||duration!=common.duration_samples))goto fail;
        if(!c){common.skip_samples=skip;common.duration_samples=duration;}
        if(!t->n){
            View sizes,chunk,map;int compact=0;
            if(!(find_child(stbl,FOURCC('s','t','s','z'),&sizes)||(find_child(stbl,FOURCC('s','t','z','2'),&sizes)&&(compact=1)))||
               sizes.n!=12u||be32(sizes.p)!=0||be32(sizes.p+8)!=0||
               (compact&&(sizes.p[7]!=4u&&sizes.p[7]!=8u&&sizes.p[7]!=16u))||
               !find_child(stbl,FOURCC('s','t','s','c'),&map)||map.n!=8u||be32(map.p)||be32(map.p+4)||
               !(find_child(stbl,FOURCC('s','t','c','o'),&chunk)||find_child(stbl,FOURCC('c','o','6','4'),&chunk))||
               chunk.n!=8u||be32(chunk.p)||be32(chunk.p+4))goto fail;
        }
        uint32_t entries=be32(stts.p+4);uint64_t units=0;
        if((!entries&&t->n)||(size_t)entries!=(stts.n-8u)/8u||(stts.n-8u)%8u)goto fail;
        for(uint32_t j=0;j<entries;j++){
            uint32_t n=be32(stts.p+8u+j*8u),delta=be32(stts.p+12u+j*8u);
            if(!n||n>t->n-units)goto fail;
            if(!esc_clock_run(x->frame_ticks[c],x->remainder[c],mi.sample_rate,n,delta,
                              &x->phase_lo[c],&x->phase_hi[c]))goto fail;
            uint64_t elapsed=(uint64_t)n*delta;
            if(x->next_time[c]>UINT64_MAX-elapsed)goto fail;
            x->next_time[c]+=elapsed;units+=n;
        }
        if(units!=t->n)goto fail;
        int64_t composition;
        if(!esc_track_composition(stbl,t->n,x->timescale[c],mi.sample_rate,&composition))goto fail;
        if(t->n){
            if(x->composition_known&&composition!=x->composition)goto fail;
            x->composition=composition;x->composition_known=1;
        }
        if(find_child(trak,FOURCC('t','r','e','f'),&tref)&&find_child(tref,FOURCC('d','p','n','d'),&dpnd)){
            if(dpnd.n!=4u||!(x->depends[c]=be32(dpnd.p)))goto fail;
        }
        View pad;
        if(find_child(stbl,FOURCC('p','a','d','b'),&pad)){
            if(pad.n<8u||be32(pad.p)!=0||be32(pad.p+4)!=t->n||pad.n-8u!=(t->n+1u)/2u)goto fail;
            for(size_t j=0;j<t->n;j++){
                uint8_t pair=pad.p[8u+j/2u];if(pair&0x88u)goto fail;
                t->list[j].padding=(pair>>((j&1u)?4u:0u))&7u;
            }
            if((t->n&1u)&&(pad.p[pad.n-1u]&0xf0u))goto fail;
        }
        for(size_t j=0;j<t->n;j++)if(!t->list[j].size||t->list[j].size>2047u||t->list[j].padding>=t->list[j].size*8u||t->list[j].off>(uint64_t)INT64_MAX-t->list[j].size)goto fail;
    }
    if(!x->classes)goto fail;
    /* Track order is not class order: require one unambiguous dependency chain. */
    uint32_t previous=0;
    for(unsigned c=0;c<x->classes;c++){
        unsigned found=x->classes;
        for(unsigned j=c;j<x->classes;j++)if(x->depends[j]==previous){if(found!=x->classes)goto fail;found=j;}
        if(found==x->classes)goto fail;
        SautiAacMp4Index *t=x->track[c];x->track[c]=x->track[found];x->track[found]=t;
        uint32_t id=x->id[c],dep=x->depends[c];x->id[c]=x->id[found];x->depends[c]=x->depends[found];x->id[found]=id;x->depends[found]=dep;
        uint32_t scale=x->timescale[c],ticks=x->frame_ticks[c];
        x->timescale[c]=x->timescale[found];x->frame_ticks[c]=x->frame_ticks[found];
        x->timescale[found]=scale;x->frame_ticks[found]=ticks;
        uint32_t rem=x->remainder[c],lo=x->phase_lo[c],hi=x->phase_hi[c];uint64_t time=x->next_time[c];
        x->remainder[c]=x->remainder[found];x->phase_lo[c]=x->phase_lo[found];x->phase_hi[c]=x->phase_hi[found];x->next_time[c]=x->next_time[found];
        x->remainder[found]=rem;x->phase_lo[found]=lo;x->phase_hi[found]=hi;x->next_time[found]=time;
        previous=x->id[c];
    }
    if(x->fragmented){
        View mvex;size_t at=0;Box child;unsigned seen=0;
        if(!find_child(moov,FOURCC('m','v','e','x'),&mvex))goto fail;
        while(next_box(mvex,&at,&child))if(child.type==FOURCC('t','r','e','x')){
            const uint8_t *q=mvex.p+child.payload;size_t n=child.end-child.payload;
            if(n!=24u||be32(q)!=0)goto fail;
            for(unsigned c=0;c<x->classes;c++)if(be32(q+4)==x->id[c]){
                if((seen&(1u<<c))||be32(q+8)!=1u)goto fail;
                seen|=1u<<c;x->duration[c]=be32(q+12);x->track[c]->trex_size=be32(q+16);x->flags[c]=be32(q+20);
            }
        }
        if(at!=mvex.n||seen!=(1u<<x->classes)-1u)goto fail;
    }
    x->rate=common.sample_rate;
    x->edit_start=common.skip_samples;x->edit_duration=common.duration_samples;x->edit_skip=common.skip_samples;
    x->clock_known=x->track[0]->n!=0;
    if(x->edit_duration&&x->clock_known){
        uint64_t total=(uint64_t)x->track[0]->n*(common.frame480?960u:1024u);
        if(!esc_relative_edit(x->edit_start,0,x->composition,x->edit_duration,&x->edit_skip)||
           (!x->fragmented&&(x->edit_skip>=total||x->edit_duration>total-x->edit_skip)))goto fail;
    }
    *info=common;return x;
fail:sauti_aac_mp4_esc_index_free(x);return NULL;
}
int sauti_aac_mp4_esc_index_composition_offset(const SautiAacMp4EscIndex *x,int64_t *offset){
    if(!x||!offset||!x->composition_known)return 0;
    *offset=x->composition;return 1;
}
int sauti_aac_mp4_esc_index_trim(const SautiAacMp4EscIndex *x,uint64_t *skip,uint64_t *duration){
    if(!x||!skip||!duration||!x->edit_duration||!x->clock_known)return 0;
    *skip=x->edit_skip;*duration=x->edit_duration;return 1;
}
int sauti_aac_mp4_esc_index_has_fragments(const SautiAacMp4EscIndex *x){return x&&x->fragmented;}
void sauti_aac_mp4_esc_index_forget_units(SautiAacMp4EscIndex *x){
    if(x)for(unsigned c=0;c<x->classes;c++)x->track[c]->n=0;
}
/* Bounds of a nonnegative origin, with explicit open/closed endpoints.
 * top represents the whole second UINT64_MAX+1 without overflowing. */
typedef struct { uint64_t whole,num,den;unsigned top,closed; } EscTimeBound;
typedef struct { EscTimeBound lo,hi;int known; } EscOriginCell;
static EscTimeBound esc_origin_bound(uint64_t time,uint32_t scale,unsigned mode,unsigned upper){
    EscTimeBound b={time/scale,time%scale,scale,0u,mode==1u?upper:!upper};
    int adjust=mode==0u?(int)upper:mode==1u?(upper?0:-1):(upper?1:-1);
    if(mode==2u){b.num*=2u;b.den*=2u;}
    if(adjust<0){
        if(b.num)b.num--;
        else if(b.whole){b.whole--;b.num=b.den-1u;}
        else b.closed=1u; /* intersect the lower cell boundary with time >= 0 */
    }else if(adjust>0){
        if(++b.num==b.den){b.num=0;if(b.whole==UINT64_MAX)b.top=1u;else b.whole++;}
    }
    return b;
}
/* Continued-fraction ordering avoids multiplying 33-bit half-tick values.
 * No floating point, extended integer type, or cross-product overflow. */
static int esc_bound_compare(EscTimeBound a,EscTimeBound b){
    if(a.top!=b.top)return a.top?1:-1;
    if(a.whole!=b.whole)return a.whole>b.whole?1:-1;
    int direction=1;
    for(;;){
        uint64_t aq=a.num/a.den,bq=b.num/b.den;
        if(aq!=bq)return direction*(aq>bq?1:-1);
        uint64_t ar=a.num%a.den,br=b.num%b.den;
        if(!ar||!br)return direction*((ar!=0)-(br!=0));
        a.num=a.den;a.den=ar;b.num=b.den;b.den=br;direction=-direction;
    }
}
static int esc_origin_intersect(EscOriginCell *cell,uint64_t time,uint32_t scale,unsigned mode){
    EscTimeBound lo=esc_origin_bound(time,scale,mode,0u),hi=esc_origin_bound(time,scale,mode,1u);
    if(!cell->known){cell->lo=lo;cell->hi=hi;cell->known=1;}
    else{
        int cmp=esc_bound_compare(lo,cell->lo);
        if(cmp>0)cell->lo=lo;else if(!cmp)cell->lo.closed&=lo.closed;
        cmp=esc_bound_compare(hi,cell->hi);
        if(cmp<0)cell->hi=hi;else if(!cmp)cell->hi.closed&=hi.closed;
    }
    int cmp=esc_bound_compare(cell->lo,cell->hi);
    return cmp<0||(!cmp&&cell->lo.closed&&cell->hi.closed);
}
int sauti_aac_mp4_esc_index_add_moof(SautiAacMp4EscIndex *x,uint64_t start,const uint8_t *data,size_t size){
    if(!x||!x->fragmented||!data||start>(uint64_t)INT64_MAX)return 0;
    size_t before[6],pos=0;uint64_t added=0,ends[6],edit_origin=0;uint32_t lows[6],highs[6];int have_edit_origin=0,composition_known=x->composition_known;int64_t composition=x->composition;unsigned seen=0,modes=7u;EscOriginCell origins[3]={0};View moof={data,size};Box box;
    for(unsigned c=0;c<x->classes;c++)before[c]=x->track[c]->n;
    while(next_box(moof,&pos,&box))if(box.type==FOURCC('t','r','a','f')){
        View traf={data+box.payload,box.end-box.payload},tfhd,tfdt;unsigned cls=x->classes;
        if(!find_child(traf,FOURCC('t','f','h','d'),&tfhd)||tfhd.n<8u)goto fail;
        for(unsigned c=0;c<x->classes;c++)if(be32(tfhd.p+4)==x->id[c])cls=c;
        if(cls==x->classes)continue;
        if(seen&(1u<<cls))goto fail;
        seen|=1u<<cls;
        uint32_t flags=be32(tfhd.p),duration=x->duration[cls],bytes=x->track[cls]->trex_size,sample_flags=x->flags[cls];
        uint64_t base=start,cursor=0;int have_cursor=0;size_t at=8u;
        if((flags&~0x2003bu)||(!(flags&1u)&&!(flags&0x20000u)))goto fail;
#define ESC_FIELD(width) do{if(at>tfhd.n||(width)>tfhd.n-at)goto fail;}while(0)
        if(flags&1u){ESC_FIELD(8u);base=be64(tfhd.p+at);at+=8u;if(base>(uint64_t)INT64_MAX)goto fail;}
        if(flags&2u){ESC_FIELD(4u);if(be32(tfhd.p+at)!=1u)goto fail;at+=4u;}
        if(flags&8u){ESC_FIELD(4u);duration=be32(tfhd.p+at);at+=4u;}
        if(flags&16u){ESC_FIELD(4u);bytes=be32(tfhd.p+at);at+=4u;}
        if(flags&32u){ESC_FIELD(4u);sample_flags=be32(tfhd.p+at);at+=4u;}
#undef ESC_FIELD
        if(at!=tfhd.n)goto fail;
        uint64_t time=x->next_time[cls];
        if(find_child(traf,FOURCC('t','f','d','t'),&tfdt)){
            if(tfdt.n==8u&&be32(tfdt.p)==0)time=be32(tfdt.p+4);
            else if(tfdt.n==12u&&be32(tfdt.p)==0x1000000u)time=be64(tfdt.p+4);
            else goto fail;
            }
        /* Normalize an absolute media edit only when every class describes
         * exactly the same origin on the core PCM sample grid. */
        if(x->edit_duration&&!x->clock_known){
            uint64_t origin;
            if(!esc_edit_samples(time,x->timescale[cls],x->rate,&origin)||
               (have_edit_origin&&origin!=edit_origin))goto fail;
            edit_origin=origin;have_edit_origin=1;
        }
        if(x->clock_known&&time!=x->next_time[cls])goto fail;
        /* One rounding convention must explain all initial class clocks:
         * 0=floor, 1=ceil, 2=nearest with ties upward. No per-class switching.
         * After anchoring, only exact per-class continuity is allowed. */
        if(!x->clock_known){
            for(unsigned mode=0;mode<3u;mode++)if((modes&(1u<<mode))&&
                !esc_origin_intersect(&origins[mode],time,x->timescale[cls],mode))modes&=~(1u<<mode);
            if(!modes)goto fail;
        }
        uint64_t end_time=time;uint32_t lo=x->phase_lo[cls],hi=x->phase_hi[cls];
        size_t hp=0;Box child;unsigned runs=0,headers=0,times=0;
        while(next_box(traf,&hp,&child)){
            if(child.type==FOURCC('t','f','h','d')){if(++headers>1u)goto fail;}
            if(child.type==FOURCC('t','f','d','t')){if(++times>1u)goto fail;}
            if(child.type!=FOURCC('t','r','u','n'))continue;
            if(headers!=1u)goto fail;
            runs++;
            const uint8_t *q=traf.p+child.payload;size_t n=child.end-child.payload,o=8u;
            if(n<8u)goto fail;
            uint32_t f=be32(q),count=be32(q+4),first_flags=sample_flags;
            if((f&~0x1000f05u)||!count||count>MAX_SAMPLES-x->track[cls]->n||((f&4u)&&(f&0x400u)))goto fail;
            if(f&1u){
                if(n-o<4u)goto fail;
                int32_t delta=(int32_t)be32(q+o);o+=4u;
                if(delta<0){uint64_t magnitude=(uint64_t)(-(int64_t)delta);if(base<magnitude)goto fail;cursor=base-magnitude;}
                else{if(base>(uint64_t)INT64_MAX-(uint32_t)delta)goto fail;cursor=base+(uint32_t)delta;}
                have_cursor=1;
            }else if(!have_cursor){cursor=base;have_cursor=1;}
            if(f&4u){if(n-o<4u)goto fail;first_flags=be32(q+o);o+=4u;}
            size_t per=((f&0x100u)?4u:0u)+((f&0x200u)?4u:0u)+((f&0x400u)?4u:0u)+((f&0x800u)?4u:0u);
            if(per?(count>(n-o)/per||(size_t)count*per!=n-o):o!=n)goto fail;
            for(uint32_t sample=0;sample<count;sample++){
                const uint8_t *r=q+o+(size_t)sample*per;size_t ro=0;
                uint32_t d=duration,b=bytes,s=sample==0?first_flags:sample_flags;
                if(f&0x100u){d=be32(r+ro);ro+=4u;}
                if(f&0x200u){b=be32(r+ro);ro+=4u;}
                if(f&0x400u){s=be32(r+ro);ro+=4u;}
                int64_t shift;
                if(!esc_composition_samples((f&0x800u)?be32(r+ro):0u,f>>24,x->timescale[cls],x->rate,&shift)||
                   (composition_known&&shift!=composition))goto fail;
                composition=shift;composition_known=1;
                if(!esc_clock_run(x->frame_ticks[cls],x->remainder[cls],x->rate,1u,d,&lo,&hi)||
                   end_time>UINT64_MAX-d||!b||b>2047u||cursor>(uint64_t)INT64_MAX-b)goto fail;
                end_time+=d;
                if(!idx_add(x->track[cls],cursor,b))goto fail;
                x->track[cls]->list[x->track[cls]->n-1u].padding=(s>>17)&7u;cursor+=b;
            }
        }
        if(hp!=traf.n||!runs)goto fail;
        uint64_t units=x->track[cls]->n-before[cls];
        if(!added)added=units;else if(units!=added)goto fail;
        ends[cls]=end_time;lows[cls]=lo;highs[cls]=hi;
    }
    if(pos!=size||seen!=(1u<<x->classes)-1u||!added)goto fail;
    uint64_t edit_skip=x->edit_skip;
    if(x->edit_duration&&!x->clock_known&&
       !esc_relative_edit(x->edit_start,edit_origin,composition,x->edit_duration,&edit_skip))goto fail;
    for(unsigned c=0;c<x->classes;c++){x->next_time[c]=ends[c];x->phase_lo[c]=lows[c];x->phase_hi[c]=highs[c];}
    x->edit_skip=edit_skip;x->composition=composition;x->composition_known=composition_known;
    x->clock_known=1;
    return 1;
fail:for(unsigned c=0;c<x->classes;c++)x->track[c]->n=before[c];return 0;
}
/* Shared strict run parser for ER TwinVQ and ER Scalable tracks.
 * Only the latter bind each fragment to an exact sample clock. */
static int track_add_moof(SautiAacMp4Index *x,uint64_t start,const uint8_t *payload,size_t size,uint64_t expected_time){
    const size_t before=x->n; View moof={payload,size}; size_t pos=0; Box box;
    unsigned matching=0;
    while(next_box(moof,&pos,&box)){
        if(box.type!=FOURCC('t','r','a','f'))continue;
        View traf={moof.p+box.payload,box.end-box.payload};
        View header={NULL,0};size_t p=0;Box child;unsigned headers=0;
        while(next_box(traf,&p,&child))if(child.type==FOURCC('t','f','h','d')){
            headers++;header.p=traf.p+child.payload;header.n=child.end-child.payload;
        }
        if(p!=traf.n||headers!=1u||header.n<8u)goto fail;
        const uint8_t *h=header.p;
        if(be32(h+4)!=x->track_id)continue;
        matching++;
        uint32_t duration=x->trex_duration;
        if(x->stack_duration){
            View tfdt;
            if(matching!=1 || esc_unique_child(traf,FOURCC('t','f','d','t'),&tfdt)!=1)goto fail;
            if(tfdt.n==8 && !be32(tfdt.p)){
                if(be32(tfdt.p+4)!=expected_time)goto fail;
            }else if(tfdt.n==12 && be32(tfdt.p)==0x01000000u){
                if(be64(tfdt.p+4)!=expected_time)goto fail;
            }else goto fail;
        }
        uint32_t f=be32(h),bytes=x->trex_size;size_t o=8u;
        uint64_t base=start,cursor=0;int have_cursor=0,seen_header=0;unsigned runs=0;
        if(f&~0x03003bu)goto fail; /* version 0 and defined tfhd flags */
        if(f&1u){if(header.n-o<8u)goto fail;base=be64(h+o);o+=8u;}
        if(x->stack_duration && ((f&0x010000u) || !!(f&1u)==!!(f&0x020000u)))goto fail;
        if(f&2u){
            if(header.n-o<4 || (x->stack_duration && be32(h+o)!=1))goto fail;
            o+=4;
        }
        if(f&8u){
            if(header.n-o<4)goto fail;
            duration=be32(h+o);o+=4;
        }
        if(o>header.n)goto fail;
        if(f&0x10u){if(header.n-o<4u)goto fail;bytes=be32(h+o);o+=4u;}
        if(f&0x20u)o+=4u;
        if(o!=header.n)goto fail;
        p=0;
        while(next_box(traf,&p,&child)){
            if(child.type==FOURCC('t','f','h','d'))seen_header=1;
            if(child.type!=FOURCC('t','r','u','n'))continue;
            const uint8_t *q=traf.p+child.payload;size_t n=child.end-child.payload;
            if(!seen_header||n<8u)goto fail;
            uint32_t flags=be32(q),count=be32(q+4);o=8u;runs++;
            if((flags&~0x01000f05u)||((flags&4u)&&(flags&0x400u))||count>MAX_SAMPLES-x->n||((f&0x010000u)&&count))goto fail;
            if(x->stack_duration && (!count || (flags&0x800u) ||
               (!have_cursor && !(flags&1u) && !(f&1u))))goto fail;
            if(flags&1u){
                if(n-o<4u)goto fail;
                int32_t delta=(int32_t)be32(q+o);o+=4u;
                if(delta<0){uint64_t magnitude=(uint64_t)(-(int64_t)delta);if(base<magnitude)goto fail;cursor=base-magnitude;}
                else{if(base>UINT64_MAX-(uint32_t)delta)goto fail;cursor=base+(uint32_t)delta;}
                have_cursor=1;
            }else if(!have_cursor){cursor=base;have_cursor=1;}
            if(flags&4u)o+=4u;
            if(o>n)goto fail;
            size_t per=((flags&0x100u)?4u:0u)+((flags&0x200u)?4u:0u)+((flags&0x400u)?4u:0u)+((flags&0x800u)?4u:0u);
            if(per?(count>(n-o)/per||(size_t)count*per!=n-o):o!=n)goto fail;
            for(uint32_t i=0;i<count;i++){
                uint32_t sz=bytes;
                if(x->stack_duration && ((flags&0x100u)?be32(q+o+(size_t)i*per):duration)!=x->stack_duration)goto fail;
                if(flags&0x200u)sz=be32(q+o+(size_t)i*per+((flags&0x100u)?4u:0u));
                if(!sz||sz>8184u||cursor>UINT64_MAX-sz||!idx_add(x,cursor,sz))goto fail;
                cursor+=sz;
            }
        }
        if(!runs&&!(f&0x010000u))goto fail;
    }
    if(pos!=size||!matching)goto fail;
    return 1;
fail:x->n=before;return 0;
}
int sauti_aac_mp4_index_add_moof(SautiAacMp4Index *x,uint64_t box_start,const uint8_t *payload,size_t payload_size){
    if(!x||!payload||!x->track_id)return 0;
    if(x->tvq_ep1)return track_add_moof(x,box_start,payload,payload_size,0);
    if(x->layers){
        /* Commit the entire group or none. Keep the decode clock across
         * index_forget_units calls on a non-seekable input. */
        const size_t first=x->n;
        if(!x->stack_duration)return 0;
        for(unsigned i=0;i<x->layers;i++){
            SautiAacMp4Index *track=i?x->extra[i-1]:x;
            if(!track_add_moof(track,box_start,payload,payload_size,x->stack_time) ||
               track->n<=first || track->n!=x->n)goto rollback;
        }
        if(!stack_sizes(x,first) || (x->n-first)>(UINT64_MAX-x->stack_time)/x->stack_duration)goto rollback;
        x->stack_time+=(uint64_t)(x->n-first)*x->stack_duration;
        return 1;
rollback:
        x->n=first;
        for(unsigned i=1;i<x->layers;i++)x->extra[i-1]->n=first;
        return 0;
    }
    const size_t before=x->n;
    View moof={payload,payload_size};
    size_t mp=0;Box tf;
    while(next_box(moof,&mp,&tf)){
        if(tf.type!=FOURCC('t','r','a','f'))continue;
        View traf={moof.p+tf.payload,tf.end-tf.payload};
        size_t hp=0;Box hb;uint64_t base=box_start,cursor=0;int have_cursor=0;
        uint32_t def_size=x->trex_size;int mine=0;
        while(next_box(traf,&hp,&hb)){
            const uint8_t *q=traf.p+hb.payload;const size_t qn=hb.end-hb.payload;
            if(hb.type==FOURCC('t','f','h','d')&&qn>=8u){
                const uint32_t flags=be32(q)&0xffffffu;size_t o=8u;
                if(be32(q+4)!=x->track_id)break;
                mine=1;
                if(flags&0x1u){if(qn<o+8u)break;base=be64(q+o);o+=8u;}
                if(flags&0x2u)o+=4u;
                if(flags&0x8u)o+=4u;
                if(flags&0x10u){if(qn<o+4u)break;def_size=be32(q+o);o+=4u;}
            }else if(hb.type==FOURCC('t','r','u','n')&&mine&&qn>=8u){
                const uint32_t flags=be32(q)&0xffffffu,cnt=be32(q+4);size_t o=8u;
                if(flags&0x1u){if(qn<o+4u)break;cursor=(uint64_t)((int64_t)base+(int32_t)be32(q+o));have_cursor=1;o+=4u;}
                else if(!have_cursor){cursor=base;have_cursor=1;}
                if(flags&0x4u)o+=4u;
                const size_t per=((flags&0x100u)?4u:0u)+((flags&0x200u)?4u:0u)+((flags&0x400u)?4u:0u)+((flags&0x800u)?4u:0u);
                if(per&&(size_t)cnt>(qn-o)/per)break;
                for(uint32_t i=0;i<cnt;i++){
                    const uint8_t *r=q+o+(size_t)i*per;size_t ro=0;
                    if(flags&0x100u)ro+=4u;
                    uint32_t sz=def_size;
                    if(flags&0x200u){sz=be32(r+ro);}
                    if(!idx_add(x,cursor,sz)){x->n=before;return 0;}
                    cursor+=sz;
                }
            }
        }
    }
    return 1;
}

static void *sc_alloc(void *user,size_t size){(void)user;return malloc(size);}
static void sc_free(void *user,void *ptr){(void)user;free(ptr);}
SautiAacMp4Index *sauti_aac_mp4_scalable_index(const uint8_t *data,size_t size,SautiAacMp4Info *info){
    SautiAacMp4Alloc a={NULL,sc_alloc,sc_free};
    View file={data,size},moov;
    size_t pos=0;
    Box box;
    if(!data||!info||!find_child(file,FOURCC('m','o','o','v'),&moov))return NULL;
    SautiAacMp4Index *idx=sauti_aac_mp4_index_new(&a,moov.p,moov.n,info);
    if(!idx)return NULL;
    if(info->aot!=6u&&info->aot!=20u)goto fail;
    while(pos<size){
        if(!next_box(file,&pos,&box))goto fail;
        if(box.type==FOURCC('m','o','o','f') &&
           !sauti_aac_mp4_index_add_moof(idx,box.start,data+box.payload,box.end-box.payload))goto fail;
    }
    for(uint64_t i=0;i<sauti_aac_mp4_index_count(idx);i++){
        uint64_t off;
        uint32_t len;
        for(unsigned layer=0;layer<(idx->layers?idx->layers:1);layer++)
            if(!sauti_aac_mp4_layer_get(idx,layer,i,&off,&len)||!len||off>size||len>size-off)goto fail;
    }
    return idx;
fail:
    sauti_aac_mp4_index_free(idx);
    return NULL;
}
