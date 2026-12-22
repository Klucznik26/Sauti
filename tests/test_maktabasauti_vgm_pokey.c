#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/retro/atari8/atari8_vgm.h"
#include "atari8_codec_read_contract.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vgm_reserved_fixture.h"
#include "vgm_extra_fixture.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_vgm_pokey_desc;
typedef struct {
    uint8_t data[512]; size_t size; const uint8_t *input;
    unsigned attempts,fail_on,allocs,frees;
    const char *rate,*loop,*loops,*seek;
} Host;
static void put32(uint8_t *p,uint32_t v)
{ for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(v>>(i*8)); }
static void fixture(Host *h)
{
    memset(h,0,sizeof *h); memcpy(h->data,"Vgm ",4);
    const uint8_t body[]={0xbb,0,71,0xbb,1,0xaf,0x63,0x66};
    h->size=256+sizeof body; put32(h->data+4,(uint32_t)h->size-4);
    put32(h->data+8,0x161); put32(h->data+0x34,256-0x34);
    put32(h->data+0xb0,1789772); memcpy(h->data+256,body,sizeof body);
}
static void *MAKTABASAUTI_CALL alloc_host(void *u,size_t n)
{ Host *h=u; if (++h->attempts==h->fail_on) return NULL; void *p=malloc(n); if (p) ++h->allocs; return p; }
static void MAKTABASAUTI_CALL free_host(void *u,void *p)
{ Host *h=u; CHECK(p); ++h->frees; free(p); }
static maktabasauti_result_t MAKTABASAUTI_CALL map_host(void *u,maktabasauti_reader_t *r,const uint8_t **data,size_t *size)
{ Host *h=u; (void)r; *data=h->input?h->input:h->data; *size=h->size; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL option_host(void *u,const char *key)
{ Host *h=u; if (!strcmp(key,"vgm.seek_limit_seconds")) return h->seek; if (!strcmp(key,"vgm.sample_rate")) return h->rate; if (!strcmp(key,"loop")) return h->loop; if (!strcmp(key,"vgm.loops")) return h->loops; return NULL; }
static maktabasauti_host_t host_for(Host *h)
{
    maktabasauti_host_t host={0}; host.struct_size=sizeof host; host.user=h;
    host.alloc=alloc_host; host.free=free_host; host.map=map_host; host.option=option_host; return host;
}
static void gd3_fixture(Host *h)
{
    fixture(h); size_t tag=h->size; memcpy(h->data+tag,"Gd3 ",4);
    put32(h->data+tag+4,0x100); size_t pos=tag+12;
    /* Empty English title, Japanese title + supplementary-plane character. */
    const uint16_t text[][8]={{0},{0x65e5,0xd83c,0xdfb5,0},{'G','a','m','e',0},{0},
        {'A','t','a','r','i',0},{0},{'A','u','t','h','o','r',0},{0},
        {'1','9','8','7',0},{'R','i','p',0},{'N','o','t','e',0}};
    for (unsigned i=0;i<11;++i) for (unsigned j=0;j<8;++j) {
        uint16_t c=text[i][j]; h->data[pos++]=(uint8_t)c; h->data[pos++]=(uint8_t)(c>>8);
        if (!c) break;
    }
    h->size=pos; put32(h->data+4,(uint32_t)pos-4);
    put32(h->data+0x14,(uint32_t)tag-0x14); put32(h->data+tag+8,(uint32_t)(pos-tag-12));
}
static void gd3_tags(void)
{
    Host h; gd3_fixture(&h); maktabasauti_host_t host=host_for(&h);
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    maktabasauti_stream_info_t info; void *state=NULL; size_t needed=0,got;
    char text[64]; int16_t pcm[16];
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    memset(h.data,0,sizeof h.data); /* Tags use the owned source, like playback. */
    strcpy(text,"guard");
    CHECK(codec->get_tag(state,"title",text,4,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==8 && !strcmp(text,"guard"));
    CHECK(codec->get_tag(state,"title",NULL,0,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==8);
    CHECK(codec->get_tag(state,"TITLE",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"\xe6\x97\xa5\xf0\x9f\x8e\xb5"));
    CHECK(codec->get_tag(state,"vgm.gd3.title.en",text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(codec->get_tag(state,"album",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"Game"));
    CHECK(codec->get_tag(state,"artist",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"Author"));
    CHECK(codec->get_tag(state,"vgm.gd3.creator",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"Rip"));
    CHECK(codec->get_tag(state,"comment",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"Note"));
    CHECK(codec->get_tag(state,"unknown",text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(codec->read(state,pcm,16,&got)==MAKTABASAUTI_OK && got==16);
    codec->close(state); state=NULL; CHECK(h.allocs==h.frees);
    for (unsigned i=0;i<5;++i) {
        gd3_fixture(&h); size_t tag=264;
        if (i==0) put32(h.data+0x14,0xffffffffu);
        if (i==1) h.data[tag]='x';
        if (i==2) put32(h.data+tag+4,0x200);
        if (i==3) put32(h.data+tag+8,3);
        if (i==4) { h.data[tag+14]=0; h.data[tag+15]=0xdc; } /* Unpaired low surrogate. */
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(codec->get_tag(state,"title",text,sizeof text,&needed)==
              (i==2 ? MAKTABASAUTI_E_UNSUPPORTED_FEATURE : MAKTABASAUTI_E_CORRUPT_DATA));
        CHECK(codec->read(state,pcm,16,&got)==MAKTABASAUTI_OK && got==16);
        codec->close(state); state=NULL; CHECK(h.allocs==h.frees);
    }
}
static void direct(void)
{
    Host h; fixture(&h); maktabasauti_host_t host=host_for(&h);
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    CHECK(codec->probe(codec,h.data,h.size,"song.vgm")==95);
    CHECK(codec->probe(codec,h.data,40,"song.vgm")==0);
    uint8_t gzip[]={0x1f,0x8b}; CHECK(codec->probe(codec,gzip,sizeof gzip,"song.vgz")==0);
    Atari8Vgm oracle={0}; CHECK(atari8_vgm_open(&oracle,h.data,h.size,48000)==ATARI8_VGM_OK);
    int16_t expected[960],actual[2000],sample[2];
    for (unsigned i=0;i<960;++i) { CHECK(atari8_vgm_next(&oracle,sample)==ATARI8_VGM_OK); expected[i]=sample[0]; }
    maktabasauti_stream_info_t info; void *state=NULL; size_t got=99;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK && state);
    char tag_text[8]; size_t needed=0;
    CHECK(codec->get_tag(state,"title",tag_text,sizeof tag_text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    atari8_codec_bad_reads(codec,state);
    CHECK(info.total_frames==960 && info.channels==1 && info.sample_rate==48000);
    CHECK(!strcmp(info.codec_name,"vgm-pokey-experimental"));
    memset(h.data,0,sizeof h.data);
    CHECK(codec->read(state,NULL,0,&got)==MAKTABASAUTI_OK && !got);
    CHECK(codec->read(state,actual,2000,&got)==MAKTABASAUTI_OK && got==960);
    CHECK(!memcmp(expected,actual,sizeof expected));
    CHECK(codec->read(state,actual,2000,&got)==MAKTABASAUTI_EOF && !got);
    uint64_t position=999;
    CHECK(codec->seek(state,17,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==17);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(actual,expected+17,128*sizeof *actual));
    position=999;
    CHECK(codec->seek(state,961,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_E_OUT_OF_RANGE && position==999);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected+145,128*sizeof *actual));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,128*sizeof *actual));
    CHECK(!codec->last_error(state)); codec->close(state); CHECK(h.allocs==h.frees);
    for (unsigned fail=1;fail<=3;++fail) {
        fixture(&h); h.fail_on=fail;
        maktabasauti_result_t r=codec->open(codec,&host,NULL,&info,&state);
        if (fail<=2) CHECK(r==MAKTABASAUTI_E_NO_MEMORY && !state);
        else { CHECK(r==MAKTABASAUTI_OK); codec->close(state); }
        CHECK(h.allocs==h.frees);
    }
    fixture(&h); h.rate="7999";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    h.rate=NULL; h.loop="on";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    h.loop="invalid";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    h.loop="off"; h.data[256]=0x67;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state);
    CHECK(h.allocs==h.frees);
}
static void public_host(void)
{
    Host h; gd3_fixture(&h); maktabasauti_registry_t *registry=NULL;
    put32(h.data+0x1c,259-0x1c); put32(h.data+0x20,882);
#ifndef VGM_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_vgm_pokey_desc)==MAKTABASAUTI_OK);
#else
    unsigned matches=0;
    for (size_t i=0;i<maktabasauti_registry_codec_count(maktabasauti_default_registry());++i) {
        maktabasauti_codec_info_t info={0}; info.struct_size=sizeof info;
        CHECK(maktabasauti_registry_codec_info(maktabasauti_default_registry(),i,&info)==MAKTABASAUTI_OK);
        if (!strcmp(info.name,"vgm-pokey-experimental")) ++matches;
    }
    CHECK(matches==1);
#endif
    maktabasauti_open_params_t params={0}; maktabasauti_decoder_t *decoder=NULL;
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.name_hint="song.vgm";
    maktabasauti_option_t options[]={{"vgm.loops","1"},{"vgm.seek_limit_seconds","0"}}; params.options=options; params.option_count=2;
    CHECK(maktabasauti_io_from_memory(h.data,h.size,NULL,&params.io)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK && decoder);
    maktabasauti_stream_info_t info={0}; info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.total_frames==1920);
    char title[32]; size_t needed;
    CHECK(maktabasauti_decoder_get_tag(decoder,"vgm.loop.length_ticks",title,sizeof title,&needed)==MAKTABASAUTI_OK && !strcmp(title,"882"));
    CHECK(maktabasauti_decoder_get_tag(decoder,"title",title,sizeof title,&needed)==MAKTABASAUTI_OK &&
          !strcmp(title,"\xe6\x97\xa5\xf0\x9f\x8e\xb5"));
    int16_t pcm[128]; size_t got;
    CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    int16_t first[128]; memcpy(first,pcm,sizeof first); uint64_t actual=77,position;
    CHECK(maktabasauti_decoder_seek(decoder,1,MAKTABASAUTI_SEEK_APPROX,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK && position==128);
    CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(pcm,first,sizeof first));
    maktabasauti_decoder_close(decoder); decoder=NULL;
    maktabasauti_option_t repeat_options[]={{"loop","on"}};
    params.options=repeat_options; params.option_count=1;
    CHECK(maktabasauti_io_from_memory(h.data,h.size,NULL,&params.io)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK && decoder);
    info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK &&
          info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    for (unsigned i=0;i<24;++i)
        CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_decoder_seek(decoder,1060,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==1060);
    CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(pcm,first,sizeof first));
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry);
}
static void timeline_tags(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    const char *keys[]={"VGM.TOTAL_TICKS","vgm.loop.start_ticks","vgm.loop.length_ticks",
                        "vgm.loop.base","vgm.loop.modifier"};
    const char *bases[]={"0","127","-128","-1"};
    const char *mods[]={"16","1","32","255"};
    const uint8_t base[]={0,127,128,255},mod[]={0,1,32,255};
    for (unsigned i=0;i<4;++i) for (unsigned mode=0;mode<4;++mode) {
        Host h; fixture(&h);
        h.data[262]=0x62; h.data[263]=0x63; h.data[264]=0x66;
        h.size=265; put32(h.data+4,261);
        if (mode) put32(h.data+0x1c,263-0x1c);
        h.data[0x7e]=base[i]; h.data[0x7f]=mod[i];
        h.loops=mode==3?"infinite":mode==2?"2":NULL;
        put32(h.data+0x14,1); /* Invalid GD3 must not hide the timeline. */
        maktabasauti_host_t host=host_for(&h);
        maktabasauti_stream_info_t info; void *state=NULL;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==(mode==3?MAKTABASAUTI_UNKNOWN_LENGTH:mode==2?3680u:1760u));
        memset(h.data,0,h.size);
        unsigned attempts=h.attempts;
        const char *values[]={"1617","735","882",bases[i],mods[i]};
        for (unsigned k=0;k<5;++k) {
            char text[16]="guard";size_t needed=999;
            maktabasauti_result_t result=codec->get_tag(state,keys[k],NULL,0,&needed);
            if (!mode && k) { CHECK(result==MAKTABASAUTI_E_OUT_OF_RANGE && needed==999); continue; }
            CHECK(result==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==strlen(values[k])+1);
            CHECK(codec->get_tag(state,keys[k],text,needed-1,NULL)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && !strcmp(text,"guard"));
            CHECK(codec->get_tag(state,keys[k],text,needed,NULL)==MAKTABASAUTI_OK && !strcmp(text,values[k]));
        }
        CHECK(h.attempts==attempts);
        codec->close(state); CHECK(h.allocs==h.frees);
    }
    puts("PASS: VGM first-pass timeline and loop tags, 16 header/repeat configurations");
}

static void loop_options(void)
{
    Host h; fixture(&h); maktabasauti_host_t host=host_for(&h);
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    maktabasauti_stream_info_t info; void *state=NULL;
    h.loops="-1";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    h.loops="1000001";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    h.loops="1";
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    put32(h.data+0x1c,259-0x1c); put32(h.data+0x20,882);
    h.loops="200000"; /* Expanded waits exceed one hour. */
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE && !state);
    h.loops="2";
    Atari8Vgm oracle={0}; CHECK(atari8_vgm_open(&oracle,h.data,h.size,48000)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_set_loops(&oracle,2)==ATARI8_VGM_OK);
    int16_t expected[2880],actual[3000],frame[2];
    for (unsigned i=0;i<2880;++i) {
        CHECK(atari8_vgm_next(&oracle,frame)==ATARI8_VGM_OK); expected[i]=frame[0];
    }
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==2880);
    size_t got;
    CHECK(codec->read(state,actual,3000,&got)==MAKTABASAUTI_OK && got==2880);
    CHECK(!memcmp(actual,expected,sizeof expected));
    CHECK(codec->read(state,actual,1,&got)==MAKTABASAUTI_EOF && !got);
    uint64_t position;
    CHECK(codec->seek(state,1060,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==1060);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && got==128);
    CHECK(!memcmp(actual,expected+1060,128*sizeof *actual));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,128*sizeof *actual));
    codec->close(state); CHECK(h.allocs==h.frees);

    /* loop=on exposes unknown length and keeps replaying the native loop. */
    h.loops=NULL; h.loop="on"; state=NULL;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
          info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    CHECK(codec->read(state,actual,3000,&got)==MAKTABASAUTI_OK && got==3000);
    CHECK(!memcmp(actual,expected,sizeof expected));
    CHECK(codec->seek(state,1060,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && got==128 &&
          !memcmp(actual,expected+1060,128*sizeof *actual));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,128*sizeof *actual));
    codec->close(state); CHECK(h.allocs==h.frees);
    h.loop="off"; h.loops="infinite"; state=NULL;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK &&
          info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
    codec->close(state); CHECK(h.allocs==h.frees);
    h.loop="on"; h.loops="0"; state=NULL; /* explicit format option wins */
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.total_frames==960);
    codec->close(state); CHECK(h.allocs==h.frees);
}
static void seek_limit_option(void)
{
    Host h; fixture(&h); h.rate="8000"; h.seek="0";
    maktabasauti_host_t host=host_for(&h); maktabasauti_stream_info_t info; void *state=NULL;
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    int16_t expected[64],pcm[32]; size_t got; uint64_t actual=77;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,expected,64,&got)==MAKTABASAUTI_OK && got==64);
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,pcm,32,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(pcm,expected,sizeof pcm));
    CHECK(codec->seek(state,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE && actual==77);
    CHECK(codec->read(state,pcm,32,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(pcm,expected+32,sizeof pcm));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK); codec->close(state); state=NULL;
    const char *values[]={"4294967295","","-1","4294967296"};
    for (unsigned j=0;j<4;++j) {
        h.seek=values[j]; maktabasauti_result_t r=codec->open(codec,&host,NULL,&info,&state);
        if (!j) { CHECK(r==MAKTABASAUTI_OK); codec->close(state); state=NULL; }
        else CHECK(r==MAKTABASAUTI_E_INVALID_ARGUMENT && !state);
    }
    CHECK(h.allocs==h.frees);
    Atari8Vgm player={0}; CHECK(atari8_vgm_open(&player,h.data,h.size,8000)==ATARI8_VGM_OK);
    atari8_vgm_set_seek_limit(&player,17); CHECK(atari8_vgm_seek(&player,17)==ATARI8_VGM_OK);
    Atari8Vgm saved=player;
    CHECK(atari8_vgm_seek(&player,18)==ATARI8_VGM_LIMIT && !memcmp(&player,&saved,sizeof player));
    CHECK(atari8_vgm_seek(&player,0)==ATARI8_VGM_OK && player.seek_limit==17);
}
static void dual_fixture(Host *h,bool right_only)
{
    fixture(h); size_t n=256;
    const uint8_t left[]={0xbb,0,71,0xbb,1,0xaf},right[]={0xbb,0x80,95,0xbb,0x81,0xa9};
    if (!right_only) { memcpy(h->data+n,left,sizeof left); n+=sizeof left; }
    memcpy(h->data+n,right,sizeof right); n+=sizeof right;
    h->data[n++]=0x63; h->data[n++]=0x66; h->size=n;
    put32(h->data+4,(uint32_t)n-4); put32(h->data+0xb0,0x40000000u|1789772u);
    put32(h->data+0x1c,256-0x1c); h->rate="8000"; h->loops="2";
}
static void dual_adapter(bool right_only)
{
    Host h; dual_fixture(&h,right_only); maktabasauti_host_t host=host_for(&h);
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    Atari8Vgm oracle={0}; CHECK(atari8_vgm_open(&oracle,h.data,h.size,8000)==ATARI8_VGM_OK);
    CHECK(atari8_vgm_set_loops(&oracle,2)==ATARI8_VGM_OK && oracle.length==480);
    int16_t expected[960],actual[1024],sample[2];
    for (unsigned j=0;j<480;++j) { CHECK(atari8_vgm_next(&oracle,sample)==ATARI8_VGM_OK); memcpy(expected+2*j,sample,sizeof sample); if (right_only) CHECK(sample[0]==0); }
    maktabasauti_stream_info_t info; void *state=NULL; size_t got=99;
    CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK && info.channels==2 && info.channel_mask==MAKTABASAUTI_LAYOUT_STEREO && info.total_frames==480);
    atari8_codec_bad_reads(codec,state);
    int16_t guard=1234;
    CHECK(codec->read(state,&guard,SIZE_MAX/(2*sizeof guard)+1,&got)==MAKTABASAUTI_E_INVALID_ARGUMENT && got==0 && guard==1234);
    memset(h.data,0,sizeof h.data);
    CHECK(codec->read(state,actual,512,&got)==MAKTABASAUTI_OK && got==480 && !memcmp(actual,expected,sizeof expected));
    CHECK(codec->read(state,actual,1,&got)==MAKTABASAUTI_EOF && got==0);
    uint64_t position=999;
    CHECK(codec->seek(state,177,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==177);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && got==128 && !memcmp(actual,expected+354,128*2*sizeof *actual));
    CHECK(codec->reset(state)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,128*2*sizeof *actual));
    codec->close(state); CHECK(h.allocs==h.frees);
    for (unsigned fail=1;fail<=2;++fail) {
        dual_fixture(&h,right_only); h.fail_on=fail;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY && !state && h.allocs==h.frees);
    }
}
static void dual_public_host(void)
{
    Host h; dual_fixture(&h,false);
    maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL;
    maktabasauti_open_params_t params={0}; maktabasauti_io_t io; maktabasauti_stream_info_t info={0};
    const maktabasauti_option_t opts[]={{"sample_rate","8000"},{"vgm.loops","2"}};
#ifndef VGM_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_vgm_pokey_desc)==MAKTABASAUTI_OK);
#endif
    CHECK(maktabasauti_io_from_memory(h.data,h.size,NULL,&io)==MAKTABASAUTI_OK);
    params.struct_size=sizeof params; params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry; params.io=io; params.options=opts; params.option_count=2;
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK && info.channels==2 && info.channel_mask==MAKTABASAUTI_LAYOUT_STEREO && info.total_frames==480);
    int16_t expected[960],actual[960]; size_t got; uint64_t position;
    CHECK(maktabasauti_decoder_read(decoder,expected,480,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==480);
    CHECK(maktabasauti_decoder_seek(decoder,177,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK && position==177);
    CHECK(maktabasauti_decoder_read(decoder,actual,303,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && got==303 && !memcmp(actual,expected+354,got*2*sizeof *actual));
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_read(decoder,actual,480,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK && !memcmp(actual,expected,sizeof actual));
    maktabasauti_decoder_close(decoder); maktabasauti_registry_destroy(registry);
}
static uint8_t *load_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>=0&&!fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)n+1u);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static void gzip_file(const char *packed_path,const char *plain_path)
{
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    if(plain_path[0]=='-'){
        Host h={0};uint8_t *p=load_file(packed_path,&h.size);h.input=p;
        maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state=NULL;
        maktabasauti_result_t r=codec->open(codec,&host,NULL,&info,&state);
        CHECK(!state&&h.allocs==h.frees);
        if(!strcmp(plain_path,"-unsupported"))CHECK(r==MAKTABASAUTI_E_UNSUPPORTED_FORMAT);
        else CHECK(r!=MAKTABASAUTI_OK);
        free(p);return;
    }
    uint64_t base_length=0;
    for(unsigned mode=0;mode<3;mode++){
        Host packed={0},plain={0};uint8_t *a=load_file(packed_path,&packed.size),*b=load_file(plain_path,&plain.size);
        bool compressed=packed.size>=2&&a[0]==31&&a[1]==139;
        packed.input=a;plain.input=b;packed.loops=plain.loops=mode==1?"2":mode==2?"infinite":NULL;
        maktabasauti_host_t ah=host_for(&packed),bh=host_for(&plain);
        maktabasauti_stream_info_t ai,bi;void *as=NULL,*bs=NULL;
        CHECK(codec->probe(codec,a,packed.size,"music.vgz")>0);
        CHECK(codec->open(codec,&ah,NULL,&ai,&as)==MAKTABASAUTI_OK);
        CHECK(codec->open(codec,&bh,NULL,&bi,&bs)==MAKTABASAUTI_OK);
        CHECK(ai.total_frames==bi.total_frames&&ai.channels==bi.channels&&ai.sample_rate==bi.sample_rate);
        CHECK(!strcmp(ai.container_name,compressed?"vgz":"vgm")&&!strcmp(bi.container_name,"vgm"));
        if(!mode)base_length=ai.total_frames;
        size_t n=(size_t)(mode==2?base_length*3u+128u:ai.total_frames),ch=ai.channels;CHECK(n>256u&&n<65536u);
        int16_t *actual=malloc((n+128u)*ch*sizeof *actual),*expected=malloc((n+128u)*ch*sizeof *expected);CHECK(actual&&expected);
        memset(a,0,packed.size);memset(b,0,plain.size);
        size_t got=0;CHECK(codec->read(as,actual,n,&got)==MAKTABASAUTI_OK&&got==n);
        CHECK(codec->read(bs,expected,n,&got)==MAKTABASAUTI_OK&&got==n&&!memcmp(actual,expected,n*ch*sizeof *actual));
        if(mode!=2){
            CHECK(codec->read(as,actual+n*ch,128,&got)==MAKTABASAUTI_EOF&&got==0);
            CHECK(codec->read(bs,expected+n*ch,128,&got)==MAKTABASAUTI_EOF&&got==0);
        }
        char at[128],bt[128];size_t an=999,bn=999;
        maktabasauti_result_t ar=codec->get_tag(as,"title",at,sizeof at,&an),br=codec->get_tag(bs,"title",bt,sizeof bt,&bn);
        CHECK(ar==br&&ar==MAKTABASAUTI_OK&&an==bn&&!strcmp(at,bt));
        const char *keys[]={"vgm.total_ticks","vgm.loop.start_ticks","vgm.loop.length_ticks","vgm.loop.base","vgm.loop.modifier"};
        for(unsigned k=0;k<5;++k){
            CHECK(codec->get_tag(as,keys[k],at,sizeof at,&an)==MAKTABASAUTI_OK);
            CHECK(codec->get_tag(bs,keys[k],bt,sizeof bt,&bn)==MAKTABASAUTI_OK && an==bn && !strcmp(at,bt));
        }
        uint64_t target=mode==2?base_length*2u+37u:37u,position=999;
        CHECK(codec->seek(as,target,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==target);
        CHECK(codec->read(as,actual+n*ch,128,&got)==MAKTABASAUTI_OK&&got==128);
        CHECK(!memcmp(actual+n*ch,expected+target*ch,128u*ch*sizeof *actual));
        CHECK(codec->reset(as)==MAKTABASAUTI_OK);
        CHECK(codec->read(as,actual+n*ch,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual+n*ch,expected,128u*ch*sizeof *actual));
        codec->close(as);codec->close(bs);CHECK(packed.allocs==packed.frees&&plain.allocs==plain.frees);
        free(a);free(b);free(actual);free(expected);
    }
    Host h={0};uint8_t *data=load_file(packed_path,&h.size);h.input=data;
    bool compressed=h.size>=2&&data[0]==31&&data[1]==139;
    maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;
    for(unsigned fail=1;fail<=(compressed?3u:2u);fail++){
        h.fail_on=fail;h.attempts=0;void *state=NULL;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&h.allocs==h.frees);
    }
    maktabasauti_registry_t *registry=NULL;
#ifndef VGM_TEST_DEFAULT
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,codec)==MAKTABASAUTI_OK);
#endif
    maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=registry;params.name_hint=compressed?"music.vgz":"music.vgm";
    CHECK(maktabasauti_io_from_memory(data,h.size,NULL,&params.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *decoder=NULL;CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    info.struct_size=sizeof info;CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK&&!strcmp(info.container_name,compressed?"vgz":"vgm"));
    int16_t pcm[256];size_t got;
    CHECK(maktabasauti_decoder_read(decoder,pcm,128,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==128);
    maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);free(data);
}
static void header_volume(void)
{
    const unsigned modifiers[]={0,0x20,0xc0,0xc1,0xe0,0xff};
    for(unsigned v=0;v<6;++v){
        Host h;fixture(&h);h.data[0x7c]=(uint8_t)modifiers[v];
        maktabasauti_host_t host=host_for(&h);maktabasauti_stream_info_t info;void *state=NULL;
        const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
        Atari8Vgm native;CHECK(atari8_vgm_open(&native,h.data,h.size,48000)==ATARI8_VGM_OK);
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==960);
        memset(h.data,0,sizeof h.data); /* Owned header must retain gain. */
        int16_t expected[960],actual[960];size_t count=0;
        /* Restore the external native fixture independently of ownership. */
        Host original;fixture(&original);original.data[0x7c]=(uint8_t)modifiers[v];
        CHECK(atari8_vgm_open(&native,original.data,original.size,48000)==ATARI8_VGM_OK);
        for(unsigned j=0;j<960;++j){int16_t out[2];CHECK(atari8_vgm_next(&native,out)==ATARI8_VGM_OK);expected[j]=out[0];}
        while(count<960){size_t got;size_t chunk=960-count>17?17:960-count;
            CHECK(codec->read(state,actual+count,chunk,&got)==MAKTABASAUTI_OK&&got==chunk);count+=got;}
        CHECK(!memcmp(actual,expected,sizeof actual));size_t got;uint64_t position;
        CHECK(codec->read(state,actual,1,&got)==MAKTABASAUTI_EOF&&!got);
        CHECK(codec->seek(state,319,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==319);
        CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected+319,128*sizeof *actual));
        CHECK(codec->reset(state)==MAKTABASAUTI_OK);
        CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected,128*sizeof *actual));
        codec->close(state);CHECK(h.allocs==h.frees);
    }
    puts("PASS: VGM header volume through owned adapter: unity/boost/attenuation/special minimum, chunking, EOF, seek/reset");
}

static void extra_adapter(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    for(unsigned profile=0;profile<4;++profile){
        Host h={0};h.size=vgm_extra_fixture(h.data,1789772,profile&1?1773447:1789772,
            profile&2?0:64,profile&2?0x8001:256);h.loops="2";
        uint8_t original[512];memcpy(original,h.data,h.size);
        Atari8Vgm native;CHECK(atari8_vgm_open(&native,original,h.size,48000)==ATARI8_VGM_OK);
        CHECK(atari8_vgm_set_loops(&native,2)==ATARI8_VGM_OK);
        CHECK(native.length<4096);int16_t expected[8192],actual[8192];
        for(uint64_t j=0;j<native.length;++j)CHECK(atari8_vgm_next(&native,expected+j*2)==ATARI8_VGM_OK);
        maktabasauti_host_t host=host_for(&h);void *state=NULL;maktabasauti_stream_info_t info;
        CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
        CHECK(info.total_frames==native.length&&info.channels==2);memset(h.data,0,sizeof h.data);
        size_t count=0,got;
        while(count<native.length){size_t chunk=native.length-count>17?17:(size_t)native.length-count;
            CHECK(codec->read(state,actual+count*2,chunk,&got)==MAKTABASAUTI_OK&&got==chunk);count+=got;}
        CHECK(!memcmp(actual,expected,count*2*sizeof *actual));
        CHECK(codec->read(state,actual,1,&got)==MAKTABASAUTI_EOF&&!got);uint64_t at;
        CHECK(codec->seek(state,319,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==319);
        CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected+638,256*sizeof *actual));
        CHECK(codec->reset(state)==MAKTABASAUTI_OK);
        CHECK(codec->read(state,actual,128,&got)==MAKTABASAUTI_OK&&got==128&&!memcmp(actual,expected,256*sizeof *actual));
        codec->close(state);CHECK(h.allocs==h.frees);
    }
    puts("PASS: VGM extra header through owned adapter: 4 clock/volume profiles, chunked stereo, native loops, seek/reset/EOF");
}
static void reserved_adapter(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    unsigned cases=0;
    for(unsigned range=0;range<5;++range)for(unsigned op=vgm_reserved_ranges[range][0];op<=vgm_reserved_ranges[range][1];++op){
        Host plain,decorated;fixture(&plain);fixture(&decorated);plain.rate=decorated.rate="8000";plain.loops=decorated.loops="2";
        unsigned operands=vgm_reserved_ranges[range][2];uint8_t *p=decorated.data+262;size_t extra=1u+operands;
        memmove(p+extra,p,decorated.size-262);p[0]=(uint8_t)op;const uint8_t bytes[]={0x66,0xbb,0x61,0xff};memcpy(p+1,bytes,operands);
        decorated.size+=extra;put32(decorated.data+4,(uint32_t)decorated.size-4);
        put32(plain.data+0x1c,262-0x1c);put32(decorated.data+0x1c,262-0x1c);put32(plain.data+0x20,882);put32(decorated.data+0x20,882);
        maktabasauti_host_t ah=host_for(&plain),bh=host_for(&decorated);void *a=NULL,*b=NULL;maktabasauti_stream_info_t ai,bi;
        CHECK(codec->open(codec,&ah,NULL,&ai,&a)==MAKTABASAUTI_OK&&codec->open(codec,&bh,NULL,&bi,&b)==MAKTABASAUTI_OK&&ai.total_frames==bi.total_frames);
        int16_t expected[512],actual[512];size_t na=0,nb=0;CHECK(ai.total_frames<512);
        CHECK(codec->read(a,expected,512,&na)==MAKTABASAUTI_OK&&codec->read(b,actual,512,&nb)==MAKTABASAUTI_OK&&na==nb&&!memcmp(actual,expected,na*sizeof *actual));
        CHECK(codec->read(b,actual,1,&nb)==MAKTABASAUTI_EOF&&!nb);uint64_t at=999;
        CHECK(codec->seek(b,37,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==37);
        CHECK(codec->read(b,actual,37,&nb)==MAKTABASAUTI_OK&&nb==37&&!memcmp(actual,expected+37,nb*sizeof *actual));
        CHECK(codec->reset(b)==MAKTABASAUTI_OK&&codec->read(b,actual,37,&nb)==MAKTABASAUTI_OK&&!memcmp(actual,expected,nb*sizeof *actual));
        codec->close(a);codec->close(b);CHECK(plain.allocs==plain.frees&&decorated.allocs==decorated.frees);++cases;
    }
    printf("PASS: VGM reserved commands through owned adapter: %u opcodes, PCM, finite loops, seek/reset/EOF\n",cases);
}

static void serial_clock_adapter(void)
{
    const maktabasauti_codec_t *codec=&maktabasauti_vgm_pokey_desc;
    const char *rates[]={"8000","44100","48000"};
    const unsigned clocks[]={1773447,1789773};unsigned cases=0;
    for(unsigned dual=0;dual<2;++dual)for(unsigned clock=0;clock<2;++clock)
    for(unsigned rate=0;rate<3;++rate)for(unsigned mode=0;mode<8;++mode)
    for(unsigned loops=0;loops<2;++loops){
        Host hosts[2];
        for(unsigned variant=0;variant<2;++variant){
            Host *h=&hosts[variant];fixture(h);h->rate=rates[rate];h->loops=loops?"2":"0";
            put32(h->data+0xb0,clocks[clock]|(dual?(1u<<30):0));
            uint8_t *p=h->data+256;size_t n=0;
#define SW(ch,reg,value) do{p[n++]=0xbb;p[n++]=(uint8_t)((ch)*128u+(reg));p[n++]=(uint8_t)(value);}while(0)
#define WAIT(value) do{p[n++]=0x61;p[n++]=(uint8_t)(value);p[n++]=(uint8_t)((value)>>8);}while(0)
            for(unsigned ch=0;ch<=dual;++ch){
                SW(ch,15,0);
                for(unsigned voice=0;voice<4;++voice){SW(ch,2*voice,7u+voice*3u+ch);SW(ch,2*voice+1,0xaf);}
                SW(ch,8,ch?0x26:0x50);
            }
            WAIT(64);
            for(unsigned ch=0;ch<=dual;++ch){SW(ch,15,3);SW(ch,9,0);}
            WAIT(97);
            for(unsigned ch=0;ch<=dual;++ch){SW(ch,15,(variant?0x20u:0u)+mode);}
            WAIT(193);
            for(unsigned ch=0;ch<=dual;++ch){SW(ch,13,0x55);}
            WAIT(257);
            for(unsigned ch=0;ch<=dual;++ch){SW(ch,15,3);}
            WAIT(389);p[n++]=0x66;
#undef SW
#undef WAIT
            CHECK(256+n<=sizeof h->data);h->size=256+n;put32(h->data+4,(uint32_t)h->size-4);
            put32(h->data+0x18,1000);put32(h->data+0x1c,256-0x1c);put32(h->data+0x20,1000);
        }
        maktabasauti_host_t ah=host_for(&hosts[0]),bh=host_for(&hosts[1]);
        maktabasauti_stream_info_t ai,bi;void *a=NULL,*b=NULL;
        CHECK(codec->open(codec,&ah,NULL,&ai,&a)==MAKTABASAUTI_OK);
        CHECK(codec->open(codec,&bh,NULL,&bi,&b)==MAKTABASAUTI_OK);
        CHECK(ai.total_frames==bi.total_frames&&ai.channels==bi.channels&&ai.total_frames>37&&ai.total_frames<4096);
        memset(hosts[0].data,0xff,sizeof hosts[0].data);memset(hosts[1].data,0xff,sizeof hosts[1].data);
        int16_t expected[8192],actual[8192];size_t na=0,nb=0;
        CHECK(codec->read(a,expected,4096,&na)==MAKTABASAUTI_OK&&na==ai.total_frames);
        CHECK(codec->read(b,actual,4096,&nb)==MAKTABASAUTI_OK&&nb==na&&!memcmp(actual,expected,na*ai.channels*sizeof *actual));
        bool active=false;for(size_t i=0;i<na*ai.channels;++i)active|=actual[i]!=0;CHECK(active);
        CHECK(codec->read(b,actual,1,&nb)==MAKTABASAUTI_EOF&&!nb);
        uint64_t target=na/2u,at=999;
        CHECK(codec->seek(b,target,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==target);
        CHECK(codec->read(b,actual,17,&nb)==MAKTABASAUTI_OK&&nb==17&&!memcmp(actual,expected+target*ai.channels,17u*ai.channels*sizeof *actual));
        at=999;CHECK(codec->seek(b,na+1u,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==999);
        CHECK(codec->read(b,actual,17,&nb)==MAKTABASAUTI_OK&&!memcmp(actual,expected+(target+17u)*ai.channels,17u*ai.channels*sizeof *actual));
        CHECK(codec->reset(b)==MAKTABASAUTI_OK&&codec->read(b,actual,37,&nb)==MAKTABASAUTI_OK&&nb==37&&!memcmp(actual,expected,37u*ai.channels*sizeof *actual));
        codec->close(a);codec->close(b);CHECK(hosts[0].allocs==hosts[0].frees&&hosts[1].allocs==hosts[1].frees);++cases;
    }
    CHECK(cases==192);
    printf("PASS: VGM serial clock select: %u mono/dual clock/rate/mode/loop profiles; owned adapter PCM, seek/reset/EOF and failed-seek rollback\n",cases);
}

int main(int argc,char **argv)
{
    if(argc==3){gzip_file(argv[1],argv[2]);return 0;}CHECK(argc==1);
    serial_clock_adapter(); extra_adapter(); reserved_adapter(); header_volume(); dual_adapter(false); dual_adapter(true); dual_public_host();
    seek_limit_option(); gd3_tags(); direct(); public_host(); timeline_tags(); loop_options(); puts("PASS: VGM POKEY adapter and host, GD3, ownership, finite loops, EOF, seek and OOM"); return 0;
}
