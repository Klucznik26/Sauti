/* External D+PLAYER corpus: public default and format routing, not full PCM.
 * The native explicit model is an adapter reference, not an independent APU. */
#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_sap_desc;
int main(int argc,char **argv)
{
 CHECK(argc==3);char *end;long song=strtol(argv[2],&end,10);CHECK(*argv[2]&&!*end&&song>=0&&song<=255);
 FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long bytes=ftell(f);
 CHECK(bytes>0&&bytes<=1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *input=malloc((size_t)bytes);CHECK(input&&fread(input,1,(size_t)bytes,f)==(size_t)bytes&&!fclose(f));
 Atari8SapbInfo info;CHECK(atari8_sapb_parse(input,(size_t)bytes,&info)==ATARI8_SAPB_OK&&info.type=='D'&&info.has_player&&(unsigned)song<info.songs);
 Atari8SapStream *reference=NULL;CHECK(atari8_sap_stream_open_model(&reference,input,(size_t)bytes,(int)song,8000,true,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
 int16_t expected[37][2];size_t count;Atari8SapbResult result=atari8_sap_stream_read(reference,expected,37,&count);
 CHECK(result==ATARI8_SAPB_OK||result==ATARI8_SAPB_EOF);uint64_t length;
 CHECK(atari8_sap_stream_length(reference,&length)&&count==(length<37?(size_t)length:37));atari8_sap_stream_close(reference);
 maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
 for(unsigned selection=0;selection<2;++selection){
  maktabasauti_option_t options[]={{"sample_rate","8000"},{"sap.subsong",argv[2]},
   {"sap.preflight_limit_ms","0"},{"sap.scheduler","FoRmAt"}};
  maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
  params.registry=registry;params.options=options;params.option_count=selection?4:3;
  CHECK(maktabasauti_io_from_memory(input,(size_t)bytes,NULL,&params.io)==MAKTABASAUTI_OK);
  maktabasauti_decoder_t *d=NULL;CHECK(maktabasauti_decoder_open(&params,&d)==MAKTABASAUTI_OK);
  maktabasauti_stream_info_t stream={0};stream.struct_size=sizeof stream;
  CHECK(maktabasauti_decoder_get_info(d,&stream)==MAKTABASAUTI_OK&&stream.sample_rate==8000&&stream.channels==(info.stereo?2u:1u)&&stream.total_frames==length);
  char model[24],selected[16];size_t needed;
  CHECK(maktabasauti_decoder_get_tag(d,"sap.scheduler.selected",model,sizeof model,&needed)==MAKTABASAUTI_OK&&!strcmp(model,"service-stack"));
  snprintf(selected,sizeof selected,"%ld",song);
  CHECK(maktabasauti_decoder_get_tag(d,"sap.subsong.selected",model,sizeof model,&needed)==MAKTABASAUTI_OK&&!strcmp(model,selected));
  int16_t pcm[37*2];size_t got;
  CHECK(maktabasauti_decoder_read(d,pcm,37,MAKTABASAUTI_FORMAT_S16,&got)==(count?MAKTABASAUTI_OK:MAKTABASAUTI_EOF)&&got==count);
  for(size_t j=0;j<count;++j)for(unsigned ch=0;ch<stream.channels;++ch)CHECK(pcm[j*stream.channels+ch]==expected[j][ch]);
  CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
  CHECK(maktabasauti_decoder_read(d,pcm,37,MAKTABASAUTI_FORMAT_S16,&got)==(count?MAKTABASAUTI_OK:MAKTABASAUTI_EOF)&&got==count);
  for(size_t j=0;j<count;++j)for(unsigned ch=0;ch<stream.channels;++ch)CHECK(pcm[j*stream.channels+ch]==expected[j][ch]);
  maktabasauti_decoder_close(d);
 }
 printf("PASS: public format D frames=%llu prefix=%zu selections=2\n",(unsigned long long)length,count);
 maktabasauti_registry_destroy(registry);free(input);return 0;
}
