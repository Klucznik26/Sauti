/* Public API regression: compressed/raw YM metadata, PCM and ownership. */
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
static void title(maktabasauti_decoder_t *d){
    char s[32];size_t need=0;
    assert(maktabasauti_decoder_get_tag(d,"title",s,sizeof s,&need)==MAKTABASAUTI_OK);
    assert(need==6&&!strcmp(s,"Title"));
}
static void read_pcm(maktabasauti_decoder_t *d,float *p,size_t n){
    size_t got=0;
    assert(maktabasauti_decoder_read(d,p,n,MAKTABASAUTI_FORMAT_F32,&got)==MAKTABASAUTI_OK&&got==n);
}
int main(void){
    uint8_t raw[256]={0},archive[2048],bad[2048];
    memcpy(raw,"YM6!LeOnArD!",12);be32(raw+12,1);be32(raw+22,2000000);raw[27]=50;
    size_t off=34;memcpy(raw+off,"Title\0Author\0Comment\0",21);off+=21;
    raw[off]=128;raw[off+1]=1;raw[off+7]=0x3e;raw[off+8]=15;
    off+=16;memcpy(raw+off,"End!",4);off+=4;
    for(int stored=0;stored<=1;stored++){
        size_t n=wrap(archive,raw,off,stored);
        maktabasauti_decoder_t *a=NULL,*b=NULL;
        assert(open_ym(raw,off,&a)==MAKTABASAUTI_OK&&a);
        assert(open_ym(archive,n,&b)==MAKTABASAUTI_OK&&b);
        maktabasauti_stream_info_t ia={0},ib={0};
        ia.struct_size=sizeof ia;ib.struct_size=sizeof ib;
        assert(maktabasauti_decoder_get_info(a,&ia)==MAKTABASAUTI_OK);
        assert(maktabasauti_decoder_get_info(b,&ib)==MAKTABASAUTI_OK);
        assert(ia.total_frames==882&&ib.total_frames==ia.total_frames&&ib.channels==ia.channels&&ib.sample_rate==ia.sample_rate);
        assert(ia.sample_rate==44100&&ia.channels==1);
        title(a);title(b);
        float x[128],y[128];read_pcm(a,x,128);read_pcm(b,y,128);assert(!memcmp(x,y,sizeof x));
        uint64_t actual=999;
        assert(maktabasauti_decoder_seek(b,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==0);
        maktabasauti_decoder_close(a);
        read_pcm(b,y,128);assert(!memcmp(x,y,sizeof x));title(b);
        maktabasauti_decoder_close(b);b=NULL;
        memcpy(bad,archive,n);bad[26]^=1;sum(bad);
        assert(open_ym(bad,n,&b)!=MAKTABASAUTI_OK&&!b);
        memcpy(bad,archive,n);bad[1]^=1;
        assert(open_ym(bad,n,&b)!=MAKTABASAUTI_OK&&!b);
        assert(open_ym(archive,n-2,&b)!=MAKTABASAUTI_OK&&!b);
        raw[34]='X'; /* valid CRC but invalid raw YM trailer below */
        raw[off-1]='?';n=wrap(archive,raw,off,stored);
        assert(open_ym(archive,n,&b)!=MAKTABASAUTI_OK&&!b);
        raw[34]='T';raw[off-1]='!';
    }
    puts("PASS: public MaktabaSauti LH0/LH5 YM, PCM, metadata, seek, corrupt input and ownership");
    return 0;
}
