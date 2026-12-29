#include "maktabasauti/maktabasauti_codec.h"
#include <stdbool.h>
#include "atari8_codec_read_contract.h"
#include "sap_gtia_fixture.h"
#include "sap_covox_fixture.h"
#include "sap_skctl_fixture.h"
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
    atari8_codec_bad_reads(&maktabasauti_sap_desc,state);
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
static void host_api(bool reg,bool stereo,unsigned selection)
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
    maktabasauti_option_t auto_opts[]={{"sap.scheduler",selection==1?"auto":"format"},{"sap.preflight_limit_ms",selection==1?"100":"0"}};
    if (selection) { params.options=auto_opts; params.option_count=2; }
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info); CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.channels==(stereo?2u:1u));
    char time_tag[24]; size_t tag_needed;
    CHECK(maktabasauti_decoder_get_tag(decoder,"sap.time.status",time_tag,sizeof time_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(time_tag,reg ? "absent" : "valid"));
    if (!reg) CHECK(maktabasauti_decoder_get_tag(decoder,"sap.time.duration_ms",time_tag,sizeof time_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(time_tag,"100"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"sap.subsong.0.time.status",time_tag,sizeof time_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(time_tag,reg ? "absent" : "valid"));
    if (!reg) CHECK(maktabasauti_decoder_get_tag(decoder,"sap.subsong.0.time.duration_ms",time_tag,sizeof time_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(time_tag,"100"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"sap.scheduler.selected",time_tag,sizeof time_tag,&tag_needed)==MAKTABASAUTI_OK && !strcmp(time_tag,reg ? "none" : "standard"));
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
    uint8_t data[512]; size_t size=fixture(data,false,false);
    for (unsigned kind=0;kind<3;++kind) {
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL,*reference=NULL;
        int16_t pcm[128],expected[128]; size_t got,ref_got; uint64_t actual=77;
        h.data=data; h.size=size;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
        host.free=free_host; host.map=map_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&reference)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
        CHECK(maktabasauti_sap_desc.read(reference,expected,128,&ref_got)==MAKTABASAUTI_OK && ref_got==128 && !memcmp(pcm,expected,sizeof pcm));
        h.fail_on=h.attempts+(kind==2 ? 2u : 1u);
        CHECK(maktabasauti_sap_desc.seek(state,kind ? 128u : 0u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_NO_MEMORY && actual==77);
        CHECK(h.attempts==h.fail_on); h.fail_on=0;
        CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
        CHECK(maktabasauti_sap_desc.read(reference,expected,128,&ref_got)==MAKTABASAUTI_OK && ref_got==128 && !memcmp(pcm,expected,sizeof pcm));
        maktabasauti_sap_desc.close(state); maktabasauti_sap_desc.close(reference); CHECK(h.allocs==h.frees);
    }
}
typedef struct { Host host; unsigned max_live, refused; } PressureHost;
static void *MAKTABASAUTI_CALL pressure_realloc(void *user,void *ptr,size_t bytes)
{
    PressureHost *p=user;
    if (p->max_live && p->host.allocs-p->host.frees>p->max_live) {
        ++p->refused;
        return NULL;
    }
    return realloc_host(user,ptr,bytes);
}
/* At 48 kHz, twelve short calls end at frame 444314. The thirteenth
 * needs three periods and grows the PCM buffer while a fallback state
 * for the ten-second checkpoint is live. */
static void checkpoint_pressure(void)
{
    static const char header[]="SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nFASTPLAY 12000\r\nTIME 00:12.000\r\n";
    static const uint8_t init[]={0xff,0xff,0,0x20,0,0x20,0x60};
    static const uint8_t player[]={
        0xe6,0x80,0xa5,0x80,0xc9,13,0xf0,1,0x60,
        0xa9,0xaf,0x8d,1,0xd2,
        0xa9,8,0x85,0x82,0xa2,0,0xa0,0,0x88,0xd0,0xfd,0xca,0xd0,0xf8,0xc6,0x82,0xd0,0xf2,0x60
    };
    uint8_t data[256];
    size_t size=sizeof(header)-1;
    memcpy(data,header,size); memcpy(data+size,init,sizeof init);size+=sizeof init;
    data[size++]=0;data[size++]=0x21;data[size++]=sizeof(player)-1;data[size++]=0x21;
    memcpy(data+size,player,sizeof player);size+=sizeof player;
    PressureHost pressure={0};Host *h=&pressure.host;h->data=data;h->size=size;
    maktabasauti_host_t host={0};maktabasauti_stream_info_t info;void *state=NULL;
    host.struct_size=sizeof(host);host.user=&pressure;host.alloc=alloc_host;host.realloc=pressure_realloc;
    host.free=free_host;host.map=map_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    size_t got;
    uint64_t actual;
    CHECK(maktabasauti_sap_desc.seek(state,444314,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==444314);
    static int16_t pcm[70000],expected[70000];
    pressure.max_live=h->allocs-h->frees;
    /* Private seek replay needs another state even after the speculative
     * copy is released. Neither failure may advance the live stream. */
    actual=77;
    CHECK(maktabasauti_sap_desc.seek(state,514314,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_NO_MEMORY);
    CHECK(actual==77&&pressure.refused==2&&h->allocs-h->frees==pressure.max_live);
    /* Normal playback can now grow the buffer once the copy is freed. */
    CHECK(maktabasauti_sap_desc.read(state,pcm,70000,&got)==MAKTABASAUTI_OK&&got==70000);
    CHECK(pressure.refused==3);
    pressure.max_live=0;
    CHECK(maktabasauti_sap_desc.seek(state,444314,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,expected,70000,&got)==MAKTABASAUTI_OK&&got==70000);
    CHECK(!memcmp(pcm,expected,sizeof pcm));
    maktabasauti_sap_desc.close(state);CHECK(h->allocs==h->frees);
}
static void allocation_read_failure(bool stereo)
{
    uint8_t data[512]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
    int16_t pcm[256],expected[256],guard[256]; size_t got;
    h.data=data; h.size=fixture(data,false,stereo);
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
    host.free=free_host; host.map=map_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,expected,128,&got)==MAKTABASAUTI_OK && got==128);
    maktabasauti_sap_desc.close(state); state=NULL;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    h.fail_on=h.attempts+1; memset(guard,0xa5,sizeof guard); memcpy(pcm,guard,sizeof pcm);
    CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_E_NO_MEMORY && got==0 && !memcmp(pcm,guard,sizeof pcm));
    CHECK(h.attempts==h.fail_on); h.fail_on=0;
    CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_E_NO_MEMORY && got==0);
    CHECK(maktabasauti_sap_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(pcm,expected,128u*info.channels*sizeof(int16_t)));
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
        maktabasauti_sap_desc.close(state); state=NULL;
        maktabasauti_option_t auto_opt={"sap.scheduler","auto"};
        h.options=&auto_opt; h.count=1; host.option=option_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        char mode[16];
        CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",mode,sizeof mode,&needed)==MAKTABASAUTI_OK && !strcmp(mode,"standard"));
        CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
        state=NULL;auto_opt.value="format";
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",mode,sizeof mode,&needed)==MAKTABASAUTI_OK&&!strcmp(mode,"standard"));
        CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK&&got==128);
        maktabasauti_sap_desc.close(state);CHECK(h.allocs==h.frees);
    }
}
static void host_file(const char *path,bool restart,bool automatic,const char *song)
{
    FILE *f=fopen(path,"rb"); long size; uint8_t *data; size_t got,needed; uint64_t actual;
    int16_t first[1024],again[1024]; maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_stream_info_t info={0}; maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_option_t options[]={{"sap.scheduler",automatic ? "auto" : restart ? "frame-restart" : "standard"},
        {"sap.subsong",song},{"sample_rate","8000"}};
    CHECK(f && !fseek(f,0,SEEK_END) && (size=ftell(f))>0 && !fseek(f,0,SEEK_SET));
    data=malloc((size_t)size); CHECK(data && fread(data,1,(size_t)size,f)==(size_t)size && !fclose(f));
#ifndef SAP_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
#endif
    CHECK(maktabasauti_io_from_memory(data,(size_t)size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION; params.registry=registry; params.io=io;
    params.options=options; params.option_count=song ? 3u : 1u;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info); CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.channels>=1u && info.channels<=2u);
    char mode[24];
    CHECK(maktabasauti_decoder_get_tag(decoder,"sap.scheduler.selected",mode,sizeof mode,&needed)==MAKTABASAUTI_OK);
    if (automatic) printf("PASS: public SAP auto file=%s song=%s selected=%s\n",path,song ? song : "default",mode);
    CHECK(maktabasauti_decoder_read(decoder,first,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==512u);
    CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==0);
    CHECK(maktabasauti_decoder_read(decoder,again,512,MAKTABASAUTI_FORMAT_S16,&needed)==MAKTABASAUTI_OK && needed==got &&
          !memcmp(first,again,got*info.channels*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry); free(data);
}
static void seek_limit_test(bool reg,bool stereo)
{
    uint8_t data[4096]; size_t size=fixture(data,reg,stereo);
    if (reg) {
        size_t stride=stereo ? 18u : 9u, start=size-4u*stride;
        for (size_t i=4;i<200;++i) memcpy(data+start+i*stride,data+start,stride);
        size=start+200u*stride;
    } else {
        const char *time="00:00.100";
        for (size_t i=0;i+strlen(time)<=size;++i) if (!memcmp(data+i,time,strlen(time))) {
            memcpy(data+i,"00:02.000",strlen(time)); break;
        }
    }
    Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.seek_limit_seconds","1"},{"loop","on"}};
    void *state=NULL,*reference=NULL; int16_t actual_pcm[256],expected[256]; size_t got,ref_got;
    uint64_t actual=77; unsigned channels=stereo ? 2u : 1u;
    h.data=data; h.size=size; h.options=opts; h.count=2;
    host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.free=free_host;
    host.realloc=realloc_host;
    host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    opts[1].value="4294967295";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&reference)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.seek(state,8000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==8000);
    CHECK(maktabasauti_sap_desc.seek(reference,8000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    actual=77;
    CHECK(maktabasauti_sap_desc.seek(state,8001,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_sap_desc.read(state,actual_pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_sap_desc.read(reference,expected,128,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*channels*sizeof(int16_t)));
    CHECK(maktabasauti_sap_desc.reset(state)==MAKTABASAUTI_OK);
    maktabasauti_sap_desc.close(state); maktabasauti_sap_desc.close(reference); state=NULL;
    opts[1].value="0";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,actual_pcm,128,&got)==MAKTABASAUTI_OK && got==128);
    actual=77;
    CHECK(maktabasauti_sap_desc.seek(state,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_sap_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,expected,128,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*channels*sizeof(int16_t)));
    maktabasauti_sap_desc.close(state); state=NULL;
    const char *invalid[]={"","-1","+1","1x","4294967296","18446744073709551616"};
    for (size_t i=0;i<sizeof(invalid)/sizeof(invalid[0]);++i) {
        opts[1].value=invalid[i];
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    CHECK(h.allocs==h.frees);
}

static void seek_host_recovery(bool reg,bool stereo)
{
    uint8_t data[512]; maktabasauti_registry_t *registry=NULL;
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
    size_t size=fixture(data,reg,stereo);
    maktabasauti_open_params_t params={0}; maktabasauti_io_t io;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.seek_limit_seconds","0"}};
    maktabasauti_decoder_t *decoder=NULL,*reference=NULL;
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=2;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&reference)==MAKTABASAUTI_OK);
    int16_t first[64],actual_pcm[8192],expected[64]; size_t got,ref_got;
    unsigned channels=stereo ? 2u : 1u; uint64_t actual=77,position;
    CHECK(maktabasauti_decoder_read(decoder,first,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==32);
    CHECK(maktabasauti_decoder_read(reference,expected,32,MAKTABASAUTI_FORMAT_S16,&ref_got)==MAKTABASAUTI_OK && ref_got==32);
    CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==32);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==32);
    CHECK(maktabasauti_decoder_read(reference,expected,32,MAKTABASAUTI_FORMAT_S16,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*channels*sizeof(int16_t)));
    maktabasauti_decoder_close(reference);
    maktabasauti_result_t r;
    do { r=maktabasauti_decoder_read(decoder,actual_pcm,4096,MAKTABASAUTI_FORMAT_S16,&got); } while (r==MAKTABASAUTI_OK);
    CHECK(r==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK);
    actual=77;
    CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_APPROX,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    uint64_t after;
    CHECK(maktabasauti_decoder_tell(decoder,&after)==MAKTABASAUTI_OK && after==position);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF && got==0);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,actual_pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(first,actual_pcm,got*channels*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder);
    maktabasauti_registry_destroy(registry);
}

static void fault_reset_test(bool stereo,bool restart)
{
    uint8_t data[512]; size_t size=fixture(data,false,stereo);
    /* The first call overwrites its own entry with RTS, then JAMs. A reset
     * which only reuses guest RAM would incorrectly play instead of faulting. */
    const uint8_t player[]={0xa9,0x60,0x8d,0x00,0x21,0x02,0x60};
    data[size-6]=6; memcpy(data+size-4,player,sizeof player); size+=3;
    maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0};
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.scheduler",restart ? "frame-restart" : "standard"}};
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.io=io; params.options=opts; params.option_count=2;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    int16_t pcm[64],sentinel[64]; memset(sentinel,0xa5,sizeof sentinel);
    for (unsigned repeat=0;repeat<3;++repeat) {
        memcpy(pcm,sentinel,sizeof pcm); size_t got=99; uint64_t position=99,actual=77;
        CHECK(maktabasauti_decoder_read(decoder,pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_CORRUPT_DATA && got==0 && !memcmp(pcm,sentinel,sizeof pcm));
        CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==0);
        CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_CORRUPT_DATA && actual==77);
        CHECK(maktabasauti_decoder_read(decoder,pcm,32,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_E_CORRUPT_DATA && got==0);
        CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    }
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry);
}

static void read_complete(maktabasauti_decoder_t *decoder,int16_t *pcm,size_t count,unsigned channels)
{
    size_t done=0;
    while (done<count) {
        size_t got=0;
        CHECK(maktabasauti_decoder_read(decoder,pcm+done*channels,count-done,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got>0 && got<=count-done);
        done+=got;
    }
}
static void repeat_seek_test(unsigned type,bool stereo)
{
    bool reg=type==1; uint8_t data[512]; size_t size;
    if (reg) {
        const char *header=stereo ? "SAP\r\nTYPE R\r\nSTEREO\r\nFASTPLAY 1\r\n\r\n" : "SAP\r\nTYPE R\r\nFASTPLAY 1\r\n\r\n";
        size=strlen(header); memcpy(data,header,size); size_t stride=stereo ? 18u : 9u;
        memset(data+size,0,stride*3u);
        for (size_t j=0;j<3;++j) { data[size+j*stride]=71; data[size+j*stride+1]=0xaf; }
        size+=stride*3u;
    } else if (type>=2) {
        char header[160];
        int n=snprintf(header,sizeof header,"SAP\r\nTYPE %c\r\n%s%sTIME 00:00.001\r\n",
            "CDS"[type-2],type==2 ? "MUSIC 2000\r\nPLAYER 2000\r\n" : "INIT 2000\r\n",
            stereo ? "STEREO\r\n" : "");
        CHECK(n>0 && (size_t)n<sizeof header); size=(size_t)n; memcpy(data,header,size);
        static const uint8_t ccode[]={255,255,0,32,11,32,0xea,0xea,0xea,0x60,0xea,0xea,0xa9,0xaf,0x8d,1,0xd2,0x60};
        static const uint8_t code[]={255,255,0,32,7,32,0xa9,0xaf,0x8d,1,0xd2,0x4c,5,32};
        size_t bytes=type==2 ? sizeof ccode : sizeof code;
        memcpy(data+size,type==2 ? ccode : code,bytes); size+=bytes;
    } else {
        size=fixture(data,false,stereo);
        for (size_t j=0;j+9<=size;++j) if (!memcmp(data+j,"00:00.100",9)) { memcpy(data+j,"00:00.001",9); break; }
    }
    maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL,*finite=NULL;
    maktabasauti_io_t io; maktabasauti_open_params_t params={0}; maktabasauti_stream_info_t info={0};
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"loop","off"},{"sap.seek_limit_seconds","1"}};
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
    params.struct_size=sizeof(params); params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.options=opts; params.option_count=3;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&finite)==MAKTABASAUTI_OK);
    info.struct_size=sizeof(info);
    CHECK(maktabasauti_decoder_get_info(finite,&info)==MAKTABASAUTI_OK && info.total_frames==(reg ? 1u : 8u));
    uint64_t length=info.total_frames; unsigned channels=stereo ? 2u : 1u;
    int16_t period[16],pcm[130]; read_complete(finite,period,(size_t)length,channels);
    maktabasauti_decoder_close(finite);
    opts[1].value="on";
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&io)==MAKTABASAUTI_OK); params.io=io;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    const uint64_t targets[]={0,length,length+1,19u*length+length/2u,8000};
    for (size_t j=0;j<sizeof targets/sizeof targets[0];++j) {
        uint64_t actual=77,position;
        CHECK(maktabasauti_decoder_seek(decoder,targets[j],j&1u ? MAKTABASAUTI_SEEK_APPROX : MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==targets[j]);
        CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==targets[j]);
        read_complete(decoder,pcm,65,channels);
        for (size_t k=0;k<65;++k) CHECK(!memcmp(pcm+k*channels,period+((targets[j]+k)%length)*channels,channels*sizeof(int16_t)));
        CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==targets[j]+65);
    }
    uint64_t actual=77,position;
    CHECK(maktabasauti_decoder_seek(decoder,8001,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==8065);
    read_complete(decoder,pcm,65,channels);
    for (size_t k=0;k<65;++k) CHECK(!memcmp(pcm+k*channels,period+((8065u+k)%length)*channels,channels*sizeof(int16_t)));
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==0);
    read_complete(decoder,pcm,65,channels);
    for (size_t k=0;k<65;++k) CHECK(!memcmp(pcm+k*channels,period+(k%length)*channels,channels*sizeof(int16_t)));
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry);
}

static void optional_cache_fault(void)
{
    static const char header[]="SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nTIME 00:11.000\r\n";
    static const uint8_t init[]={255,255,0,32,6,32,0xa9,0,0x85,0x80,0x85,0x81,0x60};
    /* JAM on call 500, shortly after the first ten-second checkpoint. */
    static const uint8_t player[]={0,33,19,33,0xe6,0x80,0xd0,2,0xe6,0x81,
        0xa5,0x80,0xc9,0xf4,0xd0,7,0xa5,0x81,0xc9,1,0xd0,1,2,0x60};
    uint8_t data[512]; size_t size=sizeof header-1; memcpy(data,header,size);
    memcpy(data+size,init,sizeof init); size+=sizeof init;
    memcpy(data+size,player,sizeof player); size+=sizeof player;
    for (unsigned fail=0;fail<2;++fail) {
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
        maktabasauti_option_t rate={"sample_rate","8000"}; int16_t pcm[128]; size_t got;
        h.data=data; h.size=size; h.options=&rate; h.count=1;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.read(state,pcm,65,&got)==MAKTABASAUTI_OK && got==65);
        for (unsigned j=0;j<624;++j) CHECK(maktabasauti_sap_desc.read(state,pcm,128,&got)==MAKTABASAUTI_OK && got==128);
        if (fail) h.fail_on=h.attempts+1;
        maktabasauti_result_t r=maktabasauti_sap_desc.read(state,pcm,128,&got);
        if (r!=MAKTABASAUTI_E_CORRUPT_DATA) fprintf(stderr,"cache/JAM result=%d frames=%zu attempts=%u fail=%u\n",r,got,h.attempts,h.fail_on);
        CHECK(r==MAKTABASAUTI_E_CORRUPT_DATA && got>63 && got<128);
        if (fail) CHECK(h.attempts==h.fail_on);
        CHECK(maktabasauti_sap_desc.read(state,pcm,1,&got)==MAKTABASAUTI_E_CORRUPT_DATA && got==0);
        h.fail_on=0;
        CHECK(maktabasauti_sap_desc.reset(state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.read(state,pcm,65,&got)==MAKTABASAUTI_OK && got==65);
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
    }
}

static void time_tags(bool reg,bool stereo)
{
    const char *status[]={"valid","invalid","valid","absent"};
    const char *duration[]={"0",NULL,"25",NULL}; const char *loop[]={"0",NULL,"1",NULL};
    for (unsigned song=0;song<(reg ? 4u : 5u);++song) {
        uint8_t data[1024]; size_t size; unsigned selected=song==4 ? 1u : song;
        if (reg) {
            char header[256]; const char *times[]={"TIME 00:00\r\n","TIME bad\r\n","TIME 00:00.025 LOOP\r\n",""};
            int n=snprintf(header,sizeof header,"SAP\r\nTYPE R\r\n%s%s\r\n",stereo ? "STEREO\r\n" : "",times[selected]);
            CHECK(n>0 && (size_t)n<sizeof header); size=(size_t)n; memcpy(data,header,size);
            size_t bytes=stereo ? 72u : 36u; memset(data+size,0,bytes); size+=bytes;
        } else {
            size=fixture(data,false,stereo); const char *old="TIME 00:00.100\r\n";
            const char *tags="SONGS 4\r\nDEFSONG 1\r\nTIME 00:00\r\nTIME bad\r\nTIME 00:00.025 LOOP\r\n";
            size_t pos=0; while (pos+strlen(old)<=size && memcmp(data+pos,old,strlen(old))) ++pos;
            CHECK(pos+strlen(old)<=size);
            memmove(data+pos+strlen(tags),data+pos+strlen(old),size-pos-strlen(old));
            memcpy(data+pos,tags,strlen(tags)); size+=strlen(tags)-strlen(old);
        }
        Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
        char number[4]; (void)snprintf(number,sizeof number,"%u",selected);
        maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.subsong",number}};
        h.data=data; h.size=size; h.options=opts; h.count=reg || song==4 ? 1u : 2u;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
        host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        memset(data,0,size); /* queried fields and source are owned */
        const char *keys[]={"SAP.TIME.STATUS","sap.time.duration_ms","sap.time.loop"};
        const char *values[]={status[selected],duration[selected],loop[selected]};
        for (unsigned pass=0;pass<2;++pass) {
            for (unsigned k=0;k<3;++k) {
                char text[24]="guard"; size_t needed=999;
                maktabasauti_result_t r=maktabasauti_sap_desc.get_tag(state,keys[k],text,1,&needed);
                if (!values[k]) CHECK(r==MAKTABASAUTI_E_OUT_OF_RANGE && needed==999 && !strcmp(text,"guard"));
                else {
                    CHECK(r==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==strlen(values[k])+1 && !strcmp(text,"guard"));
                    CHECK(maktabasauti_sap_desc.get_tag(state,keys[k],text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,values[k]));
                }
            }
            unsigned attempts=h.attempts;
            for (unsigned index=0;index<(reg ? 1u : 4u);index++) {
                unsigned expected=reg ? selected : index;
                const char *fields[]={"status","duration_ms","loop"};
                const char *want[]={status[expected],duration[expected],loop[expected]};
                for (unsigned k=0;k<3;k++) {
                    char key[64],text[24]="guard"; size_t needed=999;
                    (void)snprintf(key,sizeof key,"SAP.SUBSONG.%u.TIME.%s",index,fields[k]);
                    maktabasauti_result_t result=maktabasauti_sap_desc.get_tag(state,key,NULL,0,&needed);
                    if (!want[k]) CHECK(result==MAKTABASAUTI_E_OUT_OF_RANGE && needed==999);
                    else {
                        CHECK(result==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==strlen(want[k])+1u);
                        CHECK(maktabasauti_sap_desc.get_tag(state,key,text,needed-1u,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && !strcmp(text,"guard"));
                        CHECK(maktabasauti_sap_desc.get_tag(state,key,text,needed,&needed)==MAKTABASAUTI_OK && !strcmp(text,want[k]));
                    }
                }
            }
            const char *bad_keys[]={"sap.subsong.256.time.status","sap.subsong.999999999999999999999.time.status",
                "sap.subsong.-1.time.status","sap.subsong..time.status","sap.subsong.0.time.",
                "sap.subsong.0.time.other","sap.subsong.0.time.status.extra","sap.subsong.4.time.status",
                "sap.subsong.0.tim","sap.subsong.0","s",""};
            for (size_t k=0;k<sizeof bad_keys/sizeof bad_keys[0];k++) {
                char text[24]="guard"; size_t needed=999;
                CHECK(maktabasauti_sap_desc.get_tag(state,bad_keys[k],text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE && needed==999 && !strcmp(text,"guard"));
            }
            CHECK(h.attempts==attempts);
            int16_t pcm[2]; size_t got;
            maktabasauti_result_t r=maktabasauti_sap_desc.read(state,pcm,1,&got);
            CHECK((!reg && selected==0) ? (r==MAKTABASAUTI_EOF && got==0) : (r==MAKTABASAUTI_OK && got==1));
            CHECK(maktabasauti_sap_desc.reset(state)==MAKTABASAUTI_OK);
        }
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
    }
}

/* A second PLAYER call stalls; restart abandons that call at a frame
 * boundary and later calls advance the counter again. Own guest program. */
static size_t auto_fixture(uint8_t *data,bool reg,bool stereo,bool restart)
{
    size_t n=fixture(data,reg,stereo);
    if (restart && !reg) {
        const uint8_t player[]={0xe6,0x80,0xa5,0x80,0xc9,2,0xf0,0xfe,0x60};
        data[n-6]=8; memcpy(data+n-4,player,sizeof player); n+=sizeof(player)-4;
    }
    return n;
}
static void auto_scheduler(bool reg,bool stereo,bool restart)
{
    uint8_t data[512]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    void *state=NULL,*reference=NULL; int16_t expected[1600],actual_pcm[1600]; size_t got,ref_got,needed;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.scheduler","auto"},{"sap.preflight_limit_ms",reg ? "0" : "100"},{"loop","on"}};
    h.data=data; h.size=auto_fixture(data,reg,stereo,restart); h.options=opts; h.count=3;
    host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    char tag[24],guard[24]; memset(guard,0xa5,sizeof guard); memcpy(tag,guard,sizeof tag);
    CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",tag,1,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && !memcmp(tag,guard,sizeof tag));
    CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,reg ? "none" : restart ? "frame-restart" : "standard"));
    opts[1].value=restart ? "frame-restart" : "standard";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&reference)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(reference,expected,400,&ref_got)==MAKTABASAUTI_OK && ref_got==400);
    CHECK(maktabasauti_sap_desc.read(state,actual_pcm,400,&got)==MAKTABASAUTI_OK && got==ref_got && !memcmp(actual_pcm,expected,got*info.channels*sizeof(int16_t)));
    uint64_t position=77;
    CHECK(maktabasauti_sap_desc.seek(state,200,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==200);
    CHECK(maktabasauti_sap_desc.read(state,actual_pcm,200,&got)==MAKTABASAUTI_OK && got==200 && !memcmp(actual_pcm,expected+200*info.channels,got*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_sap_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.read(state,actual_pcm,400,&got)==MAKTABASAUTI_OK && !memcmp(actual_pcm,expected,got*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,reg ? "none" : restart ? "frame-restart" : "standard"));
    maktabasauti_sap_desc.close(state); maktabasauti_sap_desc.close(reference); state=NULL;
    /* Auto selection is not re-run at repeat boundaries; expected PCM is
     * the same deterministic whole-song restart as explicit mode. */
    opts[1].value="auto"; h.count=4;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    opts[1].value=restart ? "frame-restart" : "standard";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&reference)==MAKTABASAUTI_OK);
    memset(data,0,h.size); /* Both streams must own their original source. */
    CHECK(maktabasauti_sap_desc.read(state,actual_pcm,800,&got)==MAKTABASAUTI_OK && got==800);
    CHECK(maktabasauti_sap_desc.read(reference,expected,800,&ref_got)==MAKTABASAUTI_OK && ref_got==got && !memcmp(actual_pcm,expected,got*info.channels*sizeof(int16_t)));
    CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,reg ? "none" : restart ? "frame-restart" : "standard"));
    maktabasauti_sap_desc.close(state); maktabasauti_sap_desc.close(reference);
    CHECK(h.allocs==h.frees);
}
static void auto_errors(void)
{
    uint8_t data[512]; Host h={0}; maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.scheduler","auto"},{"sap.preflight_limit_ms","99"}};
    h.data=data; h.size=fixture(data,false,false); h.options=opts; h.count=3;
    host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state && h.allocs==h.frees);
    const char *invalid[]={"", "-1", "4294967296", "100x"};
    for (unsigned j=0;j<4;++j) { opts[2].value=invalid[j]; CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state); }
    opts[2].value="4294967295";
    /* Invalid TIME must never be treated as a successful partial scan. */
    for (size_t j=0;j+8<h.size;++j) if (!memcmp(data+j,"00:00.100",9)) { data[j]='x'; break; }
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    h.size=fixture(data,false,false);
    const char *time_line="TIME 00:00.100\r\n"; size_t time_len=strlen(time_line);
    for (size_t j=0;j+time_len<h.size;++j) if (!memcmp(data+j,time_line,time_len)) {
        memmove(data+j,data+j+time_len,h.size-j-time_len); h.size-=time_len; break;
    }
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    h.size=fixture(data,false,false);
    for (size_t j=0;j+9<h.size;++j) if (!memcmp(data+j,"00:00.100",9)) { memcpy(data+j,"00:00.000",9); break; }
    opts[2].value="0";
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==0);
    int16_t pcm[2]; size_t got;
    CHECK(maktabasauti_sap_desc.read(state,pcm,1,&got)==MAKTABASAUTI_EOF && got==0);
    maktabasauti_sap_desc.close(state); state=NULL; opts[2].value="100";
    h.size=fixture(data,false,false);
    data[h.size-4]=0x02; /* PLAYER JAM: never eligible for scheduler retry. */
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state);
    h.size=fixture(data,false,false); data[h.size-4]=0x60;
    /* INIT JAM also remains an execution error. */
    for (size_t j=0;j+6<h.size;++j) if (!memcmp(data+j,"\xff\xff\x00\x20",4)) { data[j+6]=0x02; break; }
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state && h.allocs==h.frees);
    h.size=fixture(data,false,false); h.attempts=0;
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    unsigned attempts=h.attempts; maktabasauti_sap_desc.close(state); state=NULL;
    for (unsigned j=1;j<=attempts;++j) {
        h.attempts=0; h.fail_on=j;
        maktabasauti_result_t r=maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state);
        if (r==MAKTABASAUTI_OK) { maktabasauti_sap_desc.close(state); state=NULL; }
        else CHECK(r==MAKTABASAUTI_E_NO_MEMORY && !state);
        CHECK(h.allocs==h.frees);
    }
    puts("PASS: SAP public auto scheduler: bounded preflight, fixed-mode PCM/seek/reset/repeat, JAM/INIT and allocator failures");
}
static void skctl_host(void)
{
    unsigned pairs=0;static int16_t pcm[2][960*2];
    for(unsigned type=0;type<2;++type)for(unsigned stereo=0;stereo<2;++stereo)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned location=1;location<=3;++location)
    for(unsigned selected=0;selected<2;++selected){
        for(unsigned serial=0;serial<2;++serial){
            uint8_t data[512];Host h={0};maktabasauti_host_t host={0};
            maktabasauti_stream_info_t info;void *state=NULL;
            const maktabasauti_option_t options[]={{"sample_rate","8000"},{"sap.subsong","0"}};
            h.size=sap_skctl_fixture(data,type?'C':'B',stereo!=0,ntsc!=0,location,serial!=0);
            h.data=data;h.options=options;h.count=selected?2:1;
            host.struct_size=sizeof host;host.user=&h;host.alloc=alloc_host;host.realloc=realloc_host;
            host.free=free_host;host.map=map_host;host.option=option_host;
            const maktabasauti_codec_t *codec=&maktabasauti_sap_desc;
            CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
            CHECK(info.total_frames==(selected?480u:960u)&&info.channels==stereo+1u);
            char tag[8];CHECK(codec->get_tag(state,"sap.subsong.selected",tag,sizeof tag,NULL)==MAKTABASAUTI_OK);
            CHECK(!strcmp(tag,selected?"0":"1"));memset(data,0,sizeof data);
            size_t total=0,n;
            while(total<info.total_frames){size_t want=(size_t)info.total_frames-total;if(want>97)want=97;
                CHECK(codec->read(state,pcm[serial]+total*info.channels,want,&n)==MAKTABASAUTI_OK&&n==want);total+=n;}
            int16_t tail[37*2];CHECK(codec->read(state,tail,1,&n)==MAKTABASAUTI_EOF&&!n);
            uint64_t position=999;
            CHECK(codec->seek(state,total-37,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==total-37);
            CHECK(codec->read(state,tail,37,&n)==MAKTABASAUTI_OK&&n==37);
            CHECK(!memcmp(tail,pcm[serial]+(total-37)*info.channels,37*info.channels*sizeof *tail));
            CHECK(codec->reset(state)==MAKTABASAUTI_OK);
            CHECK(codec->read(state,tail,37,&n)==MAKTABASAUTI_OK&&n==37&&!memcmp(tail,pcm[serial],37*info.channels*sizeof *tail));
            codec->close(state);CHECK(h.allocs==h.frees);
        }
        size_t samples=(selected?480u:960u)*(stereo+1u);
        CHECK(!memcmp(pcm[0],pcm[1],samples*sizeof(int16_t)));++pairs;
    }
    printf("PASS: public SAP-B/C SKCTL: %u exact pairs, default/explicit subsongs, owned input, EOF/seek/reset\n",pairs);
}
static void gtia_host(void)
{
    unsigned cases=0;
    for (unsigned type=0;type<2;++type)
    for (unsigned stereo=0;stereo<2;++stereo)
    for (unsigned ntsc=0;ntsc<2;++ntsc)
    for (unsigned sound=0;sound<2;++sound) {
        uint8_t data[512];
        Host h={0}; maktabasauti_host_t host={0};
        maktabasauti_stream_info_t info; void *state=NULL;
        int16_t pcm[3840*2],again[97*2]; size_t got=0,total=0; uint64_t actual=0;
        h.size=sap_gtia_fixture(data,type?'C':'B',stereo,ntsc,sound); h.data=data;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host;
        host.realloc=realloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==3840 && info.channels==stereo+1u);
        memset(data,0,h.size); /* the decoder must own its program image */
        while (total<3840) {
            size_t wanted=3840-total<97 ? 3840-total : 97;
            CHECK(maktabasauti_sap_desc.read(state,pcm+total*info.channels,wanted,&got)==MAKTABASAUTI_OK && got==wanted);
            total+=got;
        }
        CHECK(maktabasauti_sap_desc.read(state,again,97,&got)==MAKTABASAUTI_EOF && got==0);
        unsigned nonzero=0;
        for (size_t i=0;i<3840;++i) {
            nonzero+=pcm[i*info.channels]!=0;
            if (stereo) CHECK(pcm[2*i]==pcm[2*i+1]);
        }
        CHECK(sound ? nonzero>1920 : nonzero==0);
        const uint64_t positions[]={0,17,1920,3839,3840};
        for (unsigned i=0;i<5;++i) {
            CHECK(maktabasauti_sap_desc.seek(state,positions[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==positions[i]);
            maktabasauti_result_t r=maktabasauti_sap_desc.read(state,again,97,&got);
            CHECK(r==(positions[i]==3840 ? MAKTABASAUTI_EOF : MAKTABASAUTI_OK));
            CHECK(got==(3840-positions[i]<97 ? 3840-positions[i] : 97));
            CHECK(!memcmp(again,pcm+positions[i]*info.channels,got*info.channels*sizeof(int16_t)));
        }
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees); ++cases;
    }
    printf("PASS: public SAP-B/C GTIA adapter: %u configurations, PCM, EOF and exact seeks\n",cases);
}
static void covox_host(void)
{
    unsigned cases=0;
    for (unsigned type=0;type<4;++type)
    for (unsigned dac=0;dac<4;++dac)
    for (unsigned ntsc=0;ntsc<2;++ntsc)
    for (unsigned sound=0;sound<2;++sound) {
        uint8_t data[512];
        Host h={0}; maktabasauti_host_t host={0};
        maktabasauti_stream_info_t info; void *state=NULL;
        int16_t pcm[3840*2],again[97*2]; size_t got=0,total=0; uint64_t actual=0;
        h.size=sap_covox_fixture(data,"BCDS"[type],dac,ntsc,sound); h.data=data;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host;
        host.realloc=realloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==3840 && info.channels==2u);
        memset(data,0,h.size); /* the decoder must own its program image */
        while (total<3840) {
            size_t wanted=3840-total<97 ? 3840-total : 97;
            CHECK(maktabasauti_sap_desc.read(state,pcm+total*info.channels,wanted,&got)==MAKTABASAUTI_OK && got==wanted);
            total+=got;
        }
        CHECK(maktabasauti_sap_desc.read(state,again,97,&got)==MAKTABASAUTI_EOF && got==0);
        unsigned nonzero=0;
        for (size_t i=0;i<3840;++i) {
            unsigned side=(dac==0||dac==3)?0u:1u;
            nonzero+=pcm[2*i+side]!=0;CHECK(pcm[2*i+1u-side]==0);
        }
        CHECK(sound ? nonzero>1920 : nonzero==0);
        const uint64_t positions[]={0,17,1920,3839,3840};
        for (unsigned i=0;i<5;++i) {
            CHECK(maktabasauti_sap_desc.seek(state,positions[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==positions[i]);
            maktabasauti_result_t r=maktabasauti_sap_desc.read(state,again,97,&got);
            CHECK(r==(positions[i]==3840 ? MAKTABASAUTI_EOF : MAKTABASAUTI_OK));
            CHECK(got==(3840-positions[i]<97 ? 3840-positions[i] : 97));
            CHECK(!memcmp(again,pcm+positions[i]*info.channels,got*info.channels*sizeof(int16_t)));
        }
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees); ++cases;
    }
    printf("PASS: public SAP-B/C/D/S COVOX adapter: %u configurations, PCM, EOF and exact seeks\n",cases);
}
static void short_time_playback(void)
{
    uint8_t original[512],data[512];
    const char *headers[]={
        "SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nSONGS 2\r\nDEFSONG 1\r\nTIME 00:01\r\nTIME 00:00.025\r\n",
        "SAP\r\nTYPE\tB  \r\nINIT  2000\t\r\nPLAYER\t2100\r\nSONGS  2\r\nDEFSONG\t1\r\nTIME 1\r\nTIME  0.025 \t\r\n"};
    size_t size=fixture(original,false,false);
    const uint8_t *binary=memchr(original,255,size);
    CHECK(binary);
    size_t bytes=size-(size_t)(binary-original);
    int16_t pcm[2][1201];
    for (unsigned i=0;i<2;++i) {
        size_t n=strlen(headers[i]),got;
        memcpy(data,headers[i],n);
        memcpy(data+n,binary,bytes);
        Host h={0}; h.data=data; h.size=n+bytes;
        maktabasauti_host_t host={0};
        host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host; host.free=free_host;
        host.realloc=realloc_host; host.map=map_host; host.option=option_host;
        const maktabasauti_codec_t *codec=&maktabasauti_sap_desc;
        maktabasauti_stream_info_t info; void *state=NULL;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==1200 && info.channels==1);
        CHECK(codec->read(state,pcm[i],1201,&got)==MAKTABASAUTI_OK && got==1200);
        int16_t tail[18]; uint64_t actual;
        CHECK(codec->read(state,tail,1,&got)==MAKTABASAUTI_EOF && !got);
        CHECK(codec->seek(state,1183,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==1183);
        CHECK(codec->read(state,tail,18,&got)==MAKTABASAUTI_OK && got==17);
        CHECK(!memcmp(tail,pcm[0]+1183,17*sizeof *tail));
        CHECK(codec->reset(state)==MAKTABASAUTI_OK);
        CHECK(codec->read(state,tail,18,&got)==MAKTABASAUTI_OK && got==18);
        CHECK(!memcmp(tail,pcm[0],sizeof tail));
        codec->close(state); CHECK(h.allocs==h.frees);
    }
    CHECK(!memcmp(pcm[0],pcm[1],1200*sizeof(int16_t)));
    puts("PASS: SAP short TIME default subsong, 1200 PCM frames, seek/reset/EOF");
}

/* A TYPE B PLAYER which never returns is a main loop: the default choice
 * enters it every frame from the start. One which only returns late is not. */
static void main_loop_player(bool stereo,bool returns)
{
    uint8_t data[512]; size_t size=fixture(data,false,stereo);
    /* INC $D200, then either JMP to itself or a wait of about two frames. */
    static const uint8_t forever[]={0xee,0x00,0xd2,0x4c,0x03,0x21};
    static const uint8_t late[]={0xee,0x00,0xd2,0xa2,40,0xa0,0,0x88,0xd0,0xfd,0xca,0xd0,0xf8,0x60};
    const uint8_t *player=returns ? late : forever; size_t n=returns ? sizeof late : sizeof forever;
    data[size-6]=(uint8_t)(n-1u); memcpy(data+size-4,player,n); size+=n-4u;
    char *time=strstr((char *)data,"00:00.100"); CHECK(time); time[6]='9';
    static const char *const names[]={NULL,"format","frame-restart","standard"};
    static int16_t pcm[4][2*7200]; size_t frames[4]; maktabasauti_result_t end[4]; char mode[4][24];
    for (unsigned k=0;k<4;++k) {
        maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.scheduler",names[k]}};
        Host h={0}; h.data=data; h.size=size; h.options=opts; h.count=names[k] ? 2 : 1;
        maktabasauti_host_t host={0}; maktabasauti_stream_info_t info; void *state=NULL; size_t got,needed; uint64_t actual;
        host.struct_size=sizeof(host); host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host; host.free=free_host; host.map=map_host; host.option=option_host;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==7200u);
        CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",mode[k],sizeof mode[k],&needed)==MAKTABASAUTI_OK);
        for (frames[k]=0;;frames[k]+=got) {
            got=0;
            end[k]=maktabasauti_sap_desc.read(state,pcm[k]+frames[k]*info.channels,7200u-frames[k]<512u ? 7200u-frames[k] : 512u,&got);
            if (end[k]!=MAKTABASAUTI_OK || !got || frames[k]+got==7200u) { frames[k]+=got; break; }
        }
        if (k<3) {
            int16_t again[2*64];
            CHECK(maktabasauti_sap_desc.seek(state,3000,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==3000);
            CHECK(maktabasauti_sap_desc.read(state,again,64,&got)==MAKTABASAUTI_OK && got==64);
            CHECK(!memcmp(again,pcm[k]+3000u*info.channels,64u*info.channels*sizeof(int16_t)));
        }
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
        unsigned attempts=h.attempts;
        if (!k) for (unsigned fail=1;fail<=attempts;++fail) {
            Host f={0}; f.data=data; f.size=size; f.options=opts; f.count=1; f.fail_on=fail; host.user=&f; state=NULL;
            maktabasauti_result_t r=maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state);
            if (r==MAKTABASAUTI_OK) { maktabasauti_sap_desc.close(state); CHECK(f.allocs==f.frees); break; }
            CHECK(r==MAKTABASAUTI_E_NO_MEMORY && !state && f.allocs==f.frees);
        }
    }
    size_t bytes=7200u*(stereo ? 2u : 1u)*sizeof(int16_t);
    CHECK(!strcmp(mode[2],"frame-restart") && !strcmp(mode[3],"standard"));
    CHECK(!strcmp(mode[0],returns ? "standard" : "frame-restart") && !strcmp(mode[1],mode[0]));
    CHECK(frames[0]==7200u && frames[1]==7200u && !memcmp(pcm[0],pcm[1],bytes));
    if (returns) CHECK(frames[3]==7200u && !memcmp(pcm[0],pcm[3],bytes) && memcmp(pcm[0],pcm[2],bytes));
    else CHECK(!memcmp(pcm[0],pcm[2],bytes) && end[3]==MAKTABASAUTI_E_CORRUPT_DATA && frames[3]<7200u);
}
/* A finite PLAYER delays every fourth call. Only a repeated overrun of
 * two deadlines should select restart, and a failed retry must not discard
 * a successful standard preflight. */
static void auto_overrun(bool stereo, unsigned variant)
{
    uint8_t data[512]={0};
    size_t size=fixture(data,false,stereo);
    char *time=strstr((char *)data,"00:00.100"); CHECK(time); time[6]='9';
    uint8_t player[]={
        0xe6,0x80,0xa5,0x80,0x8d,0x00,0xd2, /* advance and expose call counter */
        0x29,0x03,0xf0,0x01,0x60,           /* wait every fourth invocation */
        0xa5,0x81,0xf0,0x01,0xea,           /* optional JAM if interrupted */
        0xe6,0x81,0xa2,68,0xa0,0,0x88,0xd0,0xfd,0xca,0xd0,0xf8,
        0xc6,0x81,0x60
    };
    if (variant==1) player[20]=40;  /* one missed deadline per wait */
    if (variant==2) player[8]=31;   /* only one long wait before TIME */
    if (variant==3) player[16]=2;   /* only restart encounters JAM */
    data[size-6]=(uint8_t)(sizeof player-1);
    memcpy(data+size-4,player,sizeof player); size+=sizeof player-4;
    maktabasauti_option_t opts[]={{"sample_rate","8000"},{"sap.scheduler","auto"}};
    Host h={0}; h.data=data; h.size=size; h.options=opts; h.count=2;
    maktabasauti_host_t host={0}; maktabasauti_stream_info_t info;
    host.struct_size=sizeof host; host.user=&h; host.alloc=alloc_host; host.realloc=realloc_host;
    host.free=free_host; host.map=map_host; host.option=option_host;
    static int16_t pcm[2][7200*2];
    const char *expected=variant ? "standard" : "frame-restart";
    for (unsigned k=0;k<4;k++) {
        void *state=NULL; size_t got,needed; uint64_t at; char tag[24];
        if (k==1) opts[1].value=expected;
        if (k==2) opts[1].value="format";
        if (k==3) h.count=1;
        unsigned slot=k?1:0;
        CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_sap_desc.get_tag(state,"sap.scheduler.selected",tag,sizeof tag,&needed)==MAKTABASAUTI_OK);
        CHECK(!strcmp(tag,expected));
        CHECK(maktabasauti_sap_desc.read(state,pcm[slot],7200,&got)==MAKTABASAUTI_OK && got==7200);
        int16_t again[128];
        CHECK(maktabasauti_sap_desc.seek(state,3100,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK && at==3100);
        CHECK(maktabasauti_sap_desc.read(state,again,64,&got)==MAKTABASAUTI_OK && got==64);
        CHECK(!memcmp(again,pcm[slot]+3100*info.channels,64*info.channels*sizeof(int16_t)));
        if (k) CHECK(!memcmp(pcm[0],pcm[1],7200*info.channels*sizeof(int16_t)));
        maktabasauti_sap_desc.close(state); CHECK(h.allocs==h.frees);
    }
}

int main(int argc,char **argv)
{
    bool files_only=argc>1 && !strcmp(argv[1],"--files-only");
    if (!files_only) {
    short_time_playback();
    for (unsigned st=0;st<2;++st) for (unsigned v=0;v<4;++v) auto_overrun(st!=0,v);
    for (unsigned st=0;st<2;++st) { main_loop_player(st!=0,false); main_loop_player(st!=0,true); }
    skctl_host(); gtia_host(); covox_host();
#ifdef SAP_TEST_DEFAULT
    default_registry();
#endif
    for (unsigned r=0;r<2u;++r) for (unsigned s=0;s<2u;++s) { direct(r!=0,s!=0);for(unsigned mode=0;mode<3;++mode)host_api(r!=0,s!=0,mode); }
    allocation_failures(false); allocation_failures(true); allocation_seek_failure(); checkpoint_pressure(); option_validation(false); option_validation(true); additional_types();
    for (unsigned r=0;r<2;++r) for (unsigned st=0;st<2;++st) seek_limit_test(r!=0,st!=0);
    for (unsigned r=0;r<2;++r) for (unsigned st=0;st<2;++st) seek_host_recovery(r!=0,st!=0);
    for (unsigned st=0;st<2;++st) for (unsigned r=0;r<2;++r) fault_reset_test(st!=0,r!=0);
    for (unsigned type=0;type<5;++type) for (unsigned st=0;st<2;++st) repeat_seek_test(type,st!=0);
    allocation_read_failure(false); allocation_read_failure(true);
    for (unsigned r=0;r<2;++r) for (unsigned st=0;st<2;++st) time_tags(r!=0,st!=0);
    optional_cache_fault(); auto_errors();
    for (unsigned st=0;st<2;++st) {
        auto_scheduler(false,st!=0,false); auto_scheduler(false,st!=0,true); auto_scheduler(true,st!=0,false);
    }
    }
    bool restart=false,automatic=false; const char *song=NULL;
    for (int i=files_only ? 2 : 1;i<argc;++i) {
        if (!strcmp(argv[i],"--frame-restart")) restart=true;
        else if (!strcmp(argv[i],"--auto")) automatic=true;
        else if (!strcmp(argv[i],"--subsong")) { CHECK(i+1<argc); song=argv[++i]; }
        else host_file(argv[i],restart,automatic,song);
    }
    puts("PASS: native MaktabaSauti SAP adapter and host"); return 0;
}
