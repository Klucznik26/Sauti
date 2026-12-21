/* External VGM/VGZ acceptance probe. Expected duration comes from the caller,
 * not the Sauti parser. PCM comparisons here prove SDK replay, not fidelity. */
#include "maktabasauti/maktabasauti.h"
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
extern const maktabasauti_codec_t maktabasauti_vgm_pokey_desc;
static uint64_t number(const char *p,uint64_t max)
{
    CHECK(p&&*p); uint64_t n=0;
    while (*p) { unsigned d=(unsigned char)*p++-'0'; CHECK(d<10&&d<=max&&n<=(max-d)/10); n=n*10+d; }
    return n;
}
static void check_window(maktabasauti_decoder_t *d,FILE *f,uint64_t at,
    uint64_t length,unsigned channels)
{
    int16_t actual[74],expected[74]; size_t got=999;
    size_t count=(size_t)(length-at>37?37:length-at);
    CHECK(at<=LONG_MAX/(channels*sizeof(int16_t)));
    CHECK(!fseek(f,(long)(at*channels*sizeof(int16_t)),SEEK_SET));
    CHECK(fread(expected,channels*sizeof(int16_t),count,f)==count);
    maktabasauti_result_t r=maktabasauti_decoder_read(d,actual,37,MAKTABASAUTI_FORMAT_S16,&got);
    CHECK(r==(count?MAKTABASAUTI_OK:MAKTABASAUTI_EOF)&&got==count);
    CHECK(!memcmp(actual,expected,count*channels*sizeof(int16_t)));
}
int main(int argc,char **argv)
{
    if (argc!=6&&argc!=8) { fprintf(stderr,"usage: probe INPUT RATE EXTRA_LOOPS EXPECTED_FRAMES OUTPUT.raw [LOOP_START_FRAME LOOP_WRAP_FRAME]\n"); return 2; }
    unsigned rate=(unsigned)number(argv[2],192000); CHECK(rate>=8000);
    (void)number(argv[3],1000000); uint64_t length=number(argv[4],(uint64_t)rate*3600);
    FILE *input=fopen(argv[1],"rb"); CHECK(input&&!fseek(input,0,SEEK_END));
    long bytes=ftell(input); CHECK(bytes>0&&bytes<=8*1024*1024&&!fseek(input,0,SEEK_SET));
    uint8_t *data=malloc((size_t)bytes); CHECK(data&&fread(data,1,(size_t)bytes,input)==(size_t)bytes&&!fclose(input));
    maktabasauti_registry_t *registry=NULL; maktabasauti_decoder_t *decoder=NULL;
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&maktabasauti_vgm_pokey_desc)==MAKTABASAUTI_OK);
    const maktabasauti_option_t options[]={{"vgm.sample_rate",argv[2]},
        {"vgm.loops",argv[3]},{"vgm.seek_limit_seconds","3600"}};
    maktabasauti_open_params_t params={0}; params.struct_size=sizeof params;
    params.abi_version=MAKTABASAUTI_ABI_VERSION; params.codec="vgm-pokey-experimental";
    params.registry=registry; params.options=options; params.option_count=3;
    CHECK(maktabasauti_io_from_memory(data,(size_t)bytes,NULL,&params.io)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0}; info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK);
    CHECK(info.total_frames==length&&info.sample_rate==rate&&(info.channels==1||info.channels==2));
    /* No further source reads are required after open. */
    memset(data,0,(size_t)bytes);
    FILE *output=fopen(argv[5],"w+b"); CHECK(output);
    int16_t pcm[4096]; uint64_t made=0,nonzero=0; size_t got=999;
    const size_t chunks[]={1,17,2048,37,511}; unsigned round=0;
    for (;;) {
        size_t want=chunks[round++%5];
        maktabasauti_result_t r=maktabasauti_decoder_read(decoder,pcm,want,MAKTABASAUTI_FORMAT_S16,&got);
        CHECK(r==MAKTABASAUTI_OK||r==MAKTABASAUTI_EOF);
        CHECK(got<=want&&got<=length-made);
        CHECK(fwrite(pcm,info.channels*sizeof(int16_t),got,output)==got);
        for (size_t i=0;i<got*info.channels;++i) nonzero+=pcm[i]!=0;
        made+=got;
        if (r==MAKTABASAUTI_EOF) { CHECK(!got&&made==length); break; }
        CHECK(got>0);
    }
    CHECK(!fflush(output));
    uint64_t actual=999; CHECK(maktabasauti_decoder_tell(decoder,&actual)==MAKTABASAUTI_OK&&actual==length);
    uint64_t targets[10]={0,length/2,length>37?length-37:0};
    unsigned target_count=3;
    uint64_t loop_start=0,loop_wrap=0;
    if(argc==8){
        loop_start=number(argv[6],length);loop_wrap=number(argv[7],length);
        CHECK(loop_start<=loop_wrap);
        const uint64_t boundaries[]={loop_start,loop_wrap};
        for(unsigned i=0;i<2;++i){
            uint64_t point=boundaries[i];
            targets[target_count++]=point?point-1:0;
            targets[target_count++]=point;
            targets[target_count++]=point<length?point+1:point;
        }
    }
    /* Finish at EOF so the failed seek below has its original endpoint. */
    targets[target_count++]=length;
    for (unsigned i=0;i<target_count;++i) {
        actual=999;
        CHECK(maktabasauti_decoder_seek(decoder,targets[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[i]);
        check_window(decoder,output,targets[i],length,info.channels);
    }
    actual=999;
    CHECK(maktabasauti_decoder_seek(decoder,length+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE&&actual==999);
    CHECK(maktabasauti_decoder_tell(decoder,&actual)==MAKTABASAUTI_OK&&actual==length);
    CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
    check_window(decoder,output,0,length,info.channels);
    CHECK(!fclose(output)); maktabasauti_decoder_close(decoder);
    maktabasauti_registry_destroy(registry); free(data);
    printf("PASS: VGM frames=%llu channels=%u nonzero=%llu ownership/chunking/seek/reset/EOF\n",
        (unsigned long long)made,info.channels,(unsigned long long)nonzero);
    if(argc==8)printf("PASS: VGM loop boundary seeks: start=%llu wrap=%llu targets=6\n",
        (unsigned long long)loop_start,(unsigned long long)loop_wrap);
    return 0;
}
