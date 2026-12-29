#include "maktabasauti/maktabasauti_codec.h"
#include <stdbool.h>
#include "atari8_codec_read_contract.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_lzss_pokey_desc, maktabasauti_sap_desc;
typedef struct {
    const uint8_t *data; size_t size;
    unsigned attempts,fail_on,allocs,frees; size_t max_request;
    const maktabasauti_option_t *options; size_t count;
} Host;
static void *MAKTABASAUTI_CALL alloc_host(void *u,size_t n)
{ Host *h=u; if(n>h->max_request)h->max_request=n; if (++h->attempts==h->fail_on) return NULL; void *p=malloc(n); if (p) ++h->allocs; return p; }
static void *MAKTABASAUTI_CALL realloc_host(void *u,void *p,size_t n)
{ Host *h=u; if(n>h->max_request)h->max_request=n; if (++h->attempts==h->fail_on) return NULL; bool fresh=!p; void *q=realloc(p,n); if (q && fresh) ++h->allocs; return q; }
static void MAKTABASAUTI_CALL free_host(void *u,void *p)
{ Host *h=u; CHECK(p); ++h->frees; free(p); }
static maktabasauti_result_t MAKTABASAUTI_CALL map_host(void *u,maktabasauti_reader_t *r,const uint8_t **data,size_t *size)
{ Host *h=u; (void)r; *data=h->data; *size=h->size; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL option_host(void *u,const char *key)
{ Host *h=u; for (size_t i=0;i<h->count;++i) if (!strcmp(h->options[i].key,key)) return h->options[i].value; return NULL; }
static maktabasauti_host_t host_for(Host *h)
{
    maktabasauti_host_t host={0}; host.struct_size=sizeof host; host.user=h;
    host.alloc=alloc_host; host.realloc=realloc_host; host.free=free_host;
    host.map=map_host; host.option=option_host; return host;
}
static void packed_fixture(uint8_t data[14])
{
    memset(data,0,14); data[0]=255; data[8]=0xaf; data[9]=71;
    data[10]=2; data[11]=254; data[12]=14; data[13]=93;
}
static size_t sap_fixture(uint8_t *data,bool ntsc,unsigned fastplay)
{
    int h=sprintf((char *)data,"SAP\r\nTYPE R\r\n%sFASTPLAY %u\r\n\r\n",ntsc ? "NTSC\r\n" : "",fastplay);
    for (unsigned n=0;n<16;++n) {
        uint8_t *p=data+(size_t)h+9*n; memset(p,0,9);
        p[0]=n==15 ? 93 : 71; p[1]=0xaf;
    }
    return (size_t)h+16*9;
}
static size_t drain(const maktabasauti_codec_t *codec,void *state,int16_t *out,size_t cap)
{
    size_t total=0;
    for (;;) {
        size_t got=99;
        CHECK(total+257<=cap);
        maktabasauti_result_t r=codec->read(state,out+total,257,&got);
        total+=got;
        if (r==MAKTABASAUTI_EOF) { CHECK(!got); return total; }
        CHECK(r==MAKTABASAUTI_OK && got>0 && got<=257);
    }
}
static size_t profile_fixture(uint8_t data[14],unsigned bits,bool legacy)
{
    packed_fixture(data);
    if (legacy) {
        data[9]=5; data[10]=71; data[11]=bits==8 ? 0xfc : bits==12 ? 0xfe : 0xff;
        if (bits==8) { data[12]=93; return 13; }
        data[12]=bits==12 ? 6 : 14; data[13]=93; return 14;
    }
    if (bits==8) { data[11]=0xec; data[12]=93; return 13; }
    if (bits==12) { data[11]=0xfc; data[12]=6; data[13]=93; }
    return 14;
}
static void playback(bool ntsc,bool custom,unsigned bits,bool legacy)
{
    const maktabasauti_codec_t *codec=&maktabasauti_lzss_pokey_desc;
    uint8_t packed[14],sap[256]; size_t packed_size=profile_fixture(packed,bits,legacy);
    const char *profile=bits==8 ? "lzss8" : bits==12 ? "lzss12" : "lzss16";
    maktabasauti_option_t options[]={{"lzss.profile",profile},{"lzss.clock",ntsc ? "ntsc" : "pal"},
        {"lzss.fastplay","156"},{"lzss.sample_rate",ntsc ? "22050" : "48000"},{"loop","off"},
        {"lzss.version",legacy ? "legacy" : "current"}};
    unsigned interval=custom ? 156 : (ntsc ? 262 : 312);
    if (!custom) options[2].key="unrelated";
    Host h={0},reference={0}; h.data=packed; h.size=packed_size; h.options=options; h.count=6;
    reference.data=sap; reference.size=sap_fixture(sap,ntsc,interval);
    maktabasauti_option_t rate={"sample_rate",ntsc ? "22050" : "48000"};
    reference.options=&rate; reference.count=1;
    maktabasauti_host_t host=host_for(&h),other=host_for(&reference);
    maktabasauti_stream_info_t info,ref_info; void *state=NULL,*ref=NULL;
    CHECK(codec->probe(codec,packed,sizeof packed,"song.lz16")==0);
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    atari8_codec_bad_reads(codec,state);
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&other,NULL,&ref_info,&ref)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==ref_info.total_frames && info.channels==1 && info.sample_rate==ref_info.sample_rate);
    CHECK(!strcmp(info.codec_name,"lzss-pokey-experimental") && !strcmp(info.container_name,profile));
    memset(packed,0,sizeof packed); /* Successful open owns its playback data. */
    int16_t actual[17000],expected[17000]; size_t got;
    CHECK(codec->read(state,NULL,0,&got)==MAKTABASAUTI_OK && !got);
    size_t n=drain(codec,state,actual,17000),m=drain(&maktabasauti_sap_desc,ref,expected,17000);
    CHECK(n==m && n==info.total_frames && !memcmp(actual,expected,n*sizeof *actual));
    bool audible=false; for (size_t i=0;i<n;++i) audible |= actual[i]!=0; CHECK(audible);
    uint64_t position=999;
    CHECK(codec->seek(state,37,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==37);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(actual,expected+37,128*sizeof *actual));
    position=999;
    CHECK(codec->seek(state,n+1,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_E_OUT_OF_RANGE && position==999);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected+165,128*sizeof *actual));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,128*sizeof *actual));
    CHECK(codec->seek(state,n,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==n);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_EOF && !got && !codec->last_error(state));
    codec->close(state); maktabasauti_sap_desc.close(ref);
    profile_fixture(packed,bits,legacy); options[4].value="on";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(codec->read(state,actual,n+128,&got)==MAKTABASAUTI_OK && got==n+128);
    CHECK(!memcmp(actual,expected,n*sizeof *actual));
    CHECK(!memcmp(actual+n,expected,128*sizeof *actual));
    codec->close(state);
    CHECK(h.allocs==h.frees && reference.allocs==reference.frees);
}
static void exact_frames(unsigned bits,bool legacy)
{
    uint8_t packed[14],sap[256]; memset(packed,0,sizeof packed);
    packed[0]=255; packed[8]=0xaf;
    size_t size;
    if (legacy) { packed[9]=1; packed[10]=71; }
    else { packed[9]=71; packed[10]=0; }
    packed[11]=bits==8 ? (legacy ? 0xfd : 0xed) :
        bits==12 ? (legacy ? 0xff : 0xfd) : (legacy ? 0xff : 0xfe);
    if (bits==8) size=12;
    else { packed[12]=bits==12 ? 6 : 15; size=13; }
    const char *profile=bits==8 ? "lzss8" : bits==12 ? "lzss12" : "lzss16";
    maktabasauti_option_t opts[]={{"lzss.profile",profile},{"lzss.clock","pal"},
        {"lzss.version",legacy ? "legacy" : "current"},{"lzss.frames","16"}};
    Host h={0},reference={0}; h.data=packed; h.size=size; h.options=opts; h.count=3;
    reference.data=sap; reference.size=sap_fixture(sap,false,312); sap[reference.size-9]=71;
    maktabasauti_host_t host=host_for(&h),other=host_for(&reference);
    maktabasauti_stream_info_t info,ref_info; void *state=NULL,*ref=NULL;
    const maktabasauti_codec_t *codec=&maktabasauti_lzss_pokey_desc;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state);
    h.count=4;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_sap_desc.open(&maktabasauti_sap_desc,&other,NULL,&ref_info,&ref)==MAKTABASAUTI_OK);
    int16_t actual[17000],expected[17000]; size_t got;
    size_t n=drain(codec,state,actual,17000),m=drain(&maktabasauti_sap_desc,ref,expected,17000);
    CHECK(n==m && n==info.total_frames && !memcmp(actual,expected,n*sizeof *actual));
    uint64_t position;
    CHECK(codec->seek(state,37,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==37);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(actual,expected+37,128*sizeof *actual));
    codec->close(state); state=NULL; maktabasauti_sap_desc.close(ref);
    for (unsigned i=0;i<2;++i) {
        opts[3].value=i ? "17" : "15";
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state);
    }
    opts[3].value="0";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    CHECK(h.allocs==h.frees && reference.allocs==reference.frees);
}

static void failures(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_lzss_pokey_desc;
    uint8_t data[14]; packed_fixture(data);
    maktabasauti_option_t options[]={{"lzss.profile","lzss16"},{"lzss.clock","pal"},{"lzss.frame_limit","16"}};
    Host h={0}; h.data=data; h.size=sizeof data; h.options=options; h.count=3;
    maktabasauti_host_t host=host_for(&h); maktabasauti_stream_info_t info; void *state=NULL;
    for (unsigned i=0;i<10;++i) {
        h.count=3; h.size=sizeof data; options[0].value="lzss16"; options[1].value="pal";
        options[2].key="lzss.frame_limit"; options[2].value="16";
        maktabasauti_result_t expected=MAKTABASAUTI_E_INVALID_ARGUMENT;
        if (i==0) h.count=1;
        if (i==1) options[0].value="lzss24";
        if (i==2) options[1].value="guess";
        if (i==3) options[2].value="0";
        if (i==4) options[2].value="1000001";
        if (i==5) options[2].value="15";
        if (i==6) { options[2].key="lzss.fastplay"; options[2].value="32768"; }
        if (i==7) h.size=13; /* No final literal; copy still pending. */
        if (i==8) { options[2].key="sample_rate"; options[2].value="7999"; }
        if (i==9) { options[2].key="lzss.version"; options[2].value="unknown"; }
        if (i==1 || i==5) expected=MAKTABASAUTI_E_UNSUPPORTED_FEATURE;
        if (i==7) expected=MAKTABASAUTI_E_CORRUPT_DATA;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==expected && !state);
        CHECK(h.allocs==h.frees);
    }
    h.size=sizeof data; options[2].key="lzss.frame_limit"; options[2].value="16";
    bool success=false;
    for (unsigned fail=1;fail<64;++fail) {
        h.attempts=0; h.fail_on=fail;
        maktabasauti_result_t r=codec->open(codec,&host,NULL,&info,&state);
        if (r==MAKTABASAUTI_OK) { codec->close(state); success=true; }
        else CHECK(r==MAKTABASAUTI_E_NO_MEMORY && !state);
        CHECK(h.allocs==h.frees);
        if (success) break;
    }
    CHECK(success);
}
static void public_host(void)
{
    uint8_t data[14]; packed_fixture(data);
    maktabasauti_registry_t *registry=NULL;
#ifndef LZSS_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_lzss_pokey_desc)==MAKTABASAUTI_OK);
#else
    /* Historical lookup names stay stable. Flags carry release status. */
    static const char *const names[]={
        "lzss-pokey-experimental","lzss-pokey-stream-experimental",
        "lzss-pokey-custom-experimental","lz8","lz12","lz16","lzss"
    };
    bool found[sizeof names/sizeof names[0]]={false};
    for (size_t i=0;i<maktabasauti_registry_codec_count(maktabasauti_default_registry());++i) {
        maktabasauti_codec_info_t info={0}; info.struct_size=sizeof info;
        CHECK(maktabasauti_registry_codec_info(maktabasauti_default_registry(),i,&info)==MAKTABASAUTI_OK);
        for(size_t j=0;j<sizeof names/sizeof names[0];j++)if(!strcmp(info.name,names[j])){
            CHECK(!found[j]);
            CHECK(info.flags&MAKTABASAUTI_CODEC_CAN_DECODE);
            CHECK(!(info.flags&MAKTABASAUTI_CODEC_EXPERIMENTAL));
            CHECK(!strstr(info.description,"experimental"));
            found[j]=true;
        }
    }
    for(size_t j=0;j<sizeof names/sizeof names[0];j++)CHECK(found[j]);
#endif
    maktabasauti_option_t options[]={{"lzss.profile","lzss16"},{"lzss.clock","pal"},{"lzss.seek_limit_seconds","0"}};
    /* 0: an unknown name, 1: the explicit codec, 2: the extension, which only the plain codecs of the default registry know. */
    for (unsigned forced=0;forced<3;++forced) {
        maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL;
        params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
        params.registry=registry; params.codec=forced==1 ? "lzss-pokey-experimental" : NULL;
        params.name_hint=forced ? "song.lz16" : "song.lz"; params.options=options; params.option_count=3;
        CHECK(maktabasauti_io_from_memory(data,sizeof data,NULL,&params.io)==MAKTABASAUTI_OK);
        maktabasauti_result_t r=maktabasauti_decoder_open(&params,&decoder);
#ifdef LZSS_TEST_DEFAULT
        if (forced==2) {
            maktabasauti_stream_info_t info={0}; info.struct_size=sizeof info;
            CHECK(r==MAKTABASAUTI_OK && decoder && maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK);
            CHECK(!strcmp(info.codec_name,"lz16")); maktabasauti_decoder_close(decoder); continue;
        }
#endif
        if (forced!=1) {
            CHECK(r==MAKTABASAUTI_E_UNSUPPORTED_FORMAT && !decoder);
            params.io.close(params.io.user); /* Failed open leaves input caller-owned. */
            continue;
        }
        CHECK(r==MAKTABASAUTI_OK && decoder);
        int16_t pcm[128]; size_t got;
        CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
        int16_t first[128]; memcpy(first,pcm,sizeof first); uint64_t actual=77,position;
        CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
        CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==128);
        CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
        CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(pcm,first,sizeof first));
        maktabasauti_decoder_close(decoder);
    }
    maktabasauti_registry_destroy(registry);
}
static void seek_limit_option(void)
{
    uint8_t packed[14]; packed_fixture(packed); Host h={0};
    maktabasauti_option_t opts[]={{"lzss.profile","lzss16"},{"lzss.clock","pal"},
        {"lzss.seek_limit_seconds","0"},{"sample_rate","8000"}};
    h.data=packed; h.size=sizeof packed; h.options=opts; h.count=4;
    maktabasauti_host_t host=host_for(&h); maktabasauti_stream_info_t info; void *state=NULL;
    const maktabasauti_codec_t *codec=&maktabasauti_lzss_pokey_desc;
    int16_t expected[256],actual_pcm[128]; size_t got; uint64_t actual=77;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,expected,256,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual_pcm,128,&got)==MAKTABASAUTI_OK && !memcmp(actual_pcm,expected,sizeof actual_pcm));
    CHECK(codec->seek(state,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(codec->read(state,actual_pcm,128,&got)==MAKTABASAUTI_OK && !memcmp(actual_pcm,expected+128,sizeof actual_pcm));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK); codec->close(state); state=NULL;
    const char *values[]={"4294967295","","-1","4294967296"};
    for (unsigned j=0;j<4;++j) {
        opts[2].value=values[j]; maktabasauti_result_t r=codec->open(codec,&host,NULL,&info,&state);
        if (!j) { CHECK(r==MAKTABASAUTI_OK); codec->close(state); state=NULL; }
        else CHECK(r==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    CHECK(h.allocs==h.frees);
}
static void bounded_storage(void)
{
    /* 100000 constant register frames in <1 KiB, with normal final literal.
     * Only AUDF1 varies in the bitstream; the initial AUDC1 stays audible. */
    uint8_t data[1024]={255};data[8]=0xaf;data[9]=71;
    size_t n=10;unsigned produced=1,token=0;size_t flags=0;
    while(produced<100000u){
        if(!(token&7u)){flags=n;data[n++]=0;}
        unsigned left=100000u-produced;
        if(left==1){data[flags]|=(uint8_t)(1u<<(token&7u));data[n++]=71;++produced;}
        else{
            unsigned count=left-1u;if(count>256u)count=256u;
            data[n++]=(uint8_t)(produced-3u);data[n++]=(uint8_t)count;produced+=count;
        }
        ++token;CHECK(n<sizeof data);
    }
    Host h={0};h.data=data;h.size=n;
    maktabasauti_option_t opts[]={{"lzss.profile","lzss16"},{"lzss.clock","pal"},
        {"lzss.frame_limit","100000"},{"lzss.fastplay","1"},{"sample_rate","8000"}};
    h.options=opts;h.count=5;maktabasauti_host_t host=host_for(&h);
    maktabasauti_stream_info_t info;void *state=NULL;
    CHECK(maktabasauti_lzss_pokey_desc.open(&maktabasauti_lzss_pokey_desc,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(h.attempts==2 && h.max_request<65536u && info.total_frames>128u);
    unsigned attempts=h.attempts;memset(data,0,sizeof data);
    int16_t first[128],again[128];size_t got;uint64_t actual=999;
    CHECK(maktabasauti_lzss_pokey_desc.read(state,first,128,&got)==MAKTABASAUTI_OK&&got==128);
    CHECK(maktabasauti_lzss_pokey_desc.reset(state)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_lzss_pokey_desc.read(state,again,128,&got)==MAKTABASAUTI_OK&&!memcmp(first,again,sizeof first));
    CHECK(maktabasauti_lzss_pokey_desc.seek(state,37,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==37);
    CHECK(h.attempts==attempts);
    maktabasauti_lzss_pokey_desc.close(state);CHECK(h.allocs==h.frees);
    printf("PASS: LZSS 100000 frames: %zu compressed bytes, max allocation %zu, two owned allocations and no playback allocation\n",n,h.max_request);
}
int main(void)
{
    const unsigned profiles[]={8,12,16};
    for (unsigned i=0;i<3;++i) for (unsigned ntsc=0;ntsc<2;++ntsc)
        for (unsigned fast=0;fast<2;++fast) for (unsigned legacy=0;legacy<2;++legacy)
            playback(ntsc!=0,fast!=0,profiles[i],legacy!=0);
    for (unsigned i=0;i<3;++i) for (unsigned legacy=0;legacy<2;++legacy)
        exact_frames(profiles[i],legacy!=0);
    bounded_storage();
    seek_limit_option(); failures(); public_host();
    puts("PASS: explicit LZSS POKEY adapter/host, PCM, seek, reset and allocation failures");
    return 0;
}
