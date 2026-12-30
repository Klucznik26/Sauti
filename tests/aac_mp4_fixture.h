#ifndef SAUTI_TEST_AAC_MP4_FIXTURE_H
#define SAUTI_TEST_AAC_MP4_FIXTURE_H
#include <assert.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t b[32768]; size_t n; } Buf;
static void u8(Buf *b,unsigned v){b->b[b->n++]=(uint8_t)v;}
static void u16(Buf *b,unsigned v){u8(b,v>>8);u8(b,v);}
static void u32(Buf *b,uint32_t v){u16(b,v>>16);u16(b,v&0xffffu);}
static void raw(Buf *b,const void *p,size_t n){memcpy(b->b+b->n,p,n);b->n+=n;}
static size_t open_box(Buf *b,const char *type){const size_t at=b->n;u32(b,0);raw(b,type,4);return at;}
static void close_box(Buf *b,size_t at){const uint32_t sz=(uint32_t)(b->n-at);b->b[at]=(uint8_t)(sz>>24);b->b[at+1]=(uint8_t)(sz>>16);b->b[at+2]=(uint8_t)(sz>>8);b->b[at+3]=(uint8_t)sz;}

/* jednostka dostepu AAC-LC mono: SCE z max_sfb = 0 (cisza), 4 bajty */
static void make_au(uint8_t out[4]){
    uint32_t bits=0;unsigned n=0;
    #define PUT(w,v) do{bits=(bits<<(w))|((uint32_t)(v)&((1u<<(w))-1u));n+=(w);}while(0)
    PUT(3,0);PUT(4,0);PUT(8,100);PUT(1,0);PUT(2,0);PUT(1,0);PUT(6,0);PUT(1,0);PUT(1,0);PUT(1,0);PUT(1,0);PUT(3,7);
    #undef PUT
    assert(n==32u);
    out[0]=(uint8_t)(bits>>24);out[1]=(uint8_t)(bits>>16);out[2]=(uint8_t)(bits>>8);out[3]=(uint8_t)bits;
}
typedef struct {
    const uint8_t *sc_au;
    unsigned sc_size, frame960, live_gap, sc_er, sc_vcb11, sc_rvlc, sc_hcr, sc_ep1, sc_dependency, sc_track;
    unsigned samples;              /* liczba AU */
    unsigned rate_index;           /* 3 = 48000 */
    unsigned channel_config;
    int elst;                      /* 1 = dodaj liste edycji */
    uint32_t elst_media_time, elst_duration;
    int codec_alac, drop_stco, big_au, stsz_truncated, stco_far, version1_mvhd;
    unsigned stz2;                 /* 4, 8 albo 16: rozmiary w stz2 zamiast stsz */
    int qt_wave;                   /* wersja 1 wpisu mp4a (QuickTime), esds w pudelku wave */
    int asc_ext;                   /* ASC z rozszerzeniem zgodnym wstecz (AOT 2 + 0x2B7 + SBR), jak w plikach Nero */
    unsigned frag;                 /* > 0: fragmentowany MP4, tyle fragmentow po samples/frag AU; stbl bez probek */
    unsigned frag_variant;         /* 0 = base_data_offset + rozmiary w trun; 1 = default_base_is_moof + default_sample_size w tfhd; 2 = rozmiar z trex */
    const char *smpb;              /* tekst iTunSMPB (NULL = brak) */
} Spec;
static void build(Buf *f,const Spec *sp){
    uint8_t au[4];make_au(au);
    const unsigned bytes=sp->sc_au?sp->sc_size:4u;
    const unsigned hz=sp->rate_index==4?44100u:48000u;
    const unsigned block=sp->frame960?960u:1024u;
    f->n=0;
    size_t ft=open_box(f,"ftyp");raw(f,"M4A ",4);u32(f,0);raw(f,"M4A mp42isom",12);close_box(f,ft);
    const size_t moov=open_box(f,"moov");
    { size_t mv=open_box(f,"mvhd");u32(f,0);u32(f,0);u32(f,0);u32(f,1000);u32(f,5000);u32(f,0x10000);u16(f,0x100);for(int i=0;i<70;i++){u8(f,0);}
      close_box(f,mv); }
    const size_t trak=open_box(f,"trak");
    if(sp->elst){ size_t ed=open_box(f,"edts");size_t el=open_box(f,"elst");u32(f,0);u32(f,1);u32(f,sp->elst_duration);u32(f,sp->elst_media_time);u32(f,0x10000);close_box(f,el);close_box(f,ed); }
    if(sp->frag || sp->sc_track){ size_t th=open_box(f,"tkhd");u32(f,3);u32(f,0);u32(f,0);u32(f,sp->sc_track?sp->sc_track:1);u32(f,0);u32(f,0);for(int i=0;i<60;i++){u8(f,0);} close_box(f,th); }
    if(sp->sc_dependency || sp->sc_track>1){
        size_t tref=open_box(f,"tref"),dpnd=open_box(f,"dpnd");
        u32(f,sp->sc_track?sp->sc_track-1:2);close_box(f,dpnd);close_box(f,tref);
    }
    const size_t mdia=open_box(f,"mdia");
    { size_t md=open_box(f,"mdhd");u32(f,0);u32(f,0);u32(f,0);u32(f,hz);u32(f,sp->samples*block);u32(f,0);close_box(f,md); }
    { size_t h=open_box(f,"hdlr");u32(f,0);u32(f,0);raw(f,"soun",4);for(int i=0;i<12;i++){u8(f,0);}
      u8(f,0);close_box(f,h); }
    const size_t minf=open_box(f,"minf");const size_t stbl=open_box(f,"stbl");
    {   size_t sd=open_box(f,"stsd");u32(f,0);u32(f,1);
        size_t en=open_box(f,sp->codec_alac?"alac":"mp4a");
        for(int i=0;i<6;i++){u8(f,0);}
        u16(f,1);u16(f,sp->qt_wave?1u:0u);u16(f,0);u32(f,0);u16(f,sp->channel_config?sp->channel_config:1);u16(f,16);u16(f,0);u16(f,0);u32(f,hz<<16);
        if(sp->qt_wave){u32(f,1024);u32(f,0);u32(f,0);u32(f,0);}                          /* QuickTime wersja 1: 16 bajtow rozszerzenia */
        size_t wv=0;
        if(sp->qt_wave){wv=open_box(f,"wave");size_t fr=open_box(f,"frma");raw(f,"mp4a",4);close_box(f,fr);}
        size_t es=open_box(f,"esds");u32(f,0);
        uint8_t asc[8]={0};unsigned asc_len=2;
        if(sp->sc_au){
            asc_len=sp->sc_er?4:3;
            if(sp->sc_vcb11)asc[2]=0x10;
            if(sp->sc_rvlc)asc[2]|=8;
            if(sp->sc_track)asc[2]|=(sp->sc_track-1)<<5;
            if(sp->sc_ep1)asc[3]=128;
            if(sp->sc_hcr)asc[2]|=4;
            asc[0]=(uint8_t)(((sp->sc_er?20u:6u)<<3)|(sp->rate_index>>1));
            asc[1]=(uint8_t)(((sp->rate_index&1u)<<7)|(sp->channel_config<<3)|(sp->frame960<<2)|sp->sc_er);
        }else if(sp->asc_ext){
            /* AOT 2, czestotliwosc rdzenia 24 kHz (indeks 6), kanaly, GASpecificConfig 000, sync 0x2B7, AOT 5, SBR 1, czestotliwosc 48 kHz (indeks 3) */
            Buf t;memset(&t,0,sizeof t);
            #define TB(wd,v) do{for(int k_=(wd)-1;k_>=0;k_--){if(((v)>>k_)&1u)t.b[t.n/8u]|=(uint8_t)(0x80u>>(t.n%8u));t.n++;}}while(0)
            TB(5,2u);TB(4,6u);TB(4,sp->channel_config);TB(3,0u);TB(11,0x2b7u);TB(5,5u);TB(1,1u);TB(4,3u);
            #undef TB
            asc_len=(unsigned)((t.n+7u)/8u);memcpy(asc,t.b,asc_len);
        }else{
            asc[0]=(uint8_t)((2u<<3)|(sp->rate_index>>1));asc[1]=(uint8_t)(((sp->rate_index&1u)<<7)|(sp->channel_config<<3));
        }
        u8(f,0x03);u8(f,23u+asc_len);u16(f,0);u8(f,0);                                   /* ES_Descriptor */
        u8(f,0x04);u8(f,15u+asc_len);u8(f,0x40);u8(f,0x15);u8(f,0);u16(f,0);u32(f,0);u32(f,0);   /* DecoderConfigDescriptor */
        u8(f,0x05);u8(f,asc_len);raw(f,asc,asc_len);u8(f,0x06);u8(f,1);u8(f,2);
        close_box(f,es);
        if(sp->qt_wave){size_t tm=open_box(f,"\0\0\0\0");close_box(f,tm);close_box(f,wv);}
        close_box(f,es);close_box(f,en);close_box(f,sd); }
    if(sp->sc_track){size_t st=open_box(f,"stts");u32(f,0);u32(f,!sp->frag);if(!sp->frag){u32(f,sp->samples);u32(f,block);}close_box(f,st);}
    if(sp->stz2&&!sp->big_au&&!sp->frag){
        size_t sz=open_box(f,"stz2");u32(f,0);u32(f,sp->stz2);u32(f,sp->samples);                 /* reserved(3) + field_size */
        for(unsigned i=0;i<sp->samples;i++){
            if(sp->stz2==16u)u16(f,4);else if(sp->stz2==8u)u8(f,4);else if(i&1u)f->b[f->n-1]=(uint8_t)(f->b[f->n-1]|5u);else u8(f,4u<<4);   /* 4 bity: rozmiary na przemian 4 i 5 (starszy polbajt = parzysta jednostka) */
        }
        close_box(f,sz);
    }else{ size_t sz=open_box(f,"stsz");u32(f,0);u32(f,sp->big_au?9000u:0u);u32(f,sp->frag?0u:sp->samples);
      if(!sp->big_au&&!sp->frag){for(unsigned i=0;i<(sp->stsz_truncated?sp->samples/2u:sp->samples);i++)u32(f,bytes);}
      close_box(f,sz); }
    if(sp->sc_track && sp->frag){
        size_t sc=open_box(f,"stsc");u32(f,0);u32(f,0);close_box(f,sc);
    }else{ size_t sc=open_box(f,"stsc");u32(f,0);u32(f,1);u32(f,1);u32(f,sp->samples);u32(f,1);close_box(f,sc); }
    size_t stco_at=0;
    if(sp->sc_track && sp->frag){
        size_t co=open_box(f,"stco");u32(f,0);u32(f,0);close_box(f,co);
    }else if(!sp->drop_stco){ size_t co=open_box(f,"stco");u32(f,0);u32(f,1);stco_at=f->n;u32(f,0);close_box(f,co); }
    close_box(f,stbl);close_box(f,minf);close_box(f,mdia);close_box(f,trak);
    if(sp->smpb){                                                               /* moov/udta/meta/ilst/----/{mean,name,data} */
        size_t ud=open_box(f,"udta"),me=open_box(f,"meta");u32(f,0);
        size_t il=open_box(f,"ilst"),dd=open_box(f,"----");
        { size_t m=open_box(f,"mean");u32(f,0);raw(f,"com.apple.iTunes",16);close_box(f,m); }
        { size_t n=open_box(f,"name");u32(f,0);raw(f,"iTunSMPB",8);close_box(f,n); }
        { size_t d=open_box(f,"data");u32(f,1);u32(f,0);raw(f,sp->smpb,strlen(sp->smpb));close_box(f,d); }
        close_box(f,dd);close_box(f,il);close_box(f,me);close_box(f,ud);
    }
    if(sp->frag){
        size_t mx=open_box(f,"mvex"),tx=open_box(f,"trex");u32(f,0);u32(f,1);u32(f,1);u32(f,block);u32(f,sp->frag_variant==2u?bytes:0u);u32(f,0);close_box(f,tx);close_box(f,mx);
    }
    close_box(f,moov);
    if(sp->frag){
        const unsigned per=sp->samples/sp->frag;
        for(unsigned fr=0;fr<sp->frag;fr++){
            /* Push later fragments beyond the 16 KiB probe prefix. */
            if(fr==1 && sp->live_gap){
                size_t gap=open_box(f,"free");
                while(f->n<16384u)u8(f,0);
                close_box(f,gap);
            }
            const size_t moof=open_box(f,"moof");
            { size_t mf=open_box(f,"mfhd");u32(f,0);u32(f,fr+1u);close_box(f,mf); }
            const size_t traf=open_box(f,"traf");
            { size_t th=open_box(f,"tfhd");
              if(sp->frag_variant==0u){u32(f,0x1u);u32(f,1);u32(f,0);u32(f,(uint32_t)moof);}              /* base_data_offset = moof */
              else if(sp->frag_variant==1u){u32(f,0x20010u);u32(f,1);u32(f,bytes);}                           /* default_base_is_moof + default_sample_size */
              else {u32(f,0x20000u);u32(f,1);}
              close_box(f,th); }
            { size_t tr=open_box(f,"trun");u32(f,sp->frag_variant==0u?0x201u:0x1u);u32(f,per);
              const size_t off_at=f->n;u32(f,0);
              if(sp->frag_variant==0u)for(unsigned i=0;i<per;i++)u32(f,bytes);
              close_box(f,tr);
              close_box(f,traf);close_box(f,moof);
              const uint32_t doff=(uint32_t)(f->n-moof+8u);
              f->b[off_at]=(uint8_t)(doff>>24);f->b[off_at+1]=(uint8_t)(doff>>16);f->b[off_at+2]=(uint8_t)(doff>>8);f->b[off_at+3]=(uint8_t)doff; }
            size_t md=open_box(f,"mdat");
            for(unsigned i=0;i<per;i++)raw(f,sp->sc_au?sp->sc_au+(fr*per+i)*bytes:au,bytes);
            close_box(f,md);
        }
        return;
    }
    size_t md=open_box(f,"mdat");
    const size_t data_at=f->n;
    if(sp->big_au){for(unsigned i=0;i<9000;i++){u8(f,0);}}
    else if(sp->sc_au){for(unsigned i=0;i<sp->samples;i++)raw(f,sp->sc_au+i*bytes,bytes);}
    else{for(unsigned i=0;i<sp->samples;i++){raw(f,au,4);if(sp->stz2==4u&&(i&1u))u8(f,0);}}
    close_box(f,md);
    if(!sp->drop_stco){ uint32_t off=sp->stco_far?0x7fffff00u:(uint32_t)data_at;f->b[stco_at]=(uint8_t)(off>>24);f->b[stco_at+1]=(uint8_t)(off>>16);f->b[stco_at+2]=(uint8_t)(off>>8);f->b[stco_at+3]=(uint8_t)off; }
}

/* Long window, band 0, book 1 symbol 0, no MS. Vary the left gain
 * so missing, duplicated or reordered fragments change the PCM. */
static void scalable_units(Spec *sp,uint8_t *units,size_t capacity){
    static const uint8_t mono[]={0,0x46,0x41,0x0b,0xfc,0};
    static const uint8_t stereo[]={0,0x40,0x64,0x10,0xbf,0xc2,0xc0,0x85,0xfe,0};
    sp->sc_size=sp->channel_config==1?sizeof mono:sizeof stereo;
    assert(sp->samples<=capacity/sp->sc_size);
    sp->sc_au=units;
    for(unsigned i=0;i<sp->samples;i++,units+=sp->sc_size){
        memcpy(units,sp->channel_config==1?mono:stereo,sp->sc_size);
        unsigned gain=100+i%12;
        if(sp->channel_config==1){
            units[1]=(uint8_t)(0x40|(gain>>4));
            units[2]=(uint8_t)((gain<<4)|1);
        }else units[2]=(uint8_t)gain;
    }
}

#include "sauti_aac_tables.h"
/* Repack the fixed one-band test vectors only. Keep the original AOT 6
 * units as PCM oracle, independent of ER channel ordering in the decoder. */
static void copy_bits(uint8_t *dst,unsigned *pos,const uint8_t *src,unsigned from,unsigned n){
    for(unsigned i=from;i<from+n;i++,(*pos)++)
        dst[*pos/8]|=(uint8_t)(((src[i/8]>>(7-i%8))&1u)<<(7-*pos%8));
}
static void emit_bits(uint8_t *dst,unsigned *pos,unsigned value,unsigned width){
    while(width--){
        dst[*pos/8]|=(uint8_t)(((value>>width)&1u)<<(7-*pos%8));
        ++*pos;
    }
}
static const char *sc_name(unsigned er){
    static const char *const names[]={"","ER ","VCB11 ER ","RVLC ER ","RVLC VCB11 ER ",
        "HCR ER ","HCR VCB11 ER ","HCR RVLC ER ","HCR RVLC VCB11 ER ",
        "EP1 ","EP1 VCB11 ","EP1 HCR ","EP1 HCR VCB11 "};
    return names[er];
}
static unsigned er_units(const Spec *sp,uint8_t *dst,unsigned tns){
    unsigned header=sp->channel_config==1?10:12, side=tns?21:2;
    unsigned bytes=0;
    for(unsigned k=0;k<sp->samples;k++,dst+=bytes){
        const uint8_t *src=sp->sc_au+k*sp->sc_size;
        unsigned pos=0,filter[2],spectrum[2],end[2];
        copy_bits(dst,&pos,src,0,header);
        for(unsigned c=0;c<sp->channel_config;c++){
            unsigned h=header+c*side,b=header+sp->channel_config*side+c*29;
            assert(b+29<=sp->sc_size*8);
            copy_bits(dst,&pos,src,h,1);
            copy_bits(dst,&pos,src,h+side-1,1);
            copy_bits(dst,&pos,src,b,8);
            if(sp->sc_vcb11)emit_bits(dst,&pos,16+(k*2+c)%16,5);
            else copy_bits(dst,&pos,src,b+8,9);
            if(sp->sc_rvlc){
                emit_bits(dst,&pos,0,1);
                copy_bits(dst,&pos,src,b,8); /* reverse gain */
                emit_bits(dst,&pos,1,9);
                emit_bits(dst,&pos,0,1); /* no escapes */
            }
            if(!sp->sc_rvlc)emit_bits(dst,&pos,0,1);
            if(sp->sc_hcr){
                uint8_t bits;
                uint32_t code;
                assert(sauti_aac_standard_codeword(11,18,&code,&bits));
                unsigned longest=sp->sc_vcb11?bits+2:11;
                emit_bits(dst,&pos,sp->sc_vcb11?2*longest:longest,14);
                emit_bits(dst,&pos,longest,6);
            }
            if(sp->sc_rvlc)emit_bits(dst,&pos,0,1);
            filter[c]=pos;
            if(tns)copy_bits(dst,&pos,src,h+1,19);
            spectrum[c]=pos;
            if(sp->sc_vcb11){
                /* Same four -1 coefficients as book 1, via two signed pairs. */
                uint32_t code;
                uint8_t bits;
                assert(sauti_aac_standard_codeword(11,18,&code,&bits));
                for(unsigned j=0;j<2;j++){
                    emit_bits(dst,&pos,code,bits);
                    emit_bits(dst,&pos,3,2);
                }
            }else{
                copy_bits(dst,&pos,src,b+18,11);
            }
            end[c]=pos;
        }
        if(sp->sc_ep1 && sp->channel_config==2){
            uint8_t tmp[24]={0};
            unsigned out=0;
            copy_bits(tmp,&out,dst,0,filter[0]);
            copy_bits(tmp,&out,dst,end[0],filter[1]-end[0]);
            for(unsigned c=0;c<2;c++)copy_bits(tmp,&out,dst,filter[c],spectrum[c]-filter[c]);
            for(unsigned c=0;c<2;c++)copy_bits(tmp,&out,dst,spectrum[c],end[c]-spectrum[c]);
            assert(out==pos);
            memcpy(dst,tmp,(pos+7)/8);
        }
        if(!k)bytes=(pos+7)/8;
        assert(bytes==(pos+7)/8 && bytes<=24);
    }
    return bytes;
}
#endif
