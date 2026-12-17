#include "maktabasauti/maktabasauti_md1.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_stream.h"
#include "mpt_md1_fixture.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_resident.h"
#include "atari8_codec_read_contract.h"
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {
    uint8_t music[4096],bank[8224],cold[ATARI8_MPT_MD1_RESIDENT_SIZE],low[236];size_t ms,bs;
    maktabasauti_md1_resources_t resources;
    maktabasauti_option_t options[8];size_t count;
    unsigned attempts,fail,live;
} Fixture;
static void fixture(Fixture *f,bool finite)
{
    memset(f,0,sizeof *f);f->ms=mpt_md1_control_music(f->music,false);
    if(finite){const uint8_t row[]={0x7f,1,0xfe},*patterns[]={row,row,row,row};
        const size_t sizes[]={sizeof row,sizeof row,sizeof row,sizeof row};
        const uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},
            {2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
        f->ms=mpt_sequence_fixture(f->music,patterns,sizes,tracks,1,2);}
    f->bs=mpt_md1_fixture_bank(f->bank,2);mpt_md1_fixture_resident(f->cold,0x503);
    for(unsigned i=0;i<236;++i)f->low[i]=(uint8_t)(i*13u+1u);
    f->resources=(maktabasauti_md1_resources_t){sizeof f->resources,f->cold,sizeof f->cold,f->bank,f->bs,f->low,sizeof f->low,0x503,0x200,37,17,8};
    const maktabasauti_option_t options[]={{"mpt.clock","pal"},{"sample_rate","48000"},{"mpt.call_limit","64"},{"mpt.end",finite?"track0":"strict"}};
    memcpy(f->options,options,sizeof options);f->count=4;
}
static void *MAKTABASAUTI_CALL allocate(void *context,size_t size)
{Fixture *f=context;if(++f->attempts==f->fail)return NULL;void *p=malloc(size);if(p)++f->live;return p;}
static void MAKTABASAUTI_CALL release(void *context,void *pointer)
{Fixture *f=context;CHECK(pointer&&f->live);--f->live;free(pointer);}
static maktabasauti_result_t MAKTABASAUTI_CALL map(void *context,maktabasauti_reader_t *reader,const uint8_t **data,size_t *size)
{Fixture *f=context;(void)reader;*data=f->music;*size=f->ms;return MAKTABASAUTI_OK;}
static const char *MAKTABASAUTI_CALL option(void *context,const char *key)
{Fixture *f=context;for(size_t i=0;i<f->count;++i)if(!strcmp(key,f->options[i].key))return f->options[i].value;return NULL;}
static maktabasauti_host_t host(Fixture *f)
{maktabasauti_host_t h={0};h.struct_size=sizeof h;h.user=f;h.alloc=allocate;h.free=release;h.map=map;h.option=option;return h;}
static int16_t expected[80000],actual[80000];
static void playback(unsigned ntsc,unsigned rate,bool finite,unsigned format,bool select_song)
{
    Fixture f;fixture(&f,finite);f.resources.bank_format=format;f.options[0].value=ntsc?"ntsc":"pal";char rate_text[16];snprintf(rate_text,sizeof rate_text,"%u",rate);f.options[1].value=rate_text;
    if(finite)f.options[f.count++]=(maktabasauti_option_t){"mpt.startup","legacy"};
    if(select_song){
        CHECK(finite);
        f.resources.scanlines=131;
        /* Stop after order zero, then expose a second entry at order two. */
        f.music[0x1d2]=254;
        f.options[f.count++]=(maktabasauti_option_t){"mpt.subsong","1"};
    }
    Atari8Mpt m;Atari8MptBank b;CHECK(atari8_mpt_parse(f.music,f.ms,ATARI8_MPT_MD1,&m)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(f.bank,f.bs,format==8?ATARI8_MPT_D8:ATARI8_MPT_D15,&b)==ATARI8_MPT_OK);
    Atari8MptMd1StreamConfig c={0};c.resident=f.cold;c.resident_size=sizeof f.cold;c.initial_low_ram=f.low;c.call_limit=64;c.first_play_delay=17;
    c.rate=rate;c.scanlines=37;c.play_address=0x503;c.wrapper_address=0x200;c.end_policy=finite?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;
    c.init_address=0xbcd;c.bass=(Atari8MptBassTable){f.cold+0x4c6,f.cold+0x505,256};
    c.bass_low_address=0x9c6;c.bass_high_address=0xa05;
    c.start_position=select_song?2u:0u;
    if(select_song)c.scanlines=131;
    c.ntsc=ntsc!=0;c.dc_block=c.nonlinear=c.refresh=true;
    Atari8MptMd1Stream *reference=NULL;CHECK(atari8_mpt_md1_stream_open(&reference,&m,&b,&c,NULL)==ATARI8_MPT_OK);
    size_t total=0,n;
    for(;;){int16_t pcm[257][2];Atari8MptResult r=atari8_mpt_md1_stream_read(reference,pcm,257,&n);CHECK(total+n<80000);
        for(size_t i=0;i<n;++i)expected[total+i]=pcm[i][0];
        total+=n;if(r!=ATARI8_MPT_OK){CHECK(r==ATARI8_MPT_EOF);break;}}
    atari8_mpt_md1_stream_close(reference);CHECK(total>111);
    maktabasauti_codec_t codec;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_OK);
    maktabasauti_host_t h=host(&f);maktabasauti_stream_info_t info;void *state=NULL;
    CHECK(codec.probe(&codec,f.music,f.ms,"song.md1")==0&&codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.channels==1&&info.sample_rate==rate&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH&&!strcmp(info.codec_name,"md1-experimental"));
    atari8_codec_bad_reads(&codec,state);
    /* Open owns all inputs; reset/seek must survive destroying user_data too. */
    memset(f.music,0,sizeof f.music);memset(f.bank,0,sizeof f.bank);memset(f.cold,0,sizeof f.cold);memset(f.low,0,sizeof f.low);memset(&f.resources,0,sizeof f.resources);
    if(finite){
        unsigned attempts=f.attempts;
        const char *keys[]={"mpt.songs","mpt.subsong","mpt.start_position"};
        const char *values[]={select_song?"2":"1",select_song?"1":"0",select_song?"2":"0"};
        for(unsigned k=0;k<3;++k){
            char text[8]="guard";size_t needed=999;
            CHECK(codec.get_tag(state,keys[k],NULL,0,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL&&needed==2);
            CHECK(codec.get_tag(state,keys[k],text,1,NULL)==MAKTABASAUTI_E_BUFFER_TOO_SMALL&&!strcmp(text,"guard"));
            CHECK(codec.get_tag(state,keys[k],text,2,NULL)==MAKTABASAUTI_OK&&!strcmp(text,values[k]));
        }
        char guard[8]="guard";size_t needed=999;
        CHECK(codec.get_tag(state,"unknown",guard,sizeof guard,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE&&needed==999&&!strcmp(guard,"guard"));
        CHECK(codec.get_tag(state,NULL,guard,sizeof guard,&needed)==MAKTABASAUTI_E_INVALID_ARGUMENT&&needed==999);
        CHECK(f.attempts==attempts);
    }
    size_t position=0;
    for(;;){maktabasauti_result_t r=codec.read(state,actual+position,37,&n);position+=n;if(r==MAKTABASAUTI_EOF){CHECK(!n);break;}CHECK(r==MAKTABASAUTI_OK&&n);}
    CHECK(position==total&&!memcmp(expected,actual,total*sizeof *actual));
    uint64_t at=999;CHECK(codec.seek(state,37,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==37);
    CHECK(codec.read(state,actual,37,&n)==MAKTABASAUTI_OK&&n==37&&!memcmp(actual,expected+37,n*sizeof *actual));
    at=999;CHECK(codec.seek(state,total+1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==999);
    CHECK(codec.read(state,actual,37,&n)==MAKTABASAUTI_OK&&n==37&&!memcmp(actual,expected+74,n*sizeof *actual));
    CHECK(codec.seek(state,total,MAKTABASAUTI_SEEK_APPROX,&at)==MAKTABASAUTI_OK&&codec.read(state,actual,1,&n)==MAKTABASAUTI_EOF&&!n);
    CHECK(codec.reset(state)==MAKTABASAUTI_OK&&codec.read(state,actual,37,&n)==MAKTABASAUTI_OK&&n==37&&!memcmp(actual,expected,n*sizeof *actual));
    codec.close(state);CHECK(!f.live);
}
static void failures(void)
{
    Fixture f;fixture(&f,false);maktabasauti_codec_t codec,saved;memset(&codec,0xa5,sizeof codec);saved=codec;
    CHECK(maktabasauti_md1_codec_init(&codec,NULL)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!memcmp(&saved,&codec,sizeof codec));
    f.resources.struct_size=4;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    fixture(&f,false);f.resources.struct_size=offsetof(maktabasauti_md1_resources_t,bank_format);
    CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!memcmp(&saved,&codec,sizeof codec));
    const unsigned formats[]={0,1,7,9,14,16,UINT32_MAX};
    for(unsigned i=0;i<sizeof formats/sizeof formats[0];++i){fixture(&f,false);f.resources.bank_format=formats[i];
        CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!memcmp(&saved,&codec,sizeof codec));}
    fixture(&f,false);f.resources.resident_size--;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    fixture(&f,false);f.resources.low_ram_size=0;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    fixture(&f,false);f.resources.wrapper_address=0x500;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    fixture(&f,false);f.resources.scanlines=0;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    fixture(&f,false);CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_OK);maktabasauti_host_t h=host(&f);maktabasauti_stream_info_t info;void *state=NULL;
    for(unsigned fail=1;fail<=5;++fail){f.attempts=f.live=0;f.fail=fail;CHECK(codec.open(&codec,&h,NULL,&info,&state)==(fail<=4?MAKTABASAUTI_E_NO_MEMORY:MAKTABASAUTI_OK));if(state)codec.close(state);CHECK(!f.live);}
    f.fail=0;f.cold[0]=0;CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state&&!f.live);f.cold[0]=0x4c;
    f.bank[16]=f.bank[0];CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!f.live);fixture(&f,false);
    f.options[4]=(maktabasauti_option_t){"loop","on"};f.count=5;CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state);
    f.options[4]=(maktabasauti_option_t){"mpt.subsong","-1"};CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);
    f.options[4].value="127";CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_OUT_OF_RANGE&&!state&&!f.live);
    f.options[4].value="0";f.options[5]=(maktabasauti_option_t){"mpt.start_position","0"};f.count=6;
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);f.count=5;
    f.options[4]=(maktabasauti_option_t){"mpt.start_position","128"};CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);
    f.options[4]=(maktabasauti_option_t){"mpt.seek_limit_seconds","0"};CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
    uint64_t at=99;CHECK(codec.seek(state,1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==99);codec.close(state);
    const char *invalid[][2]={{"mpt.clock","auto"},{"sample_rate","7999"},{"sample_rate","192001"},
        {"mpt.call_limit","0"},{"mpt.call_limit","1000001"},{"mpt.end","loop"},{"loop","bogus"},
        {"mpt.start_position","-1"},{"mpt.seek_limit_seconds","4294967296"}};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i){
        fixture(&f,false);size_t index=0;
        while(index<f.count&&strcmp(f.options[index].key,invalid[i][0]))++index;
        f.options[index]=(maktabasauti_option_t){invalid[i][0],invalid[i][1]};if(index==f.count)++f.count;
        CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);}
    fixture(&f,false);f.count=0;CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);
    f.count=4;f.options[2].value="1";CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
    size_t n;CHECK(codec.read(state,actual,80000,&n)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&n&&strstr(codec.last_error(state),"limit"));
    CHECK(codec.read(state,actual,1,&n)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!n);
    CHECK(codec.reset(state)==MAKTABASAUTI_OK&&!codec.last_error(state));codec.close(state);CHECK(!f.live);
}
static void public_host(void)
{
    Fixture f;fixture(&f,false);maktabasauti_codec_t codec;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_OK);
    maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,&codec)==MAKTABASAUTI_OK);
    maktabasauti_open_params_t p={0};p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;p.registry=registry;p.codec="md1-experimental";p.options=f.options;p.option_count=f.count;
    CHECK(maktabasauti_io_from_memory(f.music,f.ms,NULL,&p.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL,*other=NULL;CHECK(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);
    char tag[8];size_t needed;
    CHECK(maktabasauti_decoder_get_tag(d,"mpt.start_position",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"0"));
    CHECK(maktabasauti_decoder_get_tag(d,"mpt.subsong",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"0"));
    CHECK(maktabasauti_decoder_get_tag(d,"mpt.songs",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"2"));
    CHECK(maktabasauti_io_from_memory(f.music,f.ms,NULL,&p.io)==MAKTABASAUTI_OK&&maktabasauti_decoder_open(&p,&other)==MAKTABASAUTI_OK);
    memset(f.bank,0,sizeof f.bank);memset(f.cold,0,sizeof f.cold);memset(f.low,0,sizeof f.low);memset(&f.resources,0,sizeof f.resources);
    int16_t first[512],again[512];size_t n;CHECK(maktabasauti_decoder_read(d,first,512,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==512);
    CHECK(maktabasauti_decoder_read(other,again,512,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==512&&!memcmp(first,again,sizeof first));
    CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK&&maktabasauti_decoder_read(d,again,512,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&!memcmp(first,again,sizeof first));
    uint64_t at=99;CHECK(maktabasauti_decoder_seek(d,311,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==311);
    CHECK(maktabasauti_decoder_read(d,again,128,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==128&&!memcmp(first+311,again,n*sizeof *again));
    maktabasauti_decoder_close(d);maktabasauti_decoder_close(other);
    fixture(&f,false);
    maktabasauti_allocator_t allocator={0};allocator.struct_size=sizeof allocator;allocator.user=&f;allocator.alloc=allocate;allocator.free=release;p.allocator=&allocator;
    bool succeeded=false;
    for(unsigned fail=1;fail<64;++fail){f.attempts=f.live=0;f.fail=fail;
        CHECK(maktabasauti_io_from_memory(f.music,f.ms,NULL,&p.io)==MAKTABASAUTI_OK);
        maktabasauti_result_t r=maktabasauti_decoder_open(&p,&d);
        if(r==MAKTABASAUTI_OK){maktabasauti_decoder_close(d);CHECK(!f.live);if(f.attempts<fail){succeeded=true;break;}continue;}
        CHECK(r==MAKTABASAUTI_E_NO_MEMORY&&!d);p.io.close(p.io.user);CHECK(!f.live);
    }
    CHECK(succeeded);maktabasauti_registry_destroy(registry);
}
static void startup_guards(void)
{
    Fixture f;fixture(&f,false);maktabasauti_codec_t codec;maktabasauti_stream_info_t info;void *state=NULL;
    maktabasauti_host_t h=host(&f);
    f.options[f.count++]=(maktabasauti_option_t){"mpt.startup","unknown"};
    CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_OK);
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);
    f.options[f.count-1].value="framed";
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);
    f.resources.wrapper_address=0xd200;
    CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_E_INVALID_ARGUMENT);
    f.resources.first_play_delay=0;
    CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_OK);
    f.options[f.count-1].value="legacy";
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);
    --f.count;
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!f.live);
    ++f.count;f.options[f.count-1].value="framed";
    for(unsigned fail=1;fail<=4;++fail){f.attempts=0;f.fail=fail;
        CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&!f.live);}
    f.attempts=f.fail=0;
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&f.live==4);
    codec.close(state);CHECK(!f.live);
    puts("PASS: public MD1 startup selection: explicit framed resources, default/legacy compatibility, invalid profile refusal and four allocation failures");
}
static void tag_guards(void)
{
    Fixture f;fixture(&f,true);
    f.options[f.count++]=(maktabasauti_option_t){"mpt.start_position","1"};
    maktabasauti_codec_t codec;CHECK(maktabasauti_md1_codec_init(&codec,&f.resources)==MAKTABASAUTI_OK);
    maktabasauti_host_t h=host(&f);maktabasauti_stream_info_t info;void *state=NULL;
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
    char text[8]="guard";size_t needed=999;
    CHECK(codec.get_tag(state,"mpt.subsong",text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE&&needed==999&&!strcmp(text,"guard"));
    CHECK(codec.get_tag(state,"mpt.start_position",text,sizeof text,NULL)==MAKTABASAUTI_OK&&!strcmp(text,"1"));
    codec.close(state);CHECK(!f.live);
    f.music[0x1cf]=0; /* Legacy raw tempo wraps; structural map is unavailable. */
    CHECK(codec.open(&codec,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
    needed=999;strcpy(text,"guard");
    CHECK(codec.get_tag(state,"mpt.songs",text,sizeof text,&needed)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&needed==999&&!strcmp(text,"guard"));
    CHECK(codec.get_tag(state,"mpt.start_position",text,sizeof text,NULL)==MAKTABASAUTI_OK&&!strcmp(text,"1"));
    codec.close(state);CHECK(!f.live);
}
int main(void)
{
    const unsigned rates[]={8000,44100,192000};
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)for(unsigned finite=0;finite<2;++finite)for(unsigned format=0;format<2;++format)playback(ntsc,rates[rate],finite!=0,format?15:8,false);
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)for(unsigned format=0;format<2;++format)playback(ntsc,rates[rate],true,format?15:8,true);
    tag_guards();failures();startup_guards();public_host();puts("PASS: public MD1 adapter/registry: PCM, owned D8/D15/resident/low RAM, STOP/TRACK0, reset/seek/failed seek/EOF, all four allocation failures, limits and independent decoders");return 0;
}
