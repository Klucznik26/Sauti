#include "maktabasauti/maktabasauti_codec.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_sap_desc;
typedef struct { const uint8_t *data; size_t size; unsigned allocs,frees,attempts,fail_on; const maktabasauti_option_t *options; size_t count; } Host;
static void *MAKTABASAUTI_CALL alloc_host(void *u,size_t n) { Host *h=u; if (++h->attempts==h->fail_on) return NULL; void *p=malloc(n); if (p) ++h->allocs; return p; }
static void *MAKTABASAUTI_CALL realloc_host(void *u,void *p,size_t n) { Host *h=u; if (++h->attempts==h->fail_on) return NULL; bool fresh=!p; void *q=realloc(p,n); if (q && fresh) ++h->allocs; return q; }
static void MAKTABASAUTI_CALL free_host(void *u,void *p) { Host *h=u; CHECK(p); ++h->frees; free(p); }
static maktabasauti_result_t MAKTABASAUTI_CALL map_host(void *u,maktabasauti_reader_t *r,const uint8_t **data,size_t *size)
{ Host *h=u; (void)r; *data=h->data; *size=h->size; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL option_host(void *u,const char *key)
{ Host *h=u; for (size_t i=0;i<h->count;++i) if (!strcmp(h->options[i].key,key)) return h->options[i].value; return NULL; }
static size_t fixture(uint8_t *data,bool reg,bool stereo)
{
    const char *h=reg ? (stereo ? "SAP\r\nTYPE R\r\nSTEREO\r\nNAME \"Test\"\r\n\r\n" : "SAP\r\nTYPE R\r\nNAME \"Test\"\r\n\r\n") :
        (stereo ? "SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nSTEREO\r\nTIME 00:00.100\r\nNAME \"Test\"\r\n" : "SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nTIME 00:00.100\r\nNAME \"Test\"\r\n");
    size_t n=strlen(h); memcpy(data,h,n);
    if (reg) {
        size_t stride=stereo ? 18u : 9u; memset(data+n,0,4u*stride);
        for (size_t i=0;i<4u;++i) { data[n+i*stride]=71u; data[n+i*stride+1]=0xafu; if (stereo) {data[n+i*stride+9]=95u; data[n+i*stride+10]=0xa9u;} }
        return n+4u*stride;
    }
    const uint8_t init[]={0xa9,71,0x8d,0x00,0xd2,0xa9,0xaf,0x8d,0x01,0xd2,0x60};
    const uint8_t player[]={0xee,0x00,0xd2,0x60};
    const uint8_t seg1[]={0xff,0xff,0x00,0x20,(uint8_t)(sizeof(init)-1u),0x20};
    const uint8_t seg2[]={0x00,0x21,(uint8_t)(sizeof(player)-1u),0x21};
    memcpy(data+n,seg1,sizeof(seg1)); n+=sizeof(seg1); memcpy(data+n,init,sizeof(init)); n+=sizeof(init);
    memcpy(data+n,seg2,sizeof(seg2)); n+=sizeof(seg2); memcpy(data+n,player,sizeof(player)); return n+sizeof(player);
}
static void direct(bool reg,bool stereo)
{
    uint8_t data[512]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
    size_t got,needed; uint64_t actual; int16_t first[256],again[256]; char tag[32];
    h.size=fixture(data,reg,stereo); h.data=data;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_sap_desc.probe(&maktabasauti_sap_desc,data,h.size,NULL)>0);
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && state);
    CHECK(info.channels==(stereo?2u:1u) && info.sample_rate==48000 && info.total_frames>128u);
    CHECK(maktabasauti_sap_desc.get_tag(state,"title",tag,sizeof(tag),&needed)==MAKTABASAUTI_OK && !strcmp(tag,"Test"));
    CHECK(maktabasauti_sap_desc.get_tag(state,"sap.type",tag,sizeof(tag),&needed)==MAKTABASAUTI_OK && tag[0]==(reg?'R':'B'));
    memset(data,0,h.size);
    CHECK(maktabasauti_sap_desc.read(state,first,128,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_sap_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_sap_desc.read(state,again,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(first,again,128u*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_sap_desc.seek(state,info.total_frames+1u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE);
    maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
}
static void host_api(bool reg,bool stereo)
{
    uint8_t data[512]; size_t size=fixture(data,reg,stereo),got; int16_t samples[256];
    maktabasauti_io_t io; maktabasauti_open_params_t params={0}; maktabasauti_stream_info_t info={0};
    maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL;
#ifndef SAP_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
#endif
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION; params.registry=registry; params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info); CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.channels==(stereo?2u:1u));
    CHECK(maktabasauti_decoder_read(decoder,samples,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry);
}
#ifdef SAP_TEST_DEFAULT
static void default_registry(void)
{
    const maktabasauti_registry_t *registry=maktabasauti_default_registry();
    size_t matches=0;
    for (size_t i=0;i<maktabasauti_registry_codec_count(registry);++i) {
        maktabasauti_codec_info_t info={0};
        info.struct_size=sizeof(info);
        CHECK(maktabasauti_registry_codec_info(registry,i,&info)==MAKTABASAUTI_OK);
        if (!strcmp(info.name,"atari-sap-experimental")) {
            CHECK((info.flags & (MAKTABASAUTI_CODEC_CAN_DECODE | MAKTABASAUTI_CODEC_EXPERIMENTAL))==
                  (MAKTABASAUTI_CODEC_CAN_DECODE | MAKTABASAUTI_CODEC_EXPERIMENTAL));
            ++matches;
        }
    }
    CHECK(matches==1u);
}
#endif
static void allocation_failures(bool reg)
{
    uint8_t data[512]; size_t size=fixture(data,reg,false); bool success=false;
    for (unsigned fail=1;fail<16u;++fail) {
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
        h.data=data; h.size=size; h.fail_on=fail;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
        host.free=free_host; host.map=map_host;
        maktabasauti_result_t r=maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state);
        if (r==MAKTABASAUTI_OK) { maktabasauti_sap_desc.close(state); success=true; }
        else CHECK(r==MAKTABASAUTI_E_NO_MEMORY && !state);
        CHECK(h.allocs==h.frees);
        if (success) break;
    }
    CHECK(success);
}
static void allocation_seek_failure(void)
{
    uint8_t data[512]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
    int16_t pcm[128]; size_t got; uint64_t actual=77;
    h.data=data; h.size=fixture(data,false,false);
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
    host.free=free_host; host.map=map_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    h.fail_on=h.attempts+1u;
    CHECK(maktabasauti_sap_desc.seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_NO_MEMORY && actual==77);
    h.fail_on=0;
    CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
}
static void option_validation(bool reg)
{
    uint8_t data[512]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
    maktabasauti_option_t option={"sap.subsong","1"};
    h.data=data; h.size=fixture(data,reg,false); h.options=&option; h.count=1;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
    host.free=free_host; host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state);
    option.key="sap.scheduler"; option.value="unknown";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    option.value="FRAME-RESTART";
    if (reg) CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    else {
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        maktabasauti_sap_desc.close(state); state=NULL;
    }
    option.key="sample_rate"; option.value="7999";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    option.key="loop"; option.value="on";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
}
static void additional_types(void)
{
    static const char *headers[]={
        "SAP\r\nTYPE C\r\nMUSIC 2000\r\nPLAYER 2000\r\nTIME 00:00.025\r\n",
        "SAP\r\nTYPE D\r\nINIT 2000\r\nTIME 00:00.025\r\n",
        "SAP\r\nTYPE S\r\nINIT 2000\r\nTIME 00:00.025\r\n"};
    static const uint8_t ccode[]={0xff,0xff,0,0x20,11,0x20,0xea,0xea,0xea,0x60,0xea,0xea,0xa9,0xaf,0x8d,1,0xd2,0x60};
    static const uint8_t loop[]={0xff,0xff,0,0x20,7,0x20,0xa9,0xaf,0x8d,1,0xd2,0x4c,5,0x20};
    for (unsigned k=0;k<3u;++k) {
        uint8_t data[256]; size_t n=strlen(headers[k]),got,needed; int16_t pcm[128]; char tag[8];
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
        memcpy(data,headers[k],n); memcpy(data+n,k ? loop : ccode,k ? sizeof(loop) : sizeof(ccode)); n+=k ? sizeof(loop) : sizeof(ccode);
        h.data=data; h.size=n; host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host; host.free=free_host; host.map=map_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.get_tag(state,"sap.type",tag,sizeof(tag),&needed)==MAKTABASAUTI_OK && tag[0]=="CDS"[k]);
        CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
    }
}
static void host_file(const char *path,bool restart)
{
    FILE *f=fopen(path,"rb"); long size; uint8_t *data; size_t got,needed; uint64_t actual;
    int16_t first[1024],again[1024]; maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0}; maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_option_t option={"sap.scheduler","frame-restart"};
    CHECK(f && !fseek(f,0,SEEK_END) && (size=ftell(f))>0 && !fseek(f,0,SEEK_SET));
    data=malloc((size_t)size); CHECK(data && fread(data,1,(size_t)size,f)==(size_t)size && !fclose(f));
#ifndef SAP_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
#endif
    CHECK(maktabasauti_io_from_memory(data,(size_t)size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION; params.registry=registry; params.io=io;
    if (restart) { params.options=&option; params.option_count=1; }
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info); CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.channels>=1u && info.channels<=2u);
    CHECK(maktabasauti_decoder_read(decoder,first,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512u);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,512,MAKTABASAUTI_FORMAT_S16,&needed)==MAKTABASAUTI_OK && needed==got &&
          !memcmp(first,again,got*info.channels*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry); free(data);
}
int main(int argc,char **argv)
{
#ifdef SAP_TEST_DEFAULT
    default_registry();
#endif
    for (unsigned r=0;r<2u;++r) for (unsigned s=0;s<2u;++s) { direct(r!=0,s!=0); host_api(r!=0,s!=0); }
    allocation_failures(false); allocation_failures(true); allocation_seek_failure(); option_validation(false); option_validation(true); additional_types();
    bool restart=false;
    for (int i=1;i<argc;++i) {
        if (!strcmp(argv[i],"--frame-restart")) restart=true;
        else host_file(argv[i],restart);
    }
    puts("PASS: native MaktabaSauti SAP adapter and host"); return 0;
}
