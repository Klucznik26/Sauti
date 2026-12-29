/* CMC codec adapter on a synthetic module: options, tags, seek, limits. */
#include "maktabasauti/maktabasauti_codec.h"
#include "atari8_codec_read_contract.h"
#include "../src/decoders/retro/atari8/atari8_cmc.h"
#include "../src/decoders/retro/atari8/atari8_core.h"
#include "../src/decoders/retro/atari8/atari8_core_pcm.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_cmc_desc,maktabasauti_cmc_plain_desc,maktabasauti_cm3_plain_desc,
    maktabasauti_cms_plain_desc,maktabasauti_cmr_plain_desc,maktabasauti_dmc_plain_desc;
static const maktabasauti_codec_t *codec=&maktabasauti_cmc_desc;
static const maktabasauti_codec_t *const plain_codec[5]={&maktabasauti_cmc_plain_desc,&maktabasauti_cm3_plain_desc,
    &maktabasauti_cms_plain_desc,&maktabasauti_cmr_plain_desc,&maktabasauti_dmc_plain_desc};
enum { MODULE=0x600 };
typedef struct {
    uint8_t data[MODULE+6]; size_t size; unsigned attempts,fail_on,allocs,frees;
    const char *key[4],*value[4];
} Host;
static void *MAKTABASAUTI_CALL alloc_host(void *u,size_t n)
{ Host *h=u; if (++h->attempts==h->fail_on) return NULL; ++h->allocs; return malloc(n); }
static void MAKTABASAUTI_CALL free_host(void *u,void *p) { Host *h=u; CHECK(p); ++h->frees; free(p); }
static maktabasauti_result_t MAKTABASAUTI_CALL map_host(void *u,maktabasauti_reader_t *r,const uint8_t **data,size_t *size)
{ Host *h=u; (void)r; *data=h->data; *size=h->size; return MAKTABASAUTI_OK; }
static const char *MAKTABASAUTI_CALL option_host(void *u,const char *key)
{ Host *h=u; for (unsigned i=0;i<4;++i) if (h->key[i] && !strcmp(h->key[i],key)) return h->value[i]; return NULL; }
static void order(Host *h,unsigned row,unsigned a,unsigned b,unsigned c)
{ uint8_t *m=h->data+6; m[0x200+row]=(uint8_t)a; m[0x255+row]=(uint8_t)b; m[0x2aa+row]=(uint8_t)c; }
static void fixture(Host *h,bool stereo)
{
    static const uint8_t header[6]={255,255,0,0x30,255,0x35};
    static const uint8_t mono[15]={0xa0,0xe3,0xed,0xe3,0xa0,0xe4,0xe1,0xf4,0xe1,0xa0,0xe6,0xe9,0xec,0xe5,0xa0};
    static const uint8_t two[13]={0x80,0xa4,0xef,0xf5,0xe2,0xec,0xe5,0x80,0xb3,0xa3,0xad,0xa3,0x80};
    uint8_t *m=h->data+6;
    memset(h,0,sizeof *h); h->size=sizeof h->data; memcpy(h->data,header,6);
    memcpy(m,stereo ? two : mono,stereo ? sizeof two : sizeof mono);
    m[0x13]=1; memset(m+0x54,255,64); memset(m+0x200,255,0x200);
    m[0x14]=0; m[0x54]=0x34; m[0x400]=0; m[0x401]=0x58; m[0x402]=0xbe;   /* note 24 for 64 rows */
    m[0x95]=0xa0; memset(m+0x130,0xaa,8);
    order(h,0,0,255,255); order(h,1,0,255,255); order(h,2,0x9f,1,255);   /* 64 calls, then a loop of 64 */
    order(h,3,0x8f,255,255); order(h,4,0,255,255); order(h,5,0x8f,255,255);
    if (stereo) m[0x300]=m[0x301]=0;
}
static maktabasauti_result_t open_song(Host *h,maktabasauti_host_t *host,maktabasauti_stream_info_t *info,void **state)
{
    memset(host,0,sizeof *host); host->struct_size=sizeof *host; host->user=h;
    host->alloc=alloc_host; host->free=free_host; host->map=map_host; host->option=option_host;
    memset(info,0,sizeof *info); return codec->open(codec,host,NULL,info,state);
}
static void rejected(const char *key,const char *value,maktabasauti_result_t expected)
{
    Host h; maktabasauti_host_t host; maktabasauti_stream_info_t info; void *state=&h;
    fixture(&h,false); h.key[0]=key; h.value[0]=value;
    CHECK(open_song(&h,&host,&info,&state)==expected && !state && h.allocs==h.frees);
}
/* PCM equals the engine driving the chips by hand, one write at a time. */
static void write_times(bool stereo,const char *lines)
{
    static Atari8CmcPlayer player; static Atari8Core core; static Atari8Pcm pcm; Atari8CmcPitch pitch;
    Host h; maktabasauti_host_t host; maktabasauti_stream_info_t info; void *state; const uint8_t *module; size_t size,got; uint16_t address;
    static int16_t out[2*3000]; int16_t frame[2]; bool ready; unsigned channels=stereo ? 2 : 1,done=0; uint32_t interval=(uint32_t)atoi(lines)*114u;
    fixture(&h,stereo); if (stereo) { order(&h,0,0xa7,1,255); h.data[6+0x300]=h.data[6+0x301]=0; h.data[6+0x130]=0xa3; }
    h.key[0]="cmc.fastplay"; h.value[0]=lines;
    CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_OK && codec->read(state,out,3000,&got)==MAKTABASAUTI_OK && got==3000); codec->close(state);
    CHECK(atari8_cmc_file(h.data,h.size,&module,&size,&address)==ATARI8_CMC_OK); atari8_cmc_default_pitch(&pitch,false);
    CHECK(atari8_cmc_open(&player,module,size,address,stereo ? ATARI8_CMC_STEREO : ATARI8_CMC_MONO,0,&pitch)==ATARI8_CMC_OK);
    atari8_core_reset(&core,false,stereo); for (unsigned c=0;c<channels;++c) atari8_core_write(&core,(uint16_t)(0xd20fu+16u*c),3);
    CHECK(atari8_pcm_init(&pcm,core.pokey[0].clock_hz,48000,channels,true)); atari8_pcm_set_band_limited(&pcm,true);
    unsigned count=0; uint8_t reg,value;
    for (uint32_t cycle=0;done<3000;++cycle) {
        if (cycle%interval==0) {
            for (;count && count<atari8_cmc_writes(&player);++count) { (void)atari8_cmc_write(&player,count,&reg,&value); atari8_core_write(&core,(uint16_t)(0xd200u+16u*(reg/9u)+reg%9u),value); }
            CHECK(atari8_cmc_tick(&player)); count=0;
        }
        while (count<atari8_cmc_writes(&player) && atari8_cmc_write(&player,count,&reg,&value)==cycle%interval) {
            atari8_core_write(&core,(uint16_t)(0xd200u+16u*(reg/9u)+reg%9u),value); ++count;
        }
        CHECK(atari8_core_pcm_run(&core,&pcm,1,1.0,frame,&ready)==1);
        if (ready) { for (unsigned c=0;c<channels;++c) CHECK(frame[c]==out[done*channels+c]); ++done; }
    }
}
static uint64_t frames_of(const char *key,const char *value,const char *key2,const char *value2)
{
    Host h; maktabasauti_host_t host; maktabasauti_stream_info_t info; void *state;
    fixture(&h,false); h.key[0]=key; h.value[0]=value; h.key[1]=key2; h.value[1]=value2;
    CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_OK); codec->close(state); CHECK(h.allocs==h.frees);
    return info.total_frames;
}
static void playback(bool stereo)
{
    static Host h; maktabasauti_host_t host; maktabasauti_stream_info_t info; void *state; size_t got,total=0;
    unsigned channels=stereo ? 2 : 1; int16_t *all,part[64]; uint64_t actual; bool sound=false; char text[8]; size_t needed;
    fixture(&h,stereo); CHECK(codec->probe(codec,h.data,h.size,NULL)>=90);
    CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_OK);
    CHECK(info.sample_rate==48000 && info.channels==channels && info.total_frames==128u*35568u*(uint64_t)48000/1773447u);
    all=malloc((size_t)info.total_frames*channels*sizeof *all); CHECK(all);
    atari8_codec_bad_reads(codec,state);
    while (total<info.total_frames) {
        size_t want=1u+total%997u;
        if (want>info.total_frames-total) want=(size_t)info.total_frames-total;
        CHECK(codec->read(state,all+total*channels,want,&got)==MAKTABASAUTI_OK && got==want); total+=got;
    }
    CHECK(codec->read(state,part,1,&got)==MAKTABASAUTI_EOF && !got);
    for (size_t i=0;i<total*channels;++i) sound=sound || all[i]>1000;
    CHECK(sound);
    for (unsigned i=0;i<3;++i) {
        static const uint32_t target[3]={50000,777,120000};
        CHECK(codec->seek(state,target[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==target[i]);
        CHECK(codec->read(state,part,32,&got)==MAKTABASAUTI_OK && got==32 && !memcmp(part,all+target[i]*channels,32*channels*sizeof *part));
    }
    CHECK(codec->seek(state,info.total_frames+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE);
    CHECK(codec->reset(state)==MAKTABASAUTI_OK && codec->read(state,part,32,&got)==MAKTABASAUTI_OK && !memcmp(part,all,32*channels*sizeof *part));
    CHECK(codec->get_tag(state,"cmc.songs",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"2") && needed==2);
    CHECK(codec->get_tag(state,"cmc.loop.calls",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,"64"));
    CHECK(codec->get_tag(state,"CMC.variant",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,stereo ? "cms" : "cmc"));
    CHECK(codec->get_tag(state,"cmc.variant",text,3,&needed)==MAKTABASAUTI_E_BUFFER_TOO_SMALL && needed==4);
    CHECK(codec->get_tag(state,"title",text,sizeof text,&needed)==MAKTABASAUTI_E_OUT_OF_RANGE);
    codec->close(state); CHECK(h.allocs==h.frees); free(all);
}
/* A file opened by its extension plays exactly as with the variant option. */
static void by_extension(bool long_seek)
{
    static const char *const kind[5]={"cmc","cm3","cms","cmr","dmc"};
    for (unsigned i=0;i<5;++i) {
        static int16_t pcm[2][2][2*24000]; char name[16]; bool stereo=i==2; maktabasauti_stream_info_t info[2]; size_t got;
        snprintf(name,sizeof name,"Song.x.%c%c%c",kind[i][0]-32,kind[i][1]-32,kind[i][2]);
        for (unsigned plain=0;plain<2;++plain) {
            Host h; maktabasauti_host_t host; void *state; char text[8]; size_t needed; uint64_t actual;
            fixture(&h,stereo); h.data[6+0x95]=0xa3;               /* bass notes differ in .cmr */
            codec=plain ? plain_codec[i] : &maktabasauti_cmc_desc;
            CHECK(!(codec->flags & MAKTABASAUTI_CODEC_FLAG_EXPERIMENTAL));
            if (!plain) { h.key[0]="cmc.variant"; h.value[0]=kind[i]; }
            CHECK(open_song(&h,&host,&info[plain],&state)==MAKTABASAUTI_OK);
            CHECK(codec->read(state,pcm[plain],24000,&got)==MAKTABASAUTI_OK && got==24000);
            CHECK(codec->get_tag(state,"cmc.variant",text,sizeof text,&needed)==MAKTABASAUTI_OK && !strcmp(text,kind[i]));
            CHECK(!plain || (!strcmp(info[1].codec_name,kind[i]) && codec->seek(state,1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK));
            codec->close(state); CHECK(h.allocs==h.frees);
        }
        CHECK(info[0].total_frames==info[1].total_frames && info[0].channels==info[1].channels);
        CHECK(!memcmp(pcm[0],pcm[1],24000u*info[0].channels*2u));
        if (i==3) {                                                /* and .cmr is not .cmc */
            Host h; maktabasauti_host_t host; void *state; fixture(&h,false); h.data[6+0x95]=0xa3; codec=plain_codec[0];
            CHECK(open_song(&h,&host,&info[0],&state)==MAKTABASAUTI_OK);
            CHECK(codec->read(state,pcm[0],24000,&got)==MAKTABASAUTI_OK && memcmp(pcm[0],pcm[1],48000)); codec->close(state);
        }
        for (unsigned k=0;k<5;++k) {
            Host h; fixture(&h,stereo);
            CHECK(plain_codec[k]->probe(plain_codec[k],h.data,h.size,name)==(k==i ? 97 : 0));
            CHECK(!plain_codec[k]->probe(plain_codec[k],h.data,h.size,NULL) && !plain_codec[k]->probe(plain_codec[k],h.data,h.size,"song.rmt"));
            memset(h.data+6,'A',0x13);                             /* the author's own title */
            CHECK(plain_codec[k]->probe(plain_codec[k],h.data,h.size,name)==(k==i ? 80 : 0));
            CHECK(!maktabasauti_cmc_desc.probe(&maktabasauti_cmc_desc,h.data,h.size,name));
            for (size_t size=0;size<6u+0x94u;++size) CHECK(!plain_codec[k]->probe(plain_codec[k],h.data,size,name));
            h.data[1]=254; CHECK(!plain_codec[k]->probe(plain_codec[k],h.data,h.size,name)); h.data[1]=255;
            h.data[6+0x54]=0x32; CHECK(!plain_codec[k]->probe(plain_codec[k],h.data,h.size,name));   /* no pattern inside */
            h.data[6+0x54]=0x33; h.data[5]=0x32; CHECK(!plain_codec[k]->probe(plain_codec[k],h.data,h.size,name));
        }
    }
    /* A stereo module named .cmc is recognized by its data. */
    Host h; maktabasauti_host_t host; maktabasauti_stream_info_t info; void *state;
    fixture(&h,true); codec=plain_codec[0]; CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_OK && info.channels==2); codec->close(state);
    /* The option still wins over the extension; the plain codecs seek up to an hour. */
    codec=plain_codec[4]; uint64_t half=frames_of(NULL,NULL,NULL,NULL); CHECK(frames_of("cmc.variant","cmc",NULL,NULL)/2==half);
    uint64_t actual; fixture(&h,false); h.key[0]="loop"; h.value[0]="on"; h.key[1]="sample_rate"; h.value[1]="8000";
    codec=plain_codec[0]; CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_OK);
    CHECK(codec->seek(state,3601u*8000u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE);
    if (long_seek) CHECK(codec->seek(state,601u*8000u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==601u*8000u);
    codec->close(state);
    codec=&maktabasauti_cmc_desc; puts("PASS: CMC codecs by file extension");
}
int main(int argc,char **argv)
{
    Host h; maktabasauti_host_t host; maktabasauti_stream_info_t info; void *state; uint64_t plain; size_t got; int16_t pcm[256];
    (void)argv;
    playback(false); playback(true); puts("PASS: CMC codec mono and stereo playback, seek and tags");
    write_times(false,"312"); write_times(true,"312"); write_times(true,"20"); puts("PASS: CMC codec writes each register at its own time");
    by_extension(argc>1);                       /* any argument: a slow seek past ten minutes, for an optimized build */
    plain=frames_of(NULL,NULL,NULL,NULL);
    CHECK(frames_of("cmc.loops","0",NULL,NULL)==64u*35568u*(uint64_t)48000/1773447u && frames_of("cmc.loops","3",NULL,NULL)>plain*19/10);
    CHECK(frames_of("cmc.subsong","1",NULL,NULL)<plain && !frames_of("loop","on",NULL,NULL));
    CHECK(frames_of("cmc.variant","dmc",NULL,NULL)==plain/2 && frames_of("cmc.variant","CM3",NULL,NULL)==96u*35568u*(uint64_t)48000/1773447u);
    CHECK(frames_of("cmc.fastplay","156",NULL,NULL)==plain/2 && frames_of("cmc.clock","ntsc",NULL,NULL)<plain*17/20);
    CHECK(frames_of("sample_rate","8000",NULL,NULL)==plain/6);
    rejected("sample_rate","7999",MAKTABASAUTI_E_INVALID_ARGUMENT); rejected("cmc.clock","secam",MAKTABASAUTI_E_INVALID_ARGUMENT);
    rejected("cmc.variant","tmc",MAKTABASAUTI_E_INVALID_ARGUMENT); rejected("loop","1",MAKTABASAUTI_E_INVALID_ARGUMENT);
    rejected("cmc.fastplay","19",MAKTABASAUTI_E_INVALID_ARGUMENT); rejected("cmc.subsong","-1",MAKTABASAUTI_E_INVALID_ARGUMENT);
    rejected("cmc.subsong","2",MAKTABASAUTI_E_OUT_OF_RANGE); puts("PASS: CMC codec options");
    fixture(&h,false); h.key[0]="loop"; h.value[0]="on"; h.key[1]="cmc.seek_limit_seconds"; h.value[1]="4";
    CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_OK && !info.total_frames);
    uint64_t actual; CHECK(codec->seek(state,4u*48000u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
    CHECK(codec->read(state,pcm,256,&got)==MAKTABASAUTI_OK && got==256);
    CHECK(codec->seek(state,4u*48000u+1u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE); codec->close(state);
    fixture(&h,false); h.fail_on=1; CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_E_NO_MEMORY && !state);
    for (size_t size=0;size<sizeof h.data;size+=7) {
        fixture(&h,false); h.size=size; CHECK(open_song(&h,&host,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA && !state && h.allocs==h.frees);
        if (size<0x20) CHECK(!codec->probe(codec,h.data,size,NULL));
    }
    fixture(&h,false); memset(h.data+6,0,0x13); CHECK(!codec->probe(codec,h.data,h.size,NULL));
    puts("PASS: CMC codec limits and damaged input"); return 0;
}
