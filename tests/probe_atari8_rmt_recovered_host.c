/* Optional real-file check: default recovery must match explicit sequence-line
 * playback through the public SDK. The expected map is supplied independently
 * by the caller (e.g. checked ASAP INIT wrappers), never by this probe. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_rmt_desc;
static maktabasauti_decoder_t *open_song(const maktabasauti_registry_t *registry,
    const uint8_t *data,size_t size,const char *selection,const char *line,
    const char *policy,const char *duration)
{
    const maktabasauti_option_t options[]={{"sample_rate","8000"},{"rmt.duration_ms",duration},
        {"rmt.subsong",selection},{"rmt.subsong.lines",policy}};
    maktabasauti_option_t explicit_options[]={{"sample_rate","8000"},{"rmt.duration_ms",duration},{"rmt.start_line",line}};
    maktabasauti_open_params_t p={0};p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.registry=registry;p.codec="atari-rmt-experimental";p.options=line?explicit_options:options;p.option_count=line||!policy?3u:4u;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&p.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL;CHECK(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);return d;
}
int main(int argc,char **argv)
{
    bool prefix=argc>1&&!strcmp(argv[1],"--prefix");if(prefix){++argv;--argc;}
    bool list=argc>1&&!strcmp(argv[1],"--list");if(list){++argv;--argc;}
    const char *duration=prefix?"16":"500";
    if(argc>3&&!strcmp(argv[1],"--duration-ms")){
        char *end;unsigned long ms=strtoul(argv[2],&end,10);CHECK(!*end&&ms>=500&&ms<=600000);
        duration=argv[2];argv+=2;argc-=2;
    }
    size_t total=(size_t)strtoul(duration,NULL,10)*8u,window=prefix?16u:257u;
    uint64_t target=total/4u;
    CHECK(argc>=(list?2:3));FILE *file=fopen(argv[1],"rb");CHECK(file&&!fseek(file,0,SEEK_END));
    long length=ftell(file);CHECK(length>0&&length<8*1024*1024&&!fseek(file,0,SEEK_SET));
    uint8_t *data=malloc((size_t)length);CHECK(data&&fread(data,1,(size_t)length,file)==(size_t)length&&!fclose(file));
    maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)==MAKTABASAUTI_OK);
    if(list){
        maktabasauti_decoder_t *d=open_song(registry,data,(size_t)length,"0",NULL,NULL,duration);
        char text[32],key[64];size_t needed;
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.count",text,sizeof text,&needed)==MAKTABASAUTI_OK);
        unsigned long count=strtoul(text,NULL,10);CHECK(count&&count<=256);printf("%lu",count);
        for(unsigned long i=0;i<count;++i){snprintf(key,sizeof key,"rmt.subsong.%lu.start_line",i);
            CHECK(maktabasauti_decoder_get_tag(d,key,text,sizeof text,&needed)==MAKTABASAUTI_OK);printf(" %s",text);}
        putchar('\n');maktabasauti_decoder_close(d);maktabasauti_registry_destroy(registry);free(data);return 0;
    }
    for(int song=0;song<argc-2;++song){
        char index[16],count[16],tag[32];size_t needed,n;uint64_t at;
        snprintf(index,sizeof index,"%d",song);snprintf(count,sizeof count,"%d",argc-2);
        maktabasauti_decoder_t *d=open_song(registry,data,(size_t)length,index,NULL,NULL,duration);
        maktabasauti_decoder_t *ref=open_song(registry,data,(size_t)length,NULL,argv[song+2],NULL,duration);
        maktabasauti_decoder_t *explicit_auto=open_song(registry,data,(size_t)length,index,NULL,"auto",duration);
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.discovery",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"recovered"));
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,count));
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,argv[song+2]));
        maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
        CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&info.channels<=2&&info.total_frames==total);
        CHECK(info.channels&&total<=SIZE_MAX/(info.channels*sizeof(int16_t)));
        int16_t *expected=malloc(total*info.channels*sizeof *expected),*actual=malloc(total*info.channels*sizeof *actual);CHECK(expected&&actual);
        size_t baseline=0;
        while(baseline<total){size_t want=total-baseline;if(want>4096)want=4096;
            CHECK(maktabasauti_decoder_read(ref,expected+baseline*info.channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==want);baseline+=n;}
        size_t used=0;
        while(used<total){size_t want=total-used;if(want>37)want=37;
            CHECK(maktabasauti_decoder_read(d,actual+used*info.channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==want);used+=n;}
        CHECK(!memcmp(expected,actual,total*info.channels*sizeof *actual));
        used=0;
        while(used<total){size_t want=total-used;if(want>4096)want=4096;
            CHECK(maktabasauti_decoder_read(explicit_auto,actual+used*info.channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==want);used+=n;}
        CHECK(!memcmp(expected,actual,total*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_read(d,actual,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
        CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(d,actual,window,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==window&&!memcmp(actual,expected,n*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_seek(d,target,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==target);
        CHECK(maktabasauti_decoder_read(d,actual,window,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==window&&!memcmp(actual,expected+target*info.channels,n*info.channels*sizeof *actual));
        at=99;CHECK(maktabasauti_decoder_seek(d,total+1u,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==99);
        CHECK(maktabasauti_decoder_read(d,actual,window,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==window&&!memcmp(actual,expected+(target+window)*info.channels,n*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_seek(d,total,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==total);
        CHECK(maktabasauti_decoder_read(d,actual,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
        /* Exercise late playback as well as the early quarter seek. */
        CHECK(maktabasauti_decoder_seek(d,total-window,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==total-window);
        CHECK(maktabasauti_decoder_read(d,actual,window,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==window&&!memcmp(actual,expected+(total-window)*info.channels,n*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_read(d,actual,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
        free(actual);free(expected);
        maktabasauti_decoder_close(d);maktabasauti_decoder_close(ref);maktabasauti_decoder_close(explicit_auto);
    }
    maktabasauti_registry_destroy(registry);free(data);
    printf("PASS: default/auto public RMT map: %d entries, %zu frames each, exact PCM/chunks/reset/seek/failed seek/explicit-duration EOF\n",argc-2,total);return 0;
}
