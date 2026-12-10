#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/retro/atari8/atari8_mpt_player.h"
#include "mpt_sequence_fixture.h"
#include "atari8_codec_read_contract.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_mpt_desc;
typedef struct {
    uint8_t bytes[4096];size_t size;
    maktabasauti_option_t options[12];size_t count;
    unsigned attempts,fail_on,allocs,frees;
} Host;
static void *MAKTABASAUTI_CALL allocate(void *user,size_t size)
{Host *h=user;if(++h->attempts==h->fail_on)return NULL;void *p=malloc(size);if(p)++h->allocs;return p;}
static void MAKTABASAUTI_CALL release(void *user,void *p)
{Host *h=user;CHECK(p);++h->frees;free(p);}
static maktabasauti_result_t MAKTABASAUTI_CALL map(void *user,maktabasauti_reader_t *reader,const uint8_t **data,size_t *size)
{Host *h=user;(void)reader;*data=h->bytes;*size=h->size;return MAKTABASAUTI_OK;}
static const char *MAKTABASAUTI_CALL option(void *user,const char *key)
{Host *h=user;for(size_t i=0;i<h->count;++i)if(!strcmp(h->options[i].key,key))return h->options[i].value;return NULL;}
static maktabasauti_host_t host_for(Host *h)
{maktabasauti_host_t host={0};host.struct_size=sizeof host;host.user=h;host.alloc=allocate;host.free=release;host.map=map;host.option=option;return host;}
static void fixture(Host *h)
{
    memset(h,0,sizeof *h);uint8_t tracks[4][8];const uint8_t pattern[]={0x40,1};
    const uint8_t *patterns[4]={pattern,pattern,pattern,pattern};const size_t sizes[4]={2,2,2,2};
    for(unsigned ch=0;ch<4;++ch)for(unsigned i=0;i<8;i+=2){tracks[ch][i]=(uint8_t)(i==6?254:ch);tracks[ch][i+1]=0;}
    h->size=mpt_sequence_fixture(h->bytes,patterns,sizes,(const uint8_t (*)[8])tracks,1,2);
    unsigned offset=(unsigned)(h->bytes[6]|h->bytes[7]<<8)-0x4000+6;
    for(unsigned i=0;i<32;i+=2){h->bytes[offset+i]=0xaf;h->bytes[offset+i+1]=0;}
    h->bytes[offset+35]=0x10;h->bytes[offset+40]=255;
    const maktabasauti_option_t options[]={{"mpt.profile","mpt24"},{"mpt.variant","mpt"},{"mpt.clock","pal"},
        {"sample_rate","8000"},{"mpt.bass_low","134579ab"},{"mpt.bass_high","12345678"}};
    memcpy(h->options,options,sizeof options);h->count=6;
}
static int16_t actual[100000],expected[100000];
static void playback(unsigned variant,unsigned ntsc,unsigned rate,bool finite)
{
    Host h;fixture(&h);char rate_text[16];snprintf(rate_text,sizeof rate_text,"%u",rate);
    h.options[1].value=variant?"mpd":"mpt";h.options[2].value=ntsc?"ntsc":"pal";h.options[3].value=rate_text;
    if(finite){
        for(unsigned ch=0;ch<4;++ch)h.bytes[0x1d0+ch*8+6]=(uint8_t)ch;
        h.options[6]=(maktabasauti_option_t){"mpt.end","track0"};
        h.options[7]=(maktabasauti_option_t){"mpt.start_position","1"};h.count=8;
    }
    /* A full 256-byte profile, copied rather than retained from host options. */
    char low_text[513],high_text[513];uint8_t low[256],high[256];
    for(unsigned i=0;i<256;++i){low[i]=(uint8_t)(i*13+1);high[i]=(uint8_t)i;
        snprintf(low_text+2*i,3,"%02x",low[i]);snprintf(high_text+2*i,3,"%02x",high[i]);}
    h.options[4].value=low_text;h.options[5].value=high_text;
    Atari8Mpt module;CHECK(atari8_mpt_parse(h.bytes,h.size,variant?ATARI8_MPT_MPD:ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
    Atari8MptPlayerConfig config={0};config.module=&module;config.bass=(Atari8MptBassTable){low,high,256};
    config.call_limit=30000;config.rate=rate;config.ntsc=ntsc!=0;config.dc_block=true;config.refresh=true;
    config.end_policy=finite?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;config.start_position=finite?1u:0u;
    config.init_address=0xbcd;config.play_address=0x503;config.bass_low_address=0x9c6;config.bass_high_address=0xa05;
    Atari8MptPlayer ref;CHECK(atari8_mpt_player_open(&ref,&config)==ATARI8_MPT_OK);
    size_t total=0,n;Atari8MptResult r;
    do{int16_t pcm[257][2];r=atari8_mpt_player_read(&ref,pcm,257,&n);CHECK(total+n<=100000);
        for(size_t i=0;i<n;++i)expected[total+i]=pcm[i][0];
        total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF&&total>256);
    const maktabasauti_codec_t *codec=&maktabasauti_mpt_desc;
    maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state=NULL;
    CHECK(codec->probe(codec,h.bytes,h.size,"song.mpt")==0);
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.channels==1&&info.sample_rate==rate&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH&&
        info.native_format==MAKTABASAUTI_FORMAT_S16&&!strcmp(info.codec_name,"mpt-experimental"));
    atari8_codec_bad_reads(codec,state);
    memset(h.bytes,0,sizeof h.bytes);memset(low_text,0,sizeof low_text);memset(high_text,0,sizeof high_text);
    size_t got=0,pos=0;
    do{CHECK(pos+257<=100000);maktabasauti_result_t mr=codec->read(state,actual+pos,257,&got);
        pos+=got;if(mr==MAKTABASAUTI_EOF){CHECK(!got);break;}CHECK(mr==MAKTABASAUTI_OK&&got); }while(1);
    CHECK(pos==total&&!memcmp(actual,expected,total*sizeof *actual)&&!codec->last_error(state));
    uint64_t seek=99;CHECK(codec->seek(state,37,MAKTABASAUTI_SEEK_EXACT,&seek)==MAKTABASAUTI_OK&&seek==37);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected+37,128*sizeof *actual));
    seek=99;CHECK(codec->seek(state,total+1,MAKTABASAUTI_SEEK_EXACT,&seek)==MAKTABASAUTI_E_OUT_OF_RANGE&&seek==99);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&!memcmp(actual,expected+165,128*sizeof *actual));
    CHECK(codec->seek(state,total,MAKTABASAUTI_SEEK_APPROX,&seek)==MAKTABASAUTI_OK&&seek==total);
    CHECK(codec->read(state,actual,1,&got)==MAKTABASAUTI_EOF&&!got);
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&!memcmp(actual,expected,128*sizeof *actual));
    CHECK(h.attempts==2);codec->close(state);CHECK(h.allocs==h.frees);
}
static void failures(void)
{
    const maktabasauti_codec_t *c=&maktabasauti_mpt_desc;Host h;fixture(&h);
    maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state=NULL;
    const char *bad[]={"", "1", "xx", "12345"};
    for(unsigned i=0;i<4;++i){h.options[4].value=bad[i];CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);}
    fixture(&h);h.options[1].value="md2";CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state);
    fixture(&h);h.count=2;CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);
    const maktabasauti_option_t invalid[]={
        {"mpt.clock","auto"},{"mpt.profile","custom"},{"mpt.call_limit","0"},
        {"mpt.fastplay","65536"},{"mpt.play_address","-1"},{"mpt.start_position","128"},
        {"mpt.end","automatic"},{"sample_rate","7999"},{"loop","on"}};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i){
        fixture(&h);h.options[6]=invalid[i];h.count=7;
        /* Replace existing keys rather than rely on duplicate-key ordering. */
        for(unsigned j=0;j<6;++j)if(!strcmp(h.options[j].key,invalid[i].key))h.options[j]=invalid[i];
        maktabasauti_result_t error=c->open(c,&host,NULL,&info,&state);
        CHECK((error==MAKTABASAUTI_E_INVALID_ARGUMENT||error==MAKTABASAUTI_E_UNSUPPORTED_FEATURE)&&!state&&!h.allocs);
    }
    for(unsigned fail=1;fail<=2;++fail){fixture(&h);h.fail_on=fail;
        CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&h.allocs==h.frees);}
    fixture(&h);h.count=4;CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    size_t got;maktabasauti_result_t r=c->read(state,actual,10000,&got);
    CHECK(r==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&got>0&&c->last_error(state));
    CHECK(c->read(state,actual,1,&got)==r&&!got);CHECK(c->reset(state)==MAKTABASAUTI_OK&&!c->last_error(state));c->close(state);
    fixture(&h);h.options[6]=(maktabasauti_option_t){"mpt.call_limit","1"};h.count=7;
    CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(c->read(state,actual,10000,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&got>0&&strstr(c->last_error(state),"limit"));c->close(state);
    fixture(&h);h.options[6]=(maktabasauti_option_t){"mpt.seek_limit_seconds","0"};h.count=7;
    CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_OK);uint64_t position=999;
    CHECK(c->seek(state,1,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_E_OUT_OF_RANGE&&position==999);
    CHECK(c->reset(state)==MAKTABASAUTI_OK);c->close(state);CHECK(h.allocs==h.frees);
}
static void public_host(void)
{
    Host h;fixture(&h);
    maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_mpt_desc)==MAKTABASAUTI_OK);
    maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;params.registry=registry;
#ifdef MPT_TEST_DEFAULT
    params.registry=NULL;
#endif
    CHECK(maktabasauti_io_from_memory(h.bytes,h.size,NULL,&params.io)==MAKTABASAUTI_OK);
    params.codec="mpt-experimental";params.options=h.options;params.option_count=h.count;
    maktabasauti_decoder_t *decoder=NULL;CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    int16_t first[512],again[512];size_t got;
    CHECK(maktabasauti_decoder_read(decoder,first,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==512);
    bool audible=false;for(unsigned i=0;i<512;++i)audible|=first[i]!=0;CHECK(audible);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,again,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==512&&!memcmp(first,again,sizeof first));
    uint64_t actual_frame;CHECK(maktabasauti_decoder_seek(decoder,311,MAKTABASAUTI_SEEK_EXACT,&actual_frame)==MAKTABASAUTI_OK&&actual_frame==311);
    CHECK(maktabasauti_decoder_read(decoder,again,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(first+311,again,128*sizeof *again));
    maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);
}
int main(void)
{
    const unsigned rates[]={8000,44100,192000};
    for(unsigned variant=0;variant<2;++variant)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned i=0;i<3;++i)
        for(unsigned finite=0;finite<2;++finite)playback(variant,ntsc,rates[i],finite!=0);
    failures();public_host();puts("PASS: native MPT/MPD adapter/host: owned module/profile, exact PCM/seek/reset/EOF, allocation failures, limits and sticky unsupported bass");return 0;
}
