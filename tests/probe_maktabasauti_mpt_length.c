/* Local public metadata check. External player supplies bass bytes only;
 * no music/driver is bundled and no song PCM is rendered by this probe. */
#include "maktabasauti/maktabasauti.h"
#include "maktabasauti/maktabasauti_mpt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_mpt_desc;
static uint8_t *load(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);
    CHECK(n>0&&n<=1024*1024&&!fseek(f,0,SEEK_SET));uint8_t *p=malloc((size_t)n);
    CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static unsigned number(const char *p,unsigned max)
{
    CHECK(p&&*p);unsigned n=0;
    while(*p){unsigned d=(unsigned char)*p++-'0';CHECK(d<10&&d<=max&&n<=(max-d)/10);n=n*10+d;}
    return n;
}
static unsigned word(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
int main(int argc,char **argv)
{
    if(argc!=7&&argc!=9){fprintf(stderr,"usage: probe MODULE mpt|mpd SUBSONG strict|track0 CALL_LIMIT PLAYER.obx [MEMORY_ADDRESS MEMORY_FILE]\n");return 2;}
    (void)number(argv[3],127);CHECK(number(argv[5],1000000)>0);
    CHECK(!strcmp(argv[2],"mpt")||!strcmp(argv[2],"mpd"));
    CHECK(!strcmp(argv[4],"strict")||!strcmp(argv[4],"track0"));
    size_t size,driver_size;uint8_t *data=load(argv[1],&size),*driver=load(argv[6],&driver_size),*memory=NULL;
    CHECK(driver_size>=6&&word(driver)==65535);unsigned base=word(driver+2),end=word(driver+4);
    CHECK(end>=base&&driver_size==6u+end-base+1u&&base<=0x9c6u&&end>=0xa05u+255u);
    char low[513],high[513];
    for(unsigned i=0;i<256;++i){snprintf(low+2*i,3,"%02x",driver[6+0x9c6-base+i]);snprintf(high+2*i,3,"%02x",driver[6+0xa05-base+i]);}
    maktabasauti_codec_t codec=maktabasauti_mpt_desc;maktabasauti_mpt_resources_t resources={0};
    if(argc==9){resources.struct_size=sizeof resources;resources.instrument_address=(uint16_t)number(argv[7],65535);
        memory=load(argv[8],&resources.instrument_size);resources.instrument_data=memory;
        CHECK(maktabasauti_mpt_codec_init(&codec,&resources)==MAKTABASAUTI_OK);}
    const maktabasauti_option_t options[]={{"mpt.profile","mpt24"},{"mpt.variant",argv[2]},
        {"mpt.clock","pal"},{"sample_rate","8000"},{"mpt.bass_low",low},{"mpt.bass_high",high},
        {"mpt.subsong",argv[3]},{"mpt.end",argv[4]},{"mpt.call_limit",argv[5]}};
    maktabasauti_registry_t *registry=NULL;maktabasauti_decoder_t *decoder=NULL;
    CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_registry_add(registry,&codec)==MAKTABASAUTI_OK);
    maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.codec="mpt-experimental";params.registry=registry;params.options=options;params.option_count=sizeof options/sizeof options[0];
    CHECK(maktabasauti_io_from_memory(data,size,NULL,&params.io)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
    maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
    CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK);
    uint64_t position=999;CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK&&!position);
    if(info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH)puts("PASS: public MPT metadata frames=unknown position=0");
    else printf("PASS: public MPT metadata frames=%llu position=0\n",(unsigned long long)info.total_frames);
    maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);free(memory);free(driver);free(data);return 0;
}
