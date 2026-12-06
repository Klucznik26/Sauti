/* LOAS/LATM -> ADTS dla AAC (patrz sauti_aac_latm.h).  Kazdy odczyt jest sprawdzany wzgledem rozmiaru elementu; zadnych wskaznikow poza bufor. */
#include "sauti_aac_latm.h"
#include "sauti_aac_er.h"
#include "sauti_aac_bsac.h"
#include "sauti_aac_twinvq.h"
#include "sauti_usac.h"
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *p; size_t nbits,pos; } Br;
static int get(Br *b,unsigned n,uint32_t *v){
    if(n>32u||b->nbits-b->pos<n)return 0;
    uint32_t r=0;
    for(unsigned i=0;i<n;i++){
        const size_t at=b->pos+i;
        r=(r<<1)|(uint32_t)((b->p[at>>3]>>(7u-(unsigned)(at&7u)))&1u);
    }
    b->pos+=n;*v=r;
    return 1;
}
static int skip(Br *b,uint64_t n){
    if(n>b->nbits-b->pos)return 0;
    b->pos+=(size_t)n;return 1;
}
/* LatmGetValue(): 2 bity = liczba bajtow - 1, potem tyle bajtow */
static int latm_value(Br *b,uint32_t *v){
    uint32_t bytes=0,x=0;
    if(!get(b,2,&bytes))return 0;
    *v=0;
    for(uint32_t i=0;i<=bytes;i++){if(!get(b,8,&x))return 0;*v=(*v<<8)|x;}
    return 1;
}
static const unsigned rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};

typedef struct {
    unsigned version;
    unsigned aot,rate_index,sample_rate,channel_config,sbr,ps;
    unsigned frame480;                                   /* AAC-LD / ELD (aot 23 / 39): ramka 480 zamiast 512 */
    unsigned sub_frames;
    unsigned frame_length_type,frame_bytes;
    unsigned usac_asc_bits;                              /* USAC (aot 42): dlugosc ASC w bitach i jego kopia wyrownana do bajtu (dla silnika) */
    uint8_t usac_asc[96];
    unsigned eld_asc_bits;                               /* AAC-ELD z SBR niskoopoznieniowym (aot 39, ld_sbr): dlugosc ASC w bitach i jego kopia (dla silnika) */
    uint8_t eld_asc[64];
    unsigned bsac_asc_bits;
    uint8_t bsac_asc[8];
    unsigned other_data;
    uint64_t other_bits;
    int have;
} Config;
static int config_equal(const Config *a,const Config *b){
    return a->version==b->version&&a->aot==b->aot&&a->rate_index==b->rate_index&&a->channel_config==b->channel_config&&
           a->frame_length_type==b->frame_length_type&&a->frame_bytes==b->frame_bytes&&
           a->sbr==b->sbr&&a->ps==b->ps&&a->frame480==b->frame480&&a->sub_frames==b->sub_frames&&a->other_data==b->other_data&&a->other_bits==b->other_bits&&
           a->usac_asc_bits==b->usac_asc_bits&&memcmp(a->usac_asc,b->usac_asc,sizeof(a->usac_asc))==0&&
           a->eld_asc_bits==b->eld_asc_bits&&memcmp(a->eld_asc,b->eld_asc,sizeof(a->eld_asc))==0&&
           a->bsac_asc_bits==b->bsac_asc_bits&&memcmp(a->bsac_asc,b->bsac_asc,sizeof(a->bsac_asc))==0;
}
static int get_aot(Br *b,unsigned *aot){
    uint32_t v=0,e=0;
    if(!get(b,5,&v))return 0;
    if(v==31u){if(!get(b,6,&e))return 0;v=32u+e;}
    *aot=v;return 1;
}
static int get_rate(Br *b,unsigned *index,unsigned *rate){
    uint32_t v=0,r=0;
    if(!get(b,4,&v))return 0;
    *index=v;
    if(v==15u){if(!get(b,24,&r))return 0;*rate=r;return 1;}
    if(v>12u)return 0;
    *rate=rates[v];return 1;
}
/* AudioSpecificConfig do konca (w tym GASpecificConfig i rozszerzenie SBR/PS zgodne wstecz).  Zwraca 1 i wypelnia c; 0 = nieobslugiwane albo blad. */
/* AAC-LD (23) / AAC-ELD (39) bez SBR: konfiguracja wg sauti_aac_er_asc_parse na skopiowanych, wyrownanych bitach; zwraca 1 i przesuwa czytnik o jej dlugosc */
static int parse_asc_er(Br *b,Config *c,unsigned aot){
    uint8_t buf[64];SautiAacErAsc er;size_t i;
    const size_t avail=b->nbits-b->pos;
    const size_t bits=avail<sizeof(buf)*8u?avail:sizeof(buf)*8u;
    memset(buf,0,sizeof(buf));
    { Br t=*b;for(i=0;i<bits;i++){uint32_t v=0;if(!get(&t,1,&v))return 0;if(v)buf[i>>3]|=(uint8_t)(0x80u>>(i&7u));} }
    if(sauti_aac_er_asc_parse(buf,(bits+7u)/8u,&er)!=1||(er.ld_sbr&&(aot!=39u||er.bits>sizeof(c->eld_asc)*8u))||(aot==19u&&er.frame480)||er.bits>bits||er.channel_config<1u||(er.channel_config>2u&&aot!=17u&&aot!=19u))return 0;
    if(er.ld_sbr){memset(c->eld_asc,0,sizeof(c->eld_asc));for(i=0;i<er.bits;i++)if(buf[i>>3]&(0x80u>>(i&7u)))c->eld_asc[i>>3]|=(uint8_t)(0x80u>>(i&7u));c->eld_asc_bits=er.bits;}
    if(!skip(b,er.bits))return 0;
    c->aot=aot;c->rate_index=er.rate_index;c->sample_rate=rates[er.rate_index];c->channel_config=er.channel_config;c->frame480=er.frame480;c->sbr=c->ps=0;
    return 1;
}
/* USAC: ASC wg sauti_usac_asc_parse_at; kopia bitow ASC (do 768) trafia do konfiguracji */
static int parse_asc_usac(Br *b,Config *c){
    SautiUsacConfig uc;size_t bits=0;
    if(sauti_usac_asc_parse_at(b->p,b->nbits/8u,b->pos,&uc,&bits)!=1||uc.channel_config<1u||uc.channel_config>7u||uc.aac_rate_index>12u||bits>sizeof(c->usac_asc)*8u||b->pos+bits>b->nbits)return 0;
    memset(c->usac_asc,0,sizeof(c->usac_asc));
    for(size_t i=0;i<bits;i++){
        const size_t p=b->pos+i;
        if((b->p[p>>3]>>(7u-(p&7u)))&1u)c->usac_asc[i>>3]|=(uint8_t)(0x80u>>(i&7u));
    }
    c->usac_asc_bits=(unsigned)bits;
    c->aot=42u;c->rate_index=uc.aac_rate_index;c->sample_rate=uc.sample_rate;c->channel_config=uc.channel_config;c->sbr=c->ps=0;c->frame480=0;
    b->pos+=bits;
    return 1;
}
/* BSAC ASC has no byte alignment in audioMuxVersion 0. Preserve only its
 * parsed bits, never the following LATM fields or their padding. */
static int parse_asc_bsac(Br *b,Config *c){
    uint8_t buf[8]={0};SautiAacBsacConfig bs;
    size_t bits=b->nbits-b->pos;
    if(bits>sizeof buf*8u)bits=sizeof buf*8u;
    for(size_t i=0;i<bits;i++){
        size_t at=b->pos+i;
        if((b->p[at/8u]>>(7u-at%8u))&1u)buf[i/8u]|=(uint8_t)(0x80u>>(i%8u));
    }
    if(sauti_aac_bsac_asc_parse(buf,(bits+7u)/8u,&bs)!=1||bs.bits>bits)return 0;
    memset(c->bsac_asc,0,sizeof c->bsac_asc);
    for(size_t i=0;i<bs.bits;i++)if(buf[i/8u]&(0x80u>>(i%8u)))c->bsac_asc[i/8u]|=(uint8_t)(0x80u>>(i%8u));
    c->bsac_asc_bits=(unsigned)bs.bits;c->aot=22u;c->rate_index=bs.rate_index;
    c->sample_rate=bs.sample_rate;c->channel_config=bs.channels;c->frame480=bs.frame_samples==960u;c->sbr=c->ps=0;
    b->pos+=bs.bits;return 1;
}
/* Base TwinVQ only. Keep the 16-bit (or explicit-rate 40-bit) ASC
 * separate from AAC's SBR/PS lookahead and from ER TwinVQ. */
static int parse_asc_twinvq(Br *b,Config *c){
    unsigned aot,index,rate;
    uint32_t chan,small,depends,ext;
    if(!get_aot(b,&aot)||aot!=7u||!get_rate(b,&index,&rate))return 0;
    if(index==15u){
        for(index=0;index<13u&&rates[index]!=rate;index++){}
        if(index==13u)return 0;
    }
    if(!get(b,4,&chan)||chan<1u||chan>2u||!get(b,1,&small)||
       !get(b,1,&depends)||depends||!get(b,1,&ext)||ext)return 0;
    c->aot=7u;c->rate_index=index;c->sample_rate=rate;c->channel_config=chan;
    c->frame480=small;c->sbr=c->ps=0;
    return 1;
}
/* ER TwinVQ, epConfig 0 only. Two classes and FEC stay out of this one-buffer path. */
static int parse_asc_ertvq(Br *b,Config *c){
    uint8_t buf[16]={0};SautiAacTwinVqErConfig er;size_t cursor=0;
    size_t bits=b->nbits-b->pos;
    if(bits>sizeof buf*8u)bits=sizeof buf*8u;
    for(size_t i=0;i<bits;i++){
        size_t at=b->pos+i;
        if((b->p[at/8u]>>(7u-at%8u))&1u)buf[i/8u]|=(uint8_t)(0x80u>>(i%8u));
    }
    if(sauti_aac_twinvq_er_asc_parse(buf,bits,&cursor,&er)!=1||er.bits>bits||er.extension||er.ep_config||er.channels<1u||er.channels>2u)return 0;
    if(!skip(b,er.bits))return 0;
    c->aot=21u;c->rate_index=er.rate_index;c->sample_rate=er.sample_rate;c->channel_config=er.channels;
    c->frame480=er.frame_samples==960u;c->sbr=c->ps=0;
    return 1;
}
static int aot_is_tvq(unsigned aot){return aot==7u||aot==21u;}
static int parse_asc(Br *b,Config *c){
    unsigned aot=0,ext_index=0,ext_rate=0;
    c->frame480=0;c->usac_asc_bits=0;c->eld_asc_bits=0;c->bsac_asc_bits=0;
    { Br peek=*b;unsigned a=0;if(get_aot(&peek,&a)&&a==7u)return parse_asc_twinvq(b,c); }
    { Br peek=*b;unsigned a=0;if(get_aot(&peek,&a)&&a==21u)return parse_asc_ertvq(b,c); }
    { Br peek=*b;unsigned a=0;if(get_aot(&peek,&a)&&a==22u)return parse_asc_bsac(b,c); }
    { Br peek=*b;unsigned a=0;if(get_aot(&peek,&a)&&a==42u)return parse_asc_usac(b,c); }
    { Br peek=*b;unsigned a=0;if(get_aot(&peek,&a)&&(a==17u||a==19u||a==23u||a==39u))return parse_asc_er(b,c,a); }
    if(!get_aot(b,&aot)||!get_rate(b,&c->rate_index,&c->sample_rate))return 0;
    if(c->rate_index>12u)return 0;                       /* czestotliwosc jawna: poza tablica ADTS */
    uint32_t chan=0,flag=0;
    if(!get(b,4,&chan))return 0;
    c->channel_config=chan;c->sbr=c->ps=0;
    if(aot==5u||aot==29u){
        c->sbr=1u;c->ps=aot==29u;
        if(!get_rate(b,&ext_index,&ext_rate)||!get_aot(b,&aot))return 0;
        if(aot==22u&&!get(b,4,&flag))return 0;
    }
    if(aot!=1u&&aot!=2u&&aot!=4u)return 0;              /* AAC Main, AAC LTP albo AAC-LC (rdzen) */
    c->aot=aot;
    /* GASpecificConfig */
    if(!get(b,1,&flag))return 0;
    if(flag&&(aot==4u||(aot==1u&&(c->channel_config<1u||c->channel_config>2u))))return 0;      /* 960 linii: AAC Main mono / stereo; LTP nie ma wariantu 960 */
    if(flag){                                            /* frameLengthFlag 1 = 960 linii: LC, mono i stereo (sauti_aac_lcn); SBR zglaszany w ASC jest tylko zapisany, a jednostki z SBR odrzuca dekoder */
        if(c->channel_config<1u||c->channel_config>2u)return 0;
        c->frame480=1u;
    }
    if(!get(b,1,&flag))return 0;
    if(flag&&!skip(b,14))return 0;                       /* dependsOnCoreCoder: coreCoderDelay */
    if(!get(b,1,&flag)||flag)return 0;                   /* extensionFlag: nie dla AOT 2 */
    if(c->channel_config==0u||c->channel_config>7u)return 0;   /* PCE w ASC: nieobslugiwane */
    /* rozszerzenie zgodne wstecz: sync 0x2B7, AOT 5, flaga SBR (+ czestotliwosc), sync 0x548, flaga PS */
    if(!c->sbr){
        Br t=*b;uint32_t sync=0,ext_aot=0,sbr=0;
        if(get(&t,11,&sync)&&sync==0x2b7u&&get(&t,5,&ext_aot)&&ext_aot==5u&&get(&t,1,&sbr)){
            c->sbr=sbr;
            if(sbr){
                if(!get_rate(&t,&ext_index,&ext_rate))return 0;
                const size_t save=t.pos;uint32_t s2=0,psf=0;
                if(get(&t,11,&s2)&&s2==0x548u&&get(&t,1,&psf))c->ps=psf;
                else t.pos=save;                                  /* bez PS: drugi sync nie jest czescia ASC */
            }
            *b=t;
        }
    }
    if(c->frame480)c->sbr=c->ps=0;                       /* 960: bez SBR / PS (rdzen LC 960; jednostki z SBR odrzuca sauti_aac_lcn jako nieobslugiwane) */
    return 1;
}
static int parse_stream_mux_config(Br *b,Config *c){
    uint32_t v=0,a=0,tmp=0,same=0,subs=0,prog=0,layer=0,ftype=0,other=0,crc=0;
    memset(c,0,sizeof(*c));
    if(!get(b,1,&v))return 0;
    c->version=v;
    if(v==1u){if(!get(b,1,&a)||a)return 0;}              /* audioMuxVersionA != 0: zarezerwowane */
    if(v==1u&&!latm_value(b,&tmp))return 0;              /* taraBufferFullness */
    if(!get(b,1,&same)||!same)return 0;                  /* allStreamsSameTimeFraming musi byc 1 */
    if(!get(b,6,&subs)||!get(b,4,&prog)||prog!=0u||!get(b,3,&layer)||layer!=0u)return 0;
    c->sub_frames=subs;
    if(v==0u){if(!parse_asc(b,c))return 0;}
    else{
        uint32_t len=0;
        if(!latm_value(b,&len))return 0;
        const size_t start=b->pos;
        if(!parse_asc(b,c))return 0;
        const size_t used=b->pos-start;
        if(used>len||!skip(b,len-used))return 0;         /* fillBits */
    }
    if(!get(b,3,&ftype))return 0;
    c->frame_length_type=ftype;
    if(ftype==0u){if(!get(b,8,&tmp))return 0;} /* latmBufferFullness */
    else if(ftype==1u && (c->aot==22u||aot_is_tvq(c->aot))){
        /* ISO/IEC 14496-3, 1.7.3.2: payload bits = 8*(frameLength+20).
         * The nine-bit field is neither a bit count nor a raw byte count. */
        if(!get(b,9,&tmp))return 0;
        c->frame_bytes=tmp+20u;
    }else return 0;
    if(!get(b,1,&other))return 0;
    c->other_data=other;
    if(other){
        if(v==1u){uint32_t n=0;if(!latm_value(b,&n))return 0;c->other_bits=n;}
        else{
            uint32_t esc=0,x=0;uint64_t n=0;
            do{if(!get(b,1,&esc)||!get(b,8,&x))return 0;n=(n<<8)|x;if(n>(1u<<24))return 0;}while(esc);
            c->other_bits=n;
        }
    }
    if(!get(b,1,&crc))return 0;
    if(crc&&!get(b,8,&tmp))return 0;
    c->have=1;
    return 1;
}
int sauti_aac_latm_probe(const uint8_t *data,size_t size){
    if(!data||size<6u||data[0]!=0x56u||(data[1]&0xe0u)!=0xe0u)return 0;
    const size_t len=(size_t)((data[1]&0x1fu)<<8)|data[2];
    if(!len||3u+len>size)return 0;
    if(3u+len==size)return 1;
    return size>=3u+len+2u&&data[3u+len]==0x56u&&(data[3u+len+1u]&0xe0u)==0xe0u;
}
int sauti_aac_latm_to_adts(const uint8_t *data,size_t size,uint8_t **adts,size_t *adts_length,SautiAacLatmInfo *info){
    if(!data||!adts||!adts_length||!info||!sauti_aac_latm_probe(data,size))return 0;
    *adts=NULL;*adts_length=0;
    Config cfg;memset(&cfg,0,sizeof(cfg));
    size_t cap=size+size/4u+4096u,w=0;
    uint8_t *out=malloc(cap);
    if(!out)return 0;
    uint64_t frames=0;size_t pos=0;
    while(pos+3u<=size){
        if(data[pos]!=0x56u||(data[pos+1u]&0xe0u)!=0xe0u){pos++;continue;}     /* utrata synchronizacji: szukaj kolejnej */
        const size_t len=(size_t)((data[pos+1u]&0x1fu)<<8)|data[pos+2u];
        if(!len||pos+3u+len>size){break;}                                       /* ucięty ostatni element */
        Br b={data+pos+3u,len*8u,0};
        pos+=3u+len;
        uint32_t same=0;
        if(!get(&b,1,&same))continue;
        if(!same){
            Config c;
            if(!parse_stream_mux_config(&b,&c)){if(!cfg.have){continue;}free(out);return 0;}
            if(!cfg.have)cfg=c;
            else if(!config_equal(&cfg,&c)){free(out);return 0;}                 /* zmiana konfiguracji w trakcie: nieobslugiwane */
        }else if(!cfg.have)continue;                                            /* poczatek strumienia przed pierwsza konfiguracja */
        if(cfg.aot==22u||aot_is_tvq(cfg.aot)){free(out);return 0;} /* Neither BSAC nor TwinVQ is real ADTS. */
        int ok=1;
        for(unsigned sf=0;sf<=cfg.sub_frames&&ok;sf++){
            uint32_t slot=0,x=255;
            while(x==255u){if(!get(&b,8,&x)){ok=0;break;}slot+=x;}
            if(!ok||!slot||slot>8184u||b.nbits-b.pos<(size_t)slot*8u){ok=0;break;}
            if(w+7u+slot>cap){
                cap=cap*2u+slot;
                uint8_t *t=realloc(out,cap);
                if(!t){free(out);return 0;}
                out=t;
            }
            const unsigned l=7u+slot;
            out[w+0]=0xff;out[w+1]=0xf1;
            out[w+2]=(uint8_t)(0x40u|(cfg.rate_index<<2)|((cfg.channel_config>>2)&1u));
            out[w+3]=(uint8_t)(((cfg.channel_config&3u)<<6)|((l>>11)&3u));
            out[w+4]=(uint8_t)(l>>3);
            out[w+5]=(uint8_t)(((l&7u)<<5)|0x1fu);
            out[w+6]=0xfc;
            for(uint32_t i=0;i<slot;i++){uint32_t byte=0;get(&b,8,&byte);out[w+7u+i]=(uint8_t)byte;}   /* przesuniecie bitowe do granicy bajtu */
            w+=l;frames++;
        }
        if(!ok){free(out);return 0;}
    }
    if(!frames||!cfg.have||cfg.aot==1u||cfg.aot==4u||cfg.aot==17u||cfg.aot==19u||cfg.aot==22u||aot_is_tvq(cfg.aot)||cfg.aot==23u||cfg.aot==39u||cfg.aot==42u||(cfg.aot==2u&&cfg.frame480)){free(out);return 0;}                  /* AAC-LD / ELD: tylko sciezka strumieniowa silnika (jednostki nie sa ADTS) */
    memset(info,0,sizeof(*info));
    info->aot=cfg.aot;info->rate_index=cfg.rate_index;info->sample_rate=cfg.sample_rate;info->channel_config=cfg.channel_config;
    info->sbr=cfg.sbr;info->ps=cfg.ps;info->frames=frames;
    *adts=out;*adts_length=w;
    return 1;
}

/* ---- strumieniowo: jeden element LOAS naraz (patrz sauti_aac_latm.h); ta sama logika co petla w sauti_aac_latm_to_adts ---- */
typedef char latm_state_size_check[sizeof(Config)<=sizeof(SautiAacLatmState)?1:-1];
void sauti_aac_latm_state_init(SautiAacLatmState *st){memset(st,0,sizeof(*st));}
int sauti_aac_latm_usac_asc(const SautiAacLatmState *st,const uint8_t **asc,size_t *len){
    const Config *cfg=(const Config *)st;
    if(!st||!asc||!len||!cfg->have||cfg->aot!=42u)return 0;
    *asc=cfg->usac_asc;*len=((size_t)cfg->usac_asc_bits+7u)/8u;return 1;
}
int sauti_aac_latm_eld_asc(const SautiAacLatmState *st,const uint8_t **asc,size_t *len){
    const Config *cfg=(const Config *)st;
    if(!st||!asc||!len||!cfg->have||cfg->aot!=39u||!cfg->eld_asc_bits)return 0;
    *asc=cfg->eld_asc;*len=((size_t)cfg->eld_asc_bits+7u)/8u;return 1;
}
int sauti_aac_latm_bsac_asc(const SautiAacLatmState *st,const uint8_t **asc,size_t *len){
    const Config *cfg=(const Config *)st;
    if(!st||!asc||!len||!cfg->have||cfg->aot!=22u||!cfg->bsac_asc_bits)return 0;
    *asc=cfg->bsac_asc;*len=((size_t)cfg->bsac_asc_bits+7u)/8u;return 1;
}
int sauti_aac_latm_convert_element(SautiAacLatmState *st,const uint8_t *payload,size_t len,uint8_t *out,size_t cap,uint16_t *lens,unsigned max_frames,unsigned *n){
    Config *cfg=(Config *)st;
    Config pending_tvq;
    Br b={payload,len*8u,0};
    uint32_t same=0;
    size_t w=0;
    *n=0;
    if(!payload||!out||!lens||!len)return 0;
    if(!get(&b,1,&same))return 0;
    if(!same){
        Config c;
        if(!parse_stream_mux_config(&b,&c))return cfg->have?-1:0;
        if(!cfg->have){
            /* Do not publish a TwinVQ config until all its payloads fit. */
            if(aot_is_tvq(c.aot)){pending_tvq=c;cfg=&pending_tvq;}
            else *cfg=c;
        }else if(!config_equal(cfg,&c))return -2;
    }else if(!cfg->have)return 0;
    if(cfg->sub_frames+1u>max_frames)return -1;
    for(unsigned sf=0;sf<=cfg->sub_frames;sf++){
        uint32_t slot=cfg->frame_bytes,x=255;
        if(cfg->frame_length_type==0u)
            while(x==255u){if(!get(&b,8,&x))return -1;slot+=x;}
        if(!slot||slot>8184u||b.nbits-b.pos<(size_t)slot*8u)return -1;
        const unsigned l=7u+slot;
        if(w+l>cap)return -1;
        if(aot_is_tvq(cfg->aot))(void)sauti_aac_er_wrap_header(out+w,cfg->aot==21u?104u:103u,cfg->rate_index,cfg->channel_config,cfg->frame480,slot);
        else if(cfg->aot==1u||cfg->aot==3u||cfg->aot==4u||cfg->aot==17u||cfg->aot==19u||cfg->aot==22u||cfg->aot==23u||cfg->aot==39u||cfg->aot==42u||(cfg->aot==2u&&cfg->frame480))(void)sauti_aac_er_wrap_header(out+w,cfg->aot,cfg->rate_index,cfg->channel_config,cfg->frame480,slot);     /* AAC-LD / ELD i LC z ramka 960: naglowek wewnetrzny silnika */
        else{
        out[w+0]=0xff;out[w+1]=0xf1;
        out[w+2]=(uint8_t)(0x40u|(cfg->rate_index<<2)|((cfg->channel_config>>2)&1u));
        out[w+3]=(uint8_t)(((cfg->channel_config&3u)<<6)|((l>>11)&3u));
        out[w+4]=(uint8_t)(l>>3);
        out[w+5]=(uint8_t)(((l&7u)<<5)|0x1fu);
        out[w+6]=0xfc;
        }
        for(uint32_t i=0;i<slot;i++){uint32_t byte=0;get(&b,8,&byte);out[w+7u+i]=(uint8_t)byte;}
        lens[sf]=(uint16_t)l;
        w+=l;
    }
    if(aot_is_tvq(cfg->aot)){
        /* otherData follows all subframes; at most seven byte-alignment
         * bits remain in an AudioSyncStream payload. */
        if(!skip(&b,cfg->other_bits)||b.nbits-b.pos>7u)return -1;
        if(cfg==&pending_tvq)*(Config *)st=pending_tvq;
    }
    *n=cfg->sub_frames+1u;
    return 1;
}
