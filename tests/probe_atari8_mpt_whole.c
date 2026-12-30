/* Public default registry, file hint and optional external bank. */
#include "maktabasauti/maktabasauti_codec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",path,__LINE__,#x); exit(1); } } while (0)
#include "atari8_whole_pcm.h"

int main(int argc,char **argv)
{
    const char *path=argv[0];
    CHECK((argc==3 || argc==4) && (!strcmp(argv[1],"sweep") || !strcmp(argv[1],"open") || !strcmp(argv[1],"full") || !strcmp(argv[1],"compare")));
    path=argv[2];
    const char *ext=strrchr(path,'.');
    CHECK(ext); ++ext;
    FILE *f=fopen(path,"rb");
    CHECK(f && !fseek(f,0,SEEK_END));
    long length=ftell(f);
    CHECK(length>0 && length<=65542 && !fseek(f,0,SEEK_SET));
    uint8_t *input=malloc(length);
    CHECK(input && fread(input,1,length,f)==(size_t)length && !fclose(f));
    maktabasauti_option_t bank={"mpt.samples",argc==4?argv[3]:NULL};
    maktabasauti_open_params_t params={0};
    params.struct_size=sizeof params;
    params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.name_hint=path;
    if(argc==4){params.options=&bank;params.option_count=1;}
    CHECK(maktabasauti_io_from_memory(input,length,NULL,&params.io)==MAKTABASAUTI_OK);
    maktabasauti_decoder_t *d=NULL;
    maktabasauti_result_t result=maktabasauti_decoder_open(&params,&d);
    if(result!=MAKTABASAUTI_OK)fprintf(stderr,"%s: open returned %d\n",path,(int)result);
    CHECK(result==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};
    info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(d,&info)==MAKTABASAUTI_OK);
    CHECK(!strcmp(info.codec_name,ext) && info.sample_rate==48000 && info.channels==1);
    int capture=!strcmp(argv[1],"compare");
    if(!strcmp(argv[1],"sweep")){
        int16_t block[997];
        size_t n;
        uint64_t at=0;
        CHECK(info.total_frames!=MAKTABASAUTI_UNKNOWN_LENGTH);
        do {
            result=maktabasauti_decoder_read(d,block,997,MAKTABASAUTI_FORMAT_S16,&n);
            if(result==MAKTABASAUTI_EOF && n==0 && at==info.total_frames)break;
            if(result!=MAKTABASAUTI_OK || !n || n>997 || n>info.total_frames-at){
                fprintf(stderr,"%s: status=%d at=%llu count=%zu length=%llu\n",path,
                    (int)result,(unsigned long long)at,n,(unsigned long long)info.total_frames);
                return 1;
            }
            at+=n;
        } while(1);
    }else if(strcmp(argv[1],"open"))check_whole_pcm(path,d,info.total_frames,info.channels,capture?stdout:NULL);
    if(!capture)printf("%s %s %llu %s\n",argv[1],ext,(unsigned long long)info.total_frames,path);
    maktabasauti_decoder_close(d);
    free(input);
    return 0;
}
