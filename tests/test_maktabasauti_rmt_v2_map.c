/* Complete bounded PCM and lifecycle through the public SDK. The v1
 * baseline verifies v2 mapping/metadata compatibility, not independent
 * POKEY or original-player PCM conformance. */
#include "maktabasauti/maktabasauti.h"
#include "maktabasauti/maktabasauti_codec.h"
#include "rmt_v2_song_fixture.h"
#include <inttypes.h>
#include <stdbool.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_rmt_desc;

static maktabasauti_decoder_t *open_module(const maktabasauti_registry_t *registry,
    const uint8_t *data,size_t size,const maktabasauti_option_t *options,size_t count)
{
    maktabasauti_open_params_t p={0};p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.registry=registry;p.codec="atari-rmt-experimental";p.options=options;p.option_count=count;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&p.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL;
    CHECK(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK&&d);
    return d;
}
static void tag(maktabasauti_decoder_t *d,const char *key,const char *expected)
{
    char text[64];size_t needed;
    CHECK(maktabasauti_decoder_get_tag(d,key,text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,expected));
}
static void read_all(maktabasauti_decoder_t *d,int16_t *pcm,size_t frames,unsigned channels,size_t chunk)
{
    size_t used=0,got;
    while(used<frames){size_t want=chunk;if(want>frames-used)want=frames-used;
        CHECK(maktabasauti_decoder_read(d,pcm+used*channels,want,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==want);used+=got;}
    int16_t guard[4]={123,456,789,1234},saved[4];memcpy(saved,guard,sizeof saved);
    for(unsigned repeat=0;repeat<2;++repeat){got=99;
        CHECK(maktabasauti_decoder_read(d,guard,2,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_EOF&&!got&&!memcmp(guard,saved,sizeof guard));}
}
int main(void)
{
    const unsigned rates[]={8000,44100,48000},durations[]={37,101,223};
    const unsigned maps[2][3]={{0,2,4},{4,0,2}};
    const char *map_text[]={"0,2,4","4,0,2"};
    maktabasauti_registry_t *registry=NULL;
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)==MAKTABASAUTI_OK);
    unsigned cases=0;uint64_t total_frames=0;
    for(unsigned tagged=0;tagged<2;++tagged)
    for(unsigned stereo=0;stereo<2;++stereo)for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned ri=0;ri<3;++ri)for(unsigned map=0;map<2;++map){
        uint8_t v1[512],v2[512];unsigned channels=stereo?2:1;
        size_t n1=rmt_v2_song_fixture(v1,stereo?8:4,0,0);
        size_t n2=tagged?rmt_v2_tagged_fixture(v2,stereo?8:4,(int)ntsc,RMT_V2_TYPE_B_TAGS):
                         rmt_v2_song_fixture(v2,stereo?8:4,1,(int)ntsc);CHECK(n1&&n2);
        int16_t prefixes[3][256];
        for(unsigned song=0;song<3;++song){
            char rate[16],duration[16],line[16],selection[16];
            snprintf(rate,sizeof rate,"%u",rates[ri]);snprintf(duration,sizeof duration,"%u",durations[song]);
            snprintf(line,sizeof line,"%u",maps[map][song]);snprintf(selection,sizeof selection,"%u",song);
            const maktabasauti_option_t base[]={{"sample_rate",rate},{"rmt.start_line",line},
                {"rmt.duration_ms",duration},{"rmt.clock",ntsc?"ntsc":"pal"}};
            const maktabasauti_option_t opts[]={{"sample_rate",rate},{"rmt.subsong.lines",map_text[map]},
                {"rmt.subsong",selection}};
            maktabasauti_decoder_t *ref=open_module(registry,v1,n1,base,4);
            maktabasauti_decoder_t *d=open_module(registry,v2,n2,opts,3);
            maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
            size_t frames=(size_t)((uint64_t)rates[ri]*durations[song]/1000u);
            CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&
                info.sample_rate==rates[ri]&&info.channels==channels&&info.total_frames==frames);
            tag(d,"rmt.subsong.count","3");tag(d,"rmt.default_song","2");
            tag(d,"rmt.subsong.selected",selection);tag(d,"rmt.subsong.start_line",line);
            int16_t *expected=malloc(frames*channels*sizeof *expected),*actual=malloc(frames*channels*sizeof *actual);CHECK(expected&&actual);
            read_all(ref,expected,frames,channels,4096);read_all(d,actual,frames,channels,37);
            CHECK(!memcmp(expected,actual,frames*channels*sizeof *actual));
            bool nonzero=false;for(size_t i=0;i<frames*channels;++i)nonzero|=actual[i]!=0;CHECK(nonzero);
            CHECK(frames>=128);memcpy(prefixes[song],actual,128u*channels*sizeof *actual);
            const size_t points[]={0,1,frames/2u,frames-1u,frames};
            for(unsigned point=0;point<5;++point){uint64_t at=UINT64_MAX;size_t got;
                CHECK(maktabasauti_decoder_seek(d,points[point],MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==points[point]);
                size_t want=frames-points[point];if(want>73)want=73;
                maktabasauti_result_t result=maktabasauti_decoder_read(d,actual,73,MAKTABASAUTI_FORMAT_S16,&got);
                CHECK(result==(want?MAKTABASAUTI_OK:MAKTABASAUTI_EOF)&&got==want&&
                    !memcmp(actual,expected+points[point]*channels,want*channels*sizeof *actual));
            }
            uint64_t at;size_t got,target=frames/3u;
            CHECK(maktabasauti_decoder_seek(d,target,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==target);
            at=123456;
            CHECK(maktabasauti_decoder_seek(d,frames+1u,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==123456);
            CHECK(maktabasauti_decoder_read(d,actual,73,MAKTABASAUTI_FORMAT_S16,&got)==MAKTABASAUTI_OK&&got==73&&
                !memcmp(actual,expected+target*channels,got*channels*sizeof *actual));
            CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
            read_all(d,actual,frames,channels,4096);CHECK(!memcmp(actual,expected,frames*channels*sizeof *actual));
            if(song==2){
                maktabasauti_decoder_t *def=open_module(registry,v2,n2,opts,2);
                tag(def,"rmt.subsong.selected","2");tag(def,"rmt.subsong.start_line",line);
                CHECK(maktabasauti_decoder_get_info(def,&info)==MAKTABASAUTI_OK&&info.total_frames==frames);
                read_all(def,actual,frames,channels,257);CHECK(!memcmp(actual,expected,frames*channels*sizeof *actual));
                maktabasauti_decoder_close(def);
            }
            uint64_t fingerprint=UINT64_C(14695981039346656037);
            for(size_t i=0;i<frames*channels;++i){fingerprint^=(uint16_t)actual[i];fingerprint*=UINT64_C(1099511628211);}
            printf("V2 %u %u %u %u %u %zu %016" PRIx64 "\n",stereo,ntsc,rates[ri],map,song,frames,fingerprint);
            ++cases;total_frames+=frames;
            free(actual);free(expected);maktabasauti_decoder_close(d);maktabasauti_decoder_close(ref);
        }
        for(unsigned left=0;left<3;++left)for(unsigned right=left+1;right<3;++right)
            CHECK(memcmp(prefixes[left],prefixes[right],128u*channels*sizeof(int16_t)));
    }
    maktabasauti_registry_destroy(registry);
    printf("PASS: RMT v2 public SDK: %u profiles, %" PRIu64 " complete PCM frames/path, distinct mapped entries, DEFSONG/TIME, chunks/seek/reset/rollback/stable EOF; v1 compatibility baseline, no independent chip acceptance\n",cases,total_frames);
    return 0;
}
