/* Public API regression: MIX1 / YMT1 / YMT2, raw and inside LHA (LH0 stored, LH5 literal-block): stream info, profile, tags, PCM, seek, corrupt input. */
#include "maktabasauti/maktabasauti.h"
#include "sauti_lh5.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {uint8_t p[1024];size_t bit;} Writer;
static void put(Writer *w,unsigned v,unsigned n){
    assert(w->bit+n<=sizeof(w->p)*8);
    while(n--){w->p[w->bit/8]|=(uint8_t)(((v>>n)&1u)<<(7-w->bit%8));w->bit++;}
}
static void block(Writer *w,unsigned v){
    put(w,1,16);put(w,0,5);put(w,0,5);put(w,0,9);put(w,v,9);put(w,0,4);put(w,0,4);
}
static void le32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void be32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>((3-i)*8));}
static void sum(uint8_t *p){
    unsigned s=0;for(size_t i=2;i<(size_t)p[0]+2u;i++)s+=p[i];p[1]=(uint8_t)s;
}
static size_t wrap(uint8_t *p,const uint8_t *raw,size_t n,int stored){
    Writer w={0};
    for(size_t i=0;i<n;i++)block(&w,raw[i]);
    size_t packed=stored?n:(w.bit+7)/8;
    memset(p,0,2048);p[0]=26;memcpy(p+2,stored?"-lh0-":"-lh5-",5);
    le32(p+7,(uint32_t)packed);le32(p+11,(uint32_t)n);
    p[19]=0x20;p[21]=4;memcpy(p+22,"x.ym",4);
    uint16_t crc=sauti_lha_crc16(raw,n);p[26]=(uint8_t)crc;p[27]=(uint8_t)(crc>>8);
    memcpy(p+28,stored?raw:w.p,packed);sum(p);return 28+packed+1;
}
static maktabasauti_result_t open_ym(const uint8_t *p,size_t n,maktabasauti_decoder_t **d){
    maktabasauti_open_params_t params={0};
    params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
    assert(maktabasauti_io_from_memory(p,n,NULL,&params.io)==MAKTABASAUTI_OK);
    /* Default registry autodetection; no forced decoder or filename hint. */
    maktabasauti_result_t r=maktabasauti_decoder_open(&params,d);
    if(r!=MAKTABASAUTI_OK&&params.io.close)params.io.close(params.io.user);
    return r;
}
static void read_pcm(maktabasauti_decoder_t *d,float *p,size_t n){
    size_t got=0;
    assert(maktabasauti_decoder_read(d,p,n,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_OK&&got==n);
}

static size_t mix1(uint8_t *p){
    size_t n=0;memcpy(p,"MIX1LeOnArD!",12);n=12;
    be32(p+n,1);n+=4;be32(p+n,8);n+=4;be32(p+n,1);n+=4;                              /* signed, 8 sample bytes, 1 block */
    be32(p+n,0);n+=4;be32(p+n,8);n+=4;p[n++]=0;p[n++]=2;p[n++]=0x56;p[n++]=0x22;     /* start 0, length 8, 2 repeats, 22050 Hz */
    memcpy(p+n,"Title\0Author\0Comment\0",21);n+=21;
    static const uint8_t smp[8]={0,16,32,48,64,80,96,112};memcpy(p+n,smp,8);return n+8;
}
static size_t ymt(uint8_t *p,int v2){
    size_t n=0;memcpy(p,v2?"YMT2LeOnArD!":"YMT1LeOnArD!",12);n=12;
    p[n++]=0;p[n++]=1;p[n++]=0;p[n++]=50;be32(p+n,2);n+=4;be32(p+n,0);n+=4;p[n++]=0;p[n++]=1;be32(p+n,0);n+=4;   /* 1 voice, 50 Hz, 2 frames, 1 drum */
    memcpy(p+n,"Title\0Author\0Comment\0",21);n+=21;
    p[n++]=0;p[n++]=4;if(v2){p[n++]=0;p[n++]=4;p[n++]=0;p[n++]=0;}
    p[n++]=0x80;p[n++]=0xA0;p[n++]=0x60;p[n++]=0x80;
    static const uint8_t ev[8]={0,63,0xAC,0x44,0xFF,63,0xAC,0x44};memcpy(p+n,ev,8);return n+8;
}
static void tag(maktabasauti_decoder_t *d,const char *k,const char *want){
    char s[32];size_t need=0;
    assert(maktabasauti_decoder_get_tag(d,k,s,sizeof s,&need)==MAKTABASAUTI_OK&&!strcmp(s,want)&&need==strlen(want)+1);
}
int main(void){
    uint8_t raw[512],archive[2048],bad[2048];
    for(int kind=0;kind<3;kind++){
        size_t off=kind==0?mix1(raw):ymt(raw,kind==2);
        const char *prof=kind==0?"MIX1":kind==1?"YMT1":"YMT2";
        unsigned long long frames=kind==0?32:1764;
        for(int mode=0;mode<3;mode++){                 /* raw, LH5 archive, LH0 archive */
            const uint8_t *in=raw;size_t n=off;
            if(mode){n=wrap(archive,raw,off,mode==2);in=archive;}
            maktabasauti_decoder_t *d=NULL;
            assert(open_ym(in,n,&d)==MAKTABASAUTI_OK&&d);
            maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
            assert(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
            assert(info.sample_rate==44100&&info.channels==1&&info.total_frames==frames);
            assert(!strcmp(info.codec_profile,prof)&&!strcmp(info.codec_name,"ym"));
            tag(d,"title","Title");tag(d,"artist","Author");tag(d,"comment","Comment");
            float x[64],y[64];read_pcm(d,x,32);
            if(kind==0){assert(x[0]==0.0f&&x[1]==(16*256/2)/32768.0f&&x[2]==(16*256)/32768.0f);}   /* signed data, step 1/2, linear */
            uint64_t actual=999;
            assert(maktabasauti_decoder_seek(d,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==0);
            read_pcm(d,y,32);assert(!memcmp(x,y,32*sizeof(float)));
            assert(maktabasauti_decoder_seek(d,frames,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
            size_t got=0;assert(maktabasauti_decoder_read(d,y,1,MAKTABASAUTI_FORMAT_F32,&got)!=MAKTABASAUTI_OK||got==0);
            maktabasauti_decoder_close(d);
            if(mode){                                   /* corrupt archive CRC / truncated archive are refused and own nothing */
                maktabasauti_decoder_t *b=NULL;
                memcpy(bad,archive,n);bad[26]^=1;sum(bad);assert(open_ym(bad,n,&b)!=MAKTABASAUTI_OK&&!b);
                assert(open_ym(archive,n-2,&b)!=MAKTABASAUTI_OK&&!b);
            }
        }
        {   /* damaged raw file (truncated sample data): refused, not a crash */
            maktabasauti_decoder_t *b=NULL;
            assert(open_ym(raw,off-3,&b)!=MAKTABASAUTI_OK&&!b);
        }
    }
    puts("MIX1/YMT1/YMT2 public API: PASS");
    return 0;
}
