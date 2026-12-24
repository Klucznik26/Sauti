#define _POSIX_C_SOURCE 200809L
/* MD1/MD2 opened by file name and sample bank path, with no other option.
 * Usage: test DIRECTORY (writable, for the synthetic banks). */
#include "maktabasauti/maktabasauti_codec.h"
#include "maktabasauti/maktabasauti_md1.h"
#include "maktabasauti/maktabasauti_md2.h"
#include "../src/decoders/retro/atari8/atari8_mpt_standard.h"
#include "../src/decoders/retro/atari8/atari8_mpt_sequence.h"
#include "mpt_md1_fixture.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_md1_plain_desc,maktabasauti_md2_plain_desc;
typedef struct {
    uint8_t music[4096],bank[8224];size_t ms,bs;
    maktabasauti_option_t options[6];size_t count;
    unsigned attempts,fail,live;
} Fixture;
static char d8[600],d15[600],changed[600];
static int16_t expected[200000],actual[200000];
/* 0: track 0 simply ends; 1: it jumps back to entry 1; 2: STOP command. */
static void fixture(Fixture *f,unsigned kind)
{
    memset(f,0,sizeof *f);
    /* Instruments 1 and 0 have no data: channel 3 plays samples in both, 4 the MD2 drum. */
    const uint8_t quiet[]={0x7f,1,0xfe},melody[]={0x41,0xcf,30,0xfe},drum[]={0x40,5,0xfe};
    const uint8_t *patterns[]={quiet,quiet,melody,drum};
    const size_t sizes[]={sizeof quiet,sizeof quiet,sizeof melody,sizeof drum};
    uint8_t tracks[4][8]={{0,0,0,0,0,0,0,0},{1,0,1,0,1,0,1,0},{2,0,2,0,2,0,2,0},{3,0,3,0,3,0,3,0}};
    if(kind){tracks[0][6]=kind==1?255:254;tracks[0][7]=kind==1?1:0;}
    f->ms=mpt_sequence_fixture(f->music,patterns,sizes,(const uint8_t (*)[8])tracks,2,3);
    f->music[6]=f->music[7]=0;
    f->bs=mpt_md1_fixture_bank(f->bank,2);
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
static void set(Fixture *f,const char *key,const char *value){f->options[f->count++]=(maktabasauti_option_t){key,value};}
static void save(const char *path,const uint8_t *data,size_t size)
{FILE *f=fopen(path,"wb");CHECK(f&&fwrite(data,1,size,f)==size&&!fclose(f));}
static size_t read_all(const maktabasauti_codec_t *c,void *state,int16_t *out,size_t limit)
{
    size_t at=0,n;
    while(at<limit){size_t want=limit-at<733?limit-at:733;maktabasauti_result_t r=c->read(state,out+at,want,&n);
        at+=n;if(r==MAKTABASAUTI_EOF){CHECK(!n);break;}CHECK(r==MAKTABASAUTI_OK&&n);}
    return at;
}
static void tables(void)
{
    uint8_t r[ATARI8_MPT_RESIDENT_SIZE],low[256],high[256];
    atari8_mpt_standard_resident(r);atari8_mpt_standard_bass(low,high);
    CHECK(!memcmp(r+0x4c6,low,256)&&!memcmp(r+0x505,high,256));
    for(unsigned i=0;i<60;++i)CHECK((r[0x645+i]|(unsigned)r[0x681+i]<<8)==(unsigned)floor(440.0*pow(2.0,((int)i-45)/12.0)+1e-9));
    /* Each volume row rises evenly around the resting level; full volume is exact. */
    for(unsigned v=0;v<16;++v){const uint8_t *row=r+0x545+16*v;
        for(unsigned i=1;i<16;++i)CHECK(row[i]>=row[i-1]&&row[i]-row[i-1]<=1);
        CHECK(row[7]<=24&&row[8]>=23&&row[15]-row[0]<=15);
        if(v)CHECK(row[15]-row[0]>=(row-16)[15]-(row-16)[0]);}
    for(unsigned i=0;i<16;++i)CHECK(r[0x545+i]==24&&r[0x545+240+i]==16+i);
}
static void playback(bool md2,const char *path,unsigned format)
{
    const maktabasauti_codec_t *c=md2?&maktabasauti_md2_plain_desc:&maktabasauti_md1_plain_desc;
    /* The explicit adapter with the same declared machine. */
    Fixture f;fixture(&f,0);uint8_t cold[ATARI8_MPT_RESIDENT_SIZE];atari8_mpt_standard_resident(cold);
    maktabasauti_md1_resources_t one={sizeof one,cold,sizeof cold,f.bank,f.bs,NULL,0,0x503,0xd200,312,0,format};
    maktabasauti_md2_resources_t two={sizeof two,cold,sizeof cold,f.bank,f.bs,NULL,0,0x503,0xd200,312,0};
    maktabasauti_codec_t old;CHECK((md2?maktabasauti_md2_codec_init(&old,&two):maktabasauti_md1_codec_init(&old,&one))==MAKTABASAUTI_OK);
    set(&f,"mpt.clock","pal");set(&f,"mpt.startup","framed");set(&f,"mpt.end","track0");
    maktabasauti_host_t h=host(&f);maktabasauti_stream_info_t info;void *state=NULL;
    CHECK(old.open(&old,&h,NULL,&info,&state)==MAKTABASAUTI_OK);
    size_t total=read_all(&old,state,expected,200000);old.close(state);CHECK(total<200000&&!f.live);

    fixture(&f,0);set(&f,"mpt.samples",path);h=host(&f);
    CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.sample_rate==48000&&info.channels==1);
    CHECK(!strcmp(info.codec_name,md2?"md2":"md1")&&info.total_frames<=total&&info.total_frames+1000>total&&info.total_frames>10000);
    memset(f.music,0,sizeof f.music);
    size_t length=read_all(c,state,actual,200000);
    CHECK(length==info.total_frames&&!memcmp(actual,expected,length*2));
    uint64_t at=9;CHECK(c->seek(state,length+1,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==9);
    CHECK(c->seek(state,length,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==length&&!read_all(c,state,actual,10));
    CHECK(c->seek(state,5000,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==5000);
    CHECK(read_all(c,state,actual,200000)==length-5000&&!memcmp(actual,expected+5000,(length-5000)*2));
    CHECK(c->reset(state)==MAKTABASAUTI_OK&&read_all(c,state,actual,200000)==length&&!memcmp(actual,expected,length*2));
    c->close(state);CHECK(!f.live);
    /* Every sample comes from the bank file. */
    fixture(&f,0);set(&f,"mpt.samples",changed);set(&f,"mpt.sample_format",format==15?"d15":"d8");h=host(&f);
    CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&read_all(c,state,actual,200000)==length&&memcmp(actual,expected,length*2));
    c->close(state);CHECK(!f.live);
}
static void ends(bool md2)
{
    const maktabasauti_codec_t *c=md2?&maktabasauti_md2_plain_desc:&maktabasauti_md1_plain_desc;
    uint64_t length[4]={0};char tag[24];size_t need;
    for(unsigned kind=1;kind<=2;++kind)for(unsigned loops=1;loops<=3;++loops){
        Fixture f;fixture(&f,kind);char text[2]={(char)('0'+loops),0};
        set(&f,"mpt.samples",d8);set(&f,"mpt.loops",text);set(&f,"sample_rate","8000");
        maktabasauti_host_t h=host(&f);maktabasauti_stream_info_t info;void *state;
        CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames>800);
        length[loops]=info.total_frames;CHECK(read_all(c,state,actual,200000)==length[loops]);
        CHECK(c->get_tag(state,"mpt.loop.calls",NULL,0,&need)==MAKTABASAUTI_E_BUFFER_TOO_SMALL&&need==(kind==1?3u:2u));
        CHECK(c->get_tag(state,"mpt.loop.calls",tag,sizeof tag,&need)==MAKTABASAUTI_OK&&!strcmp(tag,kind==1?"12":"0"));
        CHECK(c->get_tag(state,"mpt.songs",tag,sizeof tag,&need)==MAKTABASAUTI_OK&&!strcmp(tag,"1"));
        c->close(state);CHECK(!f.live);
        if(loops<3)continue;
        if(kind==2){CHECK(length[1]==length[2]&&length[2]==length[3]);continue;}
        CHECK(length[1]==(uint64_t)18*312*114*8000/1773447&&length[2]==(uint64_t)30*312*114*8000/1773447&&length[3]==(uint64_t)42*312*114*8000/1773447);
        f.options[1]=(maktabasauti_option_t){"loop","on"};h=host(&f);
        CHECK(c->open(c,&h,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
        CHECK(read_all(c,state,expected,length[3]+3000)==length[3]+3000&&!memcmp(expected,actual,(size_t)length[3]*2));
        c->close(state);CHECK(!f.live);
    }
}
static void refusals(const char *directory)
{
    const maktabasauti_codec_t *one=&maktabasauti_md1_plain_desc,*two=&maktabasauti_md2_plain_desc;
    Fixture f;fixture(&f,0);
    CHECK(one->probe(one,f.music,f.ms,"A.B/SONG.MD1")==95&&two->probe(two,f.music,f.ms,"md2")==95);
    CHECK(!one->probe(one,f.music,f.ms,"x.md2")&&!one->probe(one,f.music,f.ms,"x.mpt")&&!one->probe(one,f.music,f.ms,NULL)&&!one->probe(one,f.music,100,"x.md1"));
    char missing[620];snprintf(missing,sizeof missing,"%s/none.d15",directory);
    const struct {const char *key,*value,*samples;maktabasauti_result_t result;} bad[]={
        {"rate","1",NULL,MAKTABASAUTI_E_UNSUPPORTED_FEATURE},{"rate","1","",MAKTABASAUTI_E_UNSUPPORTED_FEATURE},
        {"rate","1",changed,MAKTABASAUTI_E_INVALID_ARGUMENT},{"mpt.sample_format","d9",d8,MAKTABASAUTI_E_INVALID_ARGUMENT},
        {"mpt.clock","secam",d8,MAKTABASAUTI_E_INVALID_ARGUMENT},{"sample_rate","7999",d8,MAKTABASAUTI_E_INVALID_ARGUMENT},
        {"mpt.loops","0",d8,MAKTABASAUTI_E_INVALID_ARGUMENT},{"mpt.end","never",d8,MAKTABASAUTI_E_INVALID_ARGUMENT},
        {"loop","maybe",d8,MAKTABASAUTI_E_INVALID_ARGUMENT},{"mpt.subsong","1",d8,MAKTABASAUTI_E_OUT_OF_RANGE}};
    maktabasauti_stream_info_t info;void *state;
    for(size_t i=0;i<sizeof bad/sizeof bad[0];++i){
        fixture(&f,0);set(&f,bad[i].key,bad[i].value);if(bad[i].samples)set(&f,"mpt.samples",bad[i].samples);
        maktabasauti_host_t h=host(&f);state=&f;
        CHECK(one->open(one,&h,NULL,&info,&state)==bad[i].result&&!state&&!f.live);
    }
    fixture(&f,0);set(&f,"mpt.samples",missing);maktabasauti_host_t h=host(&f);
    CHECK(one->open(one,&h,NULL,&info,&state)!=MAKTABASAUTI_OK&&!state&&!f.live);
    f.options[0].value=d15;h=host(&f); /* MD2 has no 15 kHz banks */
    CHECK(two->open(two,&h,NULL,&info,&state)!=MAKTABASAUTI_OK&&!state&&!f.live);
    f.options[0].value=d8;f.music[0x1c6]^=1;h=host(&f);
    CHECK(one->open(one,&h,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!f.live);
    for(unsigned md2=0;md2<2;++md2){
        const maktabasauti_codec_t *c=md2?two:one;unsigned fail=1;
        for(;;++fail){fixture(&f,0);set(&f,"mpt.samples",d8);f.fail=fail;h=host(&f);
            maktabasauti_result_t r=c->open(c,&h,NULL,&info,&state);
            if(r==MAKTABASAUTI_OK)break;
            CHECK(r==MAKTABASAUTI_E_NO_MEMORY&&!state&&!f.live);}
        CHECK(fail==7);c->close(state);CHECK(!f.live);
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==2);Fixture f;fixture(&f,0);
    unsigned id=(unsigned)getpid(); /* parallel suites share the directory */
    snprintf(d8,sizeof d8,"%s/samples%u.d8",argv[1],id);snprintf(d15,sizeof d15,"%s/SAMPLES%u.D15",argv[1],id);snprintf(changed,sizeof changed,"%s/other%u.bin",argv[1],id);
    save(d8,f.bank,f.bs);save(d15,f.bank,f.bs);
    for(size_t i=32;i<f.bs;++i)f.bank[i]=(uint8_t)(f.bank[i]*5u+(i>>3));
    save(changed,f.bank,f.bs);
    tables();playback(false,d8,8);playback(false,d15,15);playback(true,d8,8);
    ends(false);ends(true);refusals(argv[1]);
    remove(d8);remove(d15);remove(changed);
    puts("PASS: plain MD1/MD2: bank by path, standard tables, exact PCM/length/seek/reset, loops, refusals and allocation failures");
    return 0;
}
