#include "maktabasauti/maktabasauti_mpt.h"
#include "../src/decoders/retro/atari8/atari8_mpt_player.h"
#include "mpt_sequence_fixture.h"
#include "atari8_codec_read_contract.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_mpt_desc,maktabasauti_mpt_plain_desc,maktabasauti_mpd_plain_desc;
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
    CHECK(info.channels==1&&info.sample_rate==rate&&info.total_frames==total&&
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
    CHECK(info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(c->read(state,actual,10000,&got)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&got>0&&strstr(c->last_error(state),"limit"));c->close(state);
    fixture(&h);h.options[6]=(maktabasauti_option_t){"mpt.seek_limit_seconds","0"};h.count=7;
    CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_OK);uint64_t position=999;
    CHECK(c->seek(state,1,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_E_OUT_OF_RANGE&&position==999);
    CHECK(c->reset(state)==MAKTABASAUTI_OK);c->close(state);CHECK(h.allocs==h.frees);
    fixture(&h);
    for(unsigned ch=0;ch<4;++ch){h.bytes[0x1d0+ch*8+6]=0xff;h.bytes[0x1d0+ch*8+7]=0;}
    CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(c->read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128);
    c->close(state);CHECK(h.allocs==h.frees);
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
    char tag[8];size_t needed;
    CHECK(maktabasauti_decoder_get_tag(decoder,"mpt.songs",tag,sizeof tag,&needed)==MAKTABASAUTI_OK && !strcmp(tag,"1"));
    int16_t first[512],again[512];size_t got;
    CHECK(maktabasauti_decoder_read(decoder,first,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==512);
    bool audible=false;for(unsigned i=0;i<512;++i)audible|=first[i]!=0;CHECK(audible);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,again,512,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==512&&!memcmp(first,again,sizeof first));
    uint64_t actual_frame;CHECK(maktabasauti_decoder_seek(decoder,311,MAKTABASAUTI_SEEK_EXACT,&actual_frame)==MAKTABASAUTI_OK&&actual_frame==311);
    CHECK(maktabasauti_decoder_read(decoder,again,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(first+311,again,128*sizeof *again));
    maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);
}
static void external_memory(void)
{
    const uint8_t low[]={0x13,0x45,0x79,0xab},high[]={0x12,0x34,0x56,0x78};
    unsigned cases=0;uint64_t frames=0;
    for(unsigned variant=0;variant<2;++variant)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<2;++rate){
        Host h;fixture(&h);h.options[1].value=variant?"mpd":"mpt";h.options[2].value=ntsc?"ntsc":"pal";
        h.options[3].value=rate?"48000":"8000";
        Atari8Mpt original,module;CHECK(atari8_mpt_parse(h.bytes,h.size,(Atari8MptVariant)variant,&original)==ATARI8_MPT_OK);
        uint8_t memory[48];memcpy(memory,original.instruments[0].data,sizeof memory);
        mpt_put16(h.bytes+8,original.instruments[0].address);
        uint16_t address=variant?0xffd0:0x90f1;mpt_put16(h.bytes+6,address);
        Atari8MptInstrumentMemory view={memory,sizeof memory,address};
        CHECK(atari8_mpt_parse_instruments(h.bytes,h.size,(Atari8MptVariant)variant,&view,&module)==ATARI8_MPT_OK);
        Atari8MptPlayerConfig config={0};config.module=&module;config.rate=rate?48000:8000;
        config.call_limit=30000;config.ntsc=ntsc!=0;config.dc_block=config.refresh=true;
        config.init_address=0xbcd;config.play_address=0x503;config.bass_low_address=0x9c6;config.bass_high_address=0xa05;
        config.bass=(Atari8MptBassTable){low,high,4};Atari8MptPlayer ref;
        CHECK(atari8_mpt_player_open(&ref,&config)==ATARI8_MPT_OK);
        size_t total=0,n;Atari8MptResult r;
        do{int16_t pcm[257][2];r=atari8_mpt_player_read(&ref,pcm,257,&n);CHECK(total+n<100000);
            for(size_t j=0;j<n;++j)expected[total+j]=pcm[j][0];
            total+=n;}while(r==ATARI8_MPT_OK);
        CHECK(r==ATARI8_MPT_EOF&&total>256);
        maktabasauti_mpt_resources_t resources={sizeof resources,memory,sizeof memory,address};maktabasauti_codec_t codec;
        CHECK(maktabasauti_mpt_codec_init(&codec,&resources)==MAKTABASAUTI_OK);
        maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state=NULL;
        CHECK(maktabasauti_mpt_desc.open(&maktabasauti_mpt_desc,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!h.attempts);
        for(unsigned fail=1;fail<=3;++fail){h.attempts=0;h.fail_on=fail;
            CHECK(codec.open(&codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&h.allocs==h.frees);}
        h.fail_on=0;h.attempts=0;
        maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_registry_add(registry,&codec)==MAKTABASAUTI_OK);
        maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
        params.registry=registry;params.codec="mpt-experimental";params.options=h.options;params.option_count=h.count;
        CHECK(maktabasauti_io_from_memory(h.bytes,h.size,NULL,&params.io)==MAKTABASAUTI_OK);
        maktabasauti_decoder_t *decoder=NULL;CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(decoder,actual,128,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(actual,expected,128*sizeof *actual));
        uint64_t position=999;CHECK(maktabasauti_decoder_seek(decoder,total-1,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==total-1);
        CHECK(maktabasauti_decoder_read(decoder,actual,2,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==1&&actual[0]==expected[total-1]);
        maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);
        CHECK(codec.open(&codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&h.attempts==3);
        memset(memory,0,sizeof memory);memset(&resources,0,sizeof resources);memset(h.bytes,0,sizeof h.bytes);
        size_t at=0;for(;;){maktabasauti_result_t result=codec.read(state,actual+at,257,&n);at+=n;
            if(result==MAKTABASAUTI_EOF){CHECK(!n);break;}CHECK(result==MAKTABASAUTI_OK&&n&&at+257<100000);}
        CHECK(at==total&&!memcmp(actual,expected,total*sizeof *actual));
        CHECK(codec.seek(state,37,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==37);
        CHECK(codec.read(state,actual,128,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(actual,expected+37,128*sizeof *actual));
        position=999;CHECK(codec.seek(state,total+1,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_E_OUT_OF_RANGE&&position==999);
        CHECK(codec.read(state,actual,1,&n)==MAKTABASAUTI_OK&&n==1&&actual[0]==expected[165]);
        CHECK(codec.seek(state,total,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==total);
        CHECK(codec.read(state,actual,1,&n)==MAKTABASAUTI_EOF&&!n);
        CHECK(codec.reset(state)==MAKTABASAUTI_OK&&codec.read(state,actual,128,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(actual,expected,128*sizeof *actual));
        codec.close(state);CHECK(h.allocs==h.frees);++cases;frames+=total;
    }
    uint8_t bytes[48]={0};maktabasauti_mpt_resources_t good={sizeof good,bytes,48,0x9000};
    const maktabasauti_mpt_resources_t bad[]={{0,bytes,48,0x9000},{sizeof good,NULL,48,0x9000},
        {sizeof good,bytes,0,0x9000},{sizeof good,bytes,48,0x1ff},{sizeof good,bytes,48,0xd200},
        {sizeof good,bytes,49,0xffd0},{sizeof good,bytes,48,0xcff0}};
    maktabasauti_codec_t out,before;memset(&out,0xa5,sizeof out);before=out;
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];++i)CHECK(maktabasauti_mpt_codec_init(&out,&bad[i])==MAKTABASAUTI_E_INVALID_ARGUMENT&&!memcmp(&out,&before,sizeof out));
    CHECK(maktabasauti_mpt_codec_init(NULL,&good)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    CHECK(maktabasauti_mpt_codec_init(&out,NULL)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!memcmp(&out,&before,sizeof out));
    Host h;fixture(&h);maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state=NULL;
    good.instrument_address=0x4000;CHECK(maktabasauti_mpt_codec_init(&out,&good)==MAKTABASAUTI_OK);
    CHECK(out.open(&out,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!h.attempts);
    good.instrument_address=0x500;
    CHECK(out.open(&out,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state&&h.allocs==h.frees);
    printf("PASS: public MPT instrument resources: %u configurations, %llu exact PCM frames; MPT/MPD, PAL/NTSC, two rates, custom registry, owned bytes/reset/seek/EOF, all 3 allocation failures, strict default and collision cleanup\n",cases,(unsigned long long)frames);
}
static void subsongs(void)
{
    Host h;fixture(&h);
    Atari8Mpt module;
    Atari8MptSongs songs;
    CHECK(atari8_mpt_parse(h.bytes,h.size,ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
    uint8_t *track=h.bytes+0x1d0;
    track[2]=254; /* Separate order 0 and order 2. */
    track[5]=12;
    CHECK(atari8_mpt_songs(&module,&songs)==ATARI8_MPT_OK && songs.count==2 &&
          songs.positions[0]==0 && songs.positions[1]==2);
    track[4]=255;track[5]=0; /* A second entry can join a previous song. */
    CHECK(atari8_mpt_songs(&module,&songs)==ATARI8_MPT_OK && songs.count==2 && songs.positions[1]==2);
    track[5]=2; /* Standalone jump cycle without a row. */
    CHECK(atari8_mpt_songs(&module,&songs)==ATARI8_MPT_OK && songs.count==1);
    track[4]=0;track[5]=12;
    track[8+4]=254; /* Another channel can end the order. */
    CHECK(atari8_mpt_songs(&module,&songs)==ATARI8_MPT_OK && songs.count==1);
    track[8+4]=1;
    Atari8MptSongs saved=songs;
    module.track_length[1]=2;
    CHECK(atari8_mpt_songs(&module,&songs)==ATARI8_MPT_UNSUPPORTED && !memcmp(&saved,&songs,sizeof songs));
    module.track_length[0]=258;
    CHECK(atari8_mpt_songs(&module,&songs)==ATARI8_MPT_UNSUPPORTED && !memcmp(&saved,&songs,sizeof songs));

    const maktabasauti_codec_t *codec=&maktabasauti_mpt_desc;
    maktabasauti_host_t host=host_for(&h);
    maktabasauti_stream_info_t info;void *state=NULL;
    /* The fixture has a zeroed frequency table. Distinguish the two
     * entries with absent patterns on all voices in the second song. */
    for(unsigned ch=0;ch<4;++ch)track[ch*8+4]=4;
    h.count=7;h.options[6]=(maktabasauti_option_t){"mpt.subsong","2"};
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE && !state && !h.attempts);
    h.options[6].value="-1";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state && !h.attempts);
    h.options[6].value="1";h.options[7]=(maktabasauti_option_t){"mpt.start_position","2"};h.count=8;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state && !h.attempts);
    h.count=7;
    for(unsigned variant=0;variant<2;++variant){
        h.options[1].value=variant?"mpd":"mpt";
        int16_t pcm[3][4096];size_t length[3];
        for(unsigned pass=0;pass<3;++pass){
            h.options[6]=(maktabasauti_option_t){pass==1?"mpt.start_position":"mpt.subsong",pass==0?"1":pass==1?"2":"0"};
            CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
            size_t needed=0;
            char text[8]="guard";
            CHECK(codec->get_tag(state,"mpt.songs",text,1,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL &&
                  needed==2 && !strcmp(text,"guard"));
            CHECK(codec->get_tag(state,"mpt.songs",text,sizeof text,NULL)==MAKTABASAUTI_OK && !strcmp(text,"2"));
            CHECK(codec->get_tag(state,"mpt.subsong",text,sizeof text,NULL)==MAKTABASAUTI_OK && !strcmp(text,pass==2?"0":"1"));
            CHECK(codec->get_tag(state,"mpt.start_position",text,sizeof text,NULL)==MAKTABASAUTI_OK && !strcmp(text,pass==2?"0":"2"));
            CHECK(codec->read(state,pcm[pass],4096,&length[pass])==MAKTABASAUTI_OK && length[pass]>64 && length[pass]<4096);
            int16_t tail[32];size_t n;uint64_t at;
            CHECK(codec->read(state,tail,1,&n)==MAKTABASAUTI_EOF && !n);
            CHECK(codec->seek(state,length[pass]-32,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK && at==length[pass]-32);
            CHECK(codec->read(state,tail,32,&n)==MAKTABASAUTI_OK && n==32 && !memcmp(tail,pcm[pass]+at,sizeof tail));
            CHECK(codec->reset(state)==MAKTABASAUTI_OK);
            CHECK(codec->read(state,tail,32,&n)==MAKTABASAUTI_OK && n==32 && !memcmp(tail,pcm[pass],sizeof tail));
            codec->close(state);CHECK(h.allocs==h.frees);
        }
        CHECK(length[0]==length[1] && !memcmp(pcm[0],pcm[1],length[0]*sizeof(int16_t)));
        CHECK(length[0]!=length[2] || memcmp(pcm[0],pcm[2],length[0]*sizeof(int16_t)));
    }
    puts("PASS: MPT/MPD subsong discovery, shared tails, stop and cycle guards, PCM, seek/reset/EOF");
}
static size_t read_all(const maktabasauti_codec_t *c,void *state,int16_t *out,size_t capacity)
{
    size_t total=0,n;maktabasauti_result_t r;
    while((r=c->read(state,out+total,capacity-total>777?777:capacity-total,&n))==MAKTABASAUTI_OK&&n)total+=n;
    CHECK(r==MAKTABASAUTI_EOF||(total==capacity&&r==MAKTABASAUTI_OK));return total;
}
/* Files opened by name alone: no options, a known length and a clean end. */
static void plain_files(void)
{
    const maktabasauti_codec_t *mpt=&maktabasauti_mpt_plain_desc,*mpd=&maktabasauti_mpd_plain_desc;
    Host h;fixture(&h);
    CHECK(mpt->probe(mpt,h.bytes,h.size,"a.b/song.mpt")==90&&mpd->probe(mpd,h.bytes,h.size,"song.mpt")==0);
    CHECK(mpd->probe(mpd,h.bytes,h.size,"SONG.MPD")==90&&mpt->probe(mpt,h.bytes,h.size,"SONG.MPD")==0);
    CHECK(mpt->probe(mpt,h.bytes,h.size,NULL)==90&&mpt->probe(mpt,h.bytes,h.size,"mpt")==90&&mpt->probe(mpt,h.bytes,h.size,"song.mptx")==90);
    CHECK(!mpt->probe(mpt,h.bytes,h.size,"song.md1")&&!mpt->probe(mpt,h.bytes,h.size,"song.md2")&&!mpd->probe(mpd,h.bytes,h.size,"song.md1"));
    CHECK(!mpt->probe(mpt,h.bytes,0x1d1,NULL)&&!mpt->probe(mpt,NULL,0,NULL));
    for(unsigned at=0;at<2;++at){fixture(&h);h.bytes[at?0x1c6:0x46]^=0x80;if(!at)h.bytes[0x47]^=0x80;CHECK(!mpt->probe(mpt,h.bytes,h.size,NULL));}

    /* Same sound as an explicit player with the original pitch of note 1. */
    for(unsigned variant=0;variant<2;++variant){
        const maktabasauti_codec_t *c=variant?mpd:mpt;
        fixture(&h);h.count=0;maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state;
        Atari8Mpt module;CHECK(atari8_mpt_parse(h.bytes,h.size,variant?ATARI8_MPT_MPD:ATARI8_MPT_MPT,&module)==ATARI8_MPT_OK);
        uint8_t low[256]={0},high[256]={0};low[1]=3570&255;high[1]=3570>>8;
        Atari8MptPlayerConfig config={0};config.module=&module;config.bass=(Atari8MptBassTable){low,high,256};
        config.call_limit=30000;config.rate=48000;config.dc_block=config.refresh=config.nonlinear=true;config.end_policy=ATARI8_MPT_END_TRACK0;
        config.init_address=0xbcd;config.play_address=0x503;config.bass_low_address=0x9c6;config.bass_high_address=0xa05;
        static Atari8MptPlayer ref;CHECK(atari8_mpt_player_open(&ref,&config)==ATARI8_MPT_OK);
        size_t total=0,n;Atari8MptResult r;
        do{int16_t pcm[257][2];r=atari8_mpt_player_read(&ref,pcm,257,&n);CHECK(total+n<=100000);
            for(size_t i=0;i<n;++i)expected[total+i]=pcm[i][0];
            total+=n;}while(r==ATARI8_MPT_OK);
        CHECK(c->open(c,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.sample_rate==48000&&info.total_frames==total);
        CHECK(!strcmp(info.codec_name,variant?"mpd":"mpt"));
        CHECK(read_all(c,state,actual,100000)==total&&!memcmp(actual,expected,total*sizeof *actual));
        bool heard=false;for(size_t i=0;i<total;++i)heard|=actual[i]!=0;
        CHECK(heard);c->close(state);CHECK(h.allocs==h.frees);
    }

    /* 0: jump back to entry 1; 1: jump past the track; 2: reserved pattern in a later voice; 3: the track just ends. */
    uint64_t pass[4];
    for(unsigned kind=0;kind<4;++kind){
        uint64_t length[4]={0};
        for(unsigned loops=1;loops<=3;++loops){
            fixture(&h);char text[2]={(char)('0'+loops),0};
            for(unsigned ch=0;ch<4;++ch){h.bytes[0x1d0+ch*8+6]=(uint8_t)ch;h.bytes[0x1d0+ch*8+7]=0;}
            if(kind==2)h.bytes[0x1d0+2*8+6]=0x83;
            else if(kind<2){h.bytes[0x1d0+6]=255;h.bytes[0x1d0+7]=kind?9:1;}
            mpt_put16(h.bytes+6+2*5,0x1000); /* an unused instrument that was never saved */
            h.options[0]=(maktabasauti_option_t){"mpt.loops",text};h.options[1]=(maktabasauti_option_t){"sample_rate","8000"};h.count=2;
            maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state;
            CHECK(mpt->open(mpt,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
            CHECK(info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH&&info.total_frames<100000);
            length[loops]=info.total_frames;CHECK(read_all(mpt,state,actual,100000)==length[loops]);
            uint64_t at;CHECK(mpt->seek(state,100,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==100);
            CHECK(read_all(mpt,state,expected,100000)==length[loops]-100&&!memcmp(expected,actual+100,(size_t)(length[loops]-100)*2));
            char tag[24];size_t need;CHECK(mpt->get_tag(state,"mpt.loop.calls",tag,sizeof tag,&need)==MAKTABASAUTI_OK);
            CHECK(!strcmp(tag,kind?"0":"4")); /* two patterns of one row, two calls each */
            mpt->close(state);
        }
        pass[kind]=length[1];
        if(kind){CHECK(length[1]&&length[1]==length[2]&&length[2]==length[3]);continue;}
        CHECK(length[2]>length[1]&&length[3]-length[2]<=length[2]-length[1]+1&&length[3]-length[2]+1>=length[2]-length[1]);
        h.options[0]=(maktabasauti_option_t){"loop","on"};maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state;
        CHECK(mpt->open(mpt,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
        CHECK(read_all(mpt,state,expected,50000)==50000&&!memcmp(expected,actual,(size_t)length[3]*2));mpt->close(state);
        h.options[2]=(maktabasauti_option_t){"mpt.loops","2"};h.count=3;
        CHECK(mpt->open(mpt,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT);
        h.options[0].value="off";h.options[2].value="0";
        CHECK(mpt->open(mpt,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    }
    /* Three patterns of two calls each, whatever ends them; the fourth adds two calls. */
    CHECK(pass[0]==pass[1]&&pass[1]==pass[2]&&pass[3]*3>=pass[0]*4-4&&pass[3]*3<=pass[0]*4+4);
}
int main(void)
{
    plain_files();
    subsongs();
    external_memory();
    const unsigned rates[]={8000,44100,192000};
    for(unsigned variant=0;variant<2;++variant)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned i=0;i<3;++i)
        for(unsigned finite=0;finite<2;++finite)playback(variant,ntsc,rates[i],finite!=0);
    failures();public_host();puts("PASS: native MPT/MPD adapter/host: plain files, owned module/profile, exact PCM/seek/reset/EOF, allocation failures, limits and sticky unsupported bass");return 0;
}
