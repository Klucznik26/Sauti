/* Optional real-file check: auto recovery must match explicit sequence-line
 * playback through the public SDK. The expected map is supplied independently
 * by the caller (e.g. checked ASAP INIT wrappers), never by this probe. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_rmt_desc;
static maktabasauti_decoder_t *open_song(const maktabasauti_registry_t *registry,
    const uint8_t *data,size_t size,const char *selection,const char *line)
{
    const maktabasauti_option_t options[]={{"sample_rate","8000"},{"rmt.duration_ms","500"},
        {"rmt.subsong.lines","auto"},{"rmt.subsong",selection}};
    maktabasauti_option_t explicit_options[]={{"sample_rate","8000"},{"rmt.duration_ms","500"},{"rmt.start_line",line}};
    maktabasauti_open_params_t p={0};p.struct_size=sizeof p;p.abi_version=MAKTABASAUTI_ABI_VERSION;
    p.registry=registry;p.codec="atari-rmt-experimental";p.options=line?explicit_options:options;p.option_count=line?3u:4u;
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&p.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL;CHECK(maktabasauti_decoder_open(&p,&d)==MAKTABASAUTI_OK);return d;
}
int main(int argc,char **argv)
{
    CHECK(argc>=3);FILE *file=fopen(argv[1],"rb");CHECK(file&&!fseek(file,0,SEEK_END));
    long length=ftell(file);CHECK(length>0&&length<8*1024*1024&&!fseek(file,0,SEEK_SET));
    uint8_t *data=malloc((size_t)length);CHECK(data&&fread(data,1,(size_t)length,file)==(size_t)length&&!fclose(file));
    maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_rmt_desc)==MAKTABASAUTI_OK);
    for(int song=0;song<argc-2;++song){
        char index[16],count[16],tag[32];size_t needed,n;uint64_t at;
        snprintf(index,sizeof index,"%d",song);snprintf(count,sizeof count,"%d",argc-2);
        maktabasauti_decoder_t *d=open_song(registry,data,(size_t)length,index,NULL);
        maktabasauti_decoder_t *ref=open_song(registry,data,(size_t)length,NULL,argv[song+2]);
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.discovery",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,"recovered"));
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.count",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,count));
        CHECK(maktabasauti_decoder_get_tag(d,"rmt.subsong.start_line",tag,sizeof tag,&needed)==MAKTABASAUTI_OK&&!strcmp(tag,argv[song+2]));
        maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
        CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK&&info.channels<=2&&info.total_frames==4000u);
        int16_t expected[8192],actual[8192];
        CHECK(maktabasauti_decoder_read(ref,expected,4096,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==4000u);
        size_t used=0;
        while(used<4000u){size_t want=4000u-used;if(want>37)want=37;
            CHECK(maktabasauti_decoder_read(d,actual+used*info.channels,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==want);used+=n;}
        CHECK(!memcmp(expected,actual,4000u*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_read(d,actual,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
        CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(d,actual,257,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==257u&&!memcmp(actual,expected,n*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_seek(d,1000,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==1000u);
        CHECK(maktabasauti_decoder_read(d,actual,257,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==257u&&!memcmp(actual,expected+1000u*info.channels,n*info.channels*sizeof *actual));
        at=99;CHECK(maktabasauti_decoder_seek(d,4001,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_E_OUT_OF_RANGE&&at==99);
        CHECK(maktabasauti_decoder_read(d,actual,257,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==257u&&!memcmp(actual,expected+1257u*info.channels,n*info.channels*sizeof *actual));
        CHECK(maktabasauti_decoder_seek(d,4000,MAKTABASAUTI_SEEK_EXACT,&at)==MAKTABASAUTI_OK&&at==4000u);
        CHECK(maktabasauti_decoder_read(d,actual,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
        maktabasauti_decoder_close(d);maktabasauti_decoder_close(ref);
    }
    maktabasauti_registry_destroy(registry);free(data);
    printf("PASS: recovered public RMT map: %d entries, exact PCM/chunks/reset/seek/failed seek/explicit-duration EOF\n",argc-2);return 0;
}
