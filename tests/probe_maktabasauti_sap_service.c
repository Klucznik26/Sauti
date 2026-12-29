/* Real complete declared SAP B/C/D/S TIME: native push versus public SDK.
 * --payload checks SAP-R through the last register row using the default SDK.
 * --prefix checks the first 100 ms including backward and forward seeks.
 * B/C, D without PLAYER and S use --standard or B-only --frame-restart with physical STIMER.
 * --auto-standard and --auto-restart verify explicit auto against a fixed model.
 * --default-standard and --default-restart omit the SDK scheduler option
 * and enforce the expected model independently in the native reference.
 * For D, optional final --physical-stimer changes only the native reference,
 * so a legacy SDK must fail when that changes the song's PCM.
 * ASAP frame counts are checked by the external Python runner, not here. */
#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include "../src/decoders/retro/atari8/atari8_sapr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_sap_desc;
typedef struct {int16_t (*pcm)[2];size_t n,length;} Output;
static void capture(void *context,const int16_t pcm[2])
{Output *o=context;CHECK(o->n<o->length);memcpy(o->pcm[o->n++],pcm,sizeof o->pcm[0]);}
static void compare(const int16_t *pcm,const Output *o,size_t at,size_t count,unsigned channels)
{CHECK(at+count<=o->length);for(size_t j=0;j<count;++j)for(unsigned ch=0;ch<channels;++ch)CHECK(pcm[j*channels+ch]==o->pcm[at+j][ch]);}
static void tag(maktabasauti_decoder_t *d,unsigned song,const char *model)
{
 char text[24],selected[16];size_t needed;snprintf(selected,sizeof selected,"%u",song);
 CHECK(maktabasauti_decoder_get_tag(d,"sap.scheduler.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,model));
 CHECK(maktabasauti_decoder_get_tag(d,"sap.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,selected));
}
int main(int argc,char **argv)
{
 bool physical=argc>5&&!strcmp(argv[argc-1],"--physical-stimer");
 int arguments=argc-(physical?1:0);
 CHECK(arguments==5||arguments==6);
 bool prefix=!strcmp(argv[4],"--prefix");
 bool payload=arguments==5&&!strcmp(argv[4],"--payload");
 CHECK(payload||prefix||!strcmp(argv[4],"--declared-time"));
 const char *selection=arguments==5?"explicit":!strcmp(argv[5],"--auto")?"auto":!strcmp(argv[5],"--format")?"format":!strcmp(argv[5],"--default")?"default":NULL;
 bool default_standard=arguments==6&&!strcmp(argv[5],"--default-standard");
 bool default_restart=arguments==6&&!strcmp(argv[5],"--default-restart");
 bool auto_standard=arguments==6&&!strcmp(argv[5],"--auto-standard");
 bool auto_restart=arguments==6&&!strcmp(argv[5],"--auto-restart");
 bool standard=default_standard||auto_standard||(arguments==6&&!strcmp(argv[5],"--standard"));
 bool restart=default_restart||auto_restart||(arguments==6&&!strcmp(argv[5],"--frame-restart"));
 bool service=!standard&&!restart;
 const char *model=service?"service-stack":restart?"frame-restart":"standard";
 if(auto_standard||auto_restart)selection="auto";
 else if(!service)selection=(default_standard||default_restart)?"default":model;
 if(payload){selection="default";model="none";}
 CHECK(selection);char *end;long song=strtol(argv[2],&end,10);CHECK(!*end&&song>=0&&song<=255);
 unsigned long rate=strtoul(argv[3],&end,10);CHECK(!*end&&rate>=8000&&rate<=192000);
 FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long bytes=ftell(f);CHECK(bytes>0&&bytes<=1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *input=malloc((size_t)bytes);CHECK(input&&fread(input,1,(size_t)bytes,f)==(size_t)bytes&&!fclose(f));
 Atari8SapbInfo info={0};
 Atari8SapTime time={0};
 Atari8Sapb *push=NULL;
 Atari8Sapr *raw=NULL;
 uint64_t total,count;
 bool known=false;
 if(payload){
  raw=malloc(sizeof *raw);
  CHECK(song==0&&raw&&atari8_sapr_open(raw,input,(size_t)bytes,(uint32_t)rate)==ATARI8_SAPR_OK);
  info.type='R';info.stereo=raw->info.stereo;
  total=count=atari8_sapr_length(raw);
  CHECK(count<=3600u*rate);
 }else{
  CHECK(atari8_sapb_parse(input,(size_t)bytes,&info)==ATARI8_SAPB_OK&&(unsigned)song<info.songs);
  CHECK(service ? info.type=='D'&&info.has_player : info.type=='B'||
        (standard&&(info.type=='C'||info.type=='S'||(info.type=='D'&&!info.has_player))));
  time=info.time[song];known=time.status==ATARI8_SAP_TIME_VALID;
  CHECK(prefix||(known&&time.duration_ms<=3600000u));
  total=known?(uint64_t)rate*time.duration_ms/1000u:MAKTABASAUTI_UNKNOWN_LENGTH;
  count=prefix&&total>rate/10u?rate/10u:total;CHECK(count<=SIZE_MAX/sizeof(int16_t[2]));
 }
 size_t length=(size_t)count;
 Output o={calloc(length?length:1,sizeof *o.pcm),0,length};CHECK(o.pcm);
 if(payload){
  for(;o.n<length;++o.n)CHECK(atari8_sapr_next(raw,o.pcm[o.n])==ATARI8_SAPR_OK);
  int16_t extra[2];CHECK(atari8_sapr_next(raw,extra)==ATARI8_SAPR_EOF);
  free(raw);
 }else{
  unsigned timing=(service?ATARI8_TIMING_SERVICE_STACK:0u)|((physical||!service)?ATARI8_TIMING_STIMER:0u);
  push=malloc(sizeof *push);CHECK(push&&atari8_sapb_open_model(push,input,(size_t)bytes,(int)song,(uint32_t)rate,capture,&o,!standard,timing)==ATARI8_SAPB_OK);
  if(known)CHECK(atari8_sapb_enable_declared_eof(push));
  if(count<total){push->machine.limit_output=true;push->machine.output_limit=count;}
  Atari8SapbResult result;do{result=atari8_sapb_interval(push);}while(result==ATARI8_SAPB_OK);
  CHECK(result==ATARI8_SAPB_EOF&&o.n==length);
 }
 maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
 maktabasauti_option_t options[]={{"sample_rate",argv[3]},{"sap.subsong",argv[2]},{"sap.scheduler",!strcmp(selection,"explicit")?"service-stack":selection}};
 maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
 params.registry=registry;params.options=options;params.option_count=!strcmp(selection,"default")?2:3;
 CHECK(maktabasauti_io_from_memory(input,(size_t)bytes,NULL,&params.io)==MAKTABASAUTI_OK);
 maktabasauti_decoder_t *d=NULL;CHECK(maktabasauti_decoder_open(&params,&d)==MAKTABASAUTI_OK);tag(d,(unsigned)song,model);
 maktabasauti_stream_info_t stream={0};stream.struct_size=sizeof stream;
 CHECK(maktabasauti_decoder_get_info(d,&stream)==MAKTABASAUTI_OK&&stream.sample_rate==rate&&stream.channels==(info.stereo?2u:1u)&&stream.total_frames==total);
 memset(input,0xcc,(size_t)bytes);int16_t pcm[257*2];size_t at=0,n;
 while(at<length){size_t want=length-at;if(want>257)want=257;
  CHECK(maktabasauti_decoder_read(d,pcm,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==want);compare(pcm,&o,at,n,stream.channels);at+=n;}
 if(count<total){
  const size_t targets[]={11,length-257,0};
  for(unsigned k=0;k<3;++k){
   uint64_t actual=999;
   CHECK(maktabasauti_decoder_seek(d,targets[k],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[k]);
   tag(d,(unsigned)song,model);
   CHECK(maktabasauti_decoder_read(d,pcm,257,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==257);
   compare(pcm,&o,targets[k],n,stream.channels);
  }
  CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);
  CHECK(maktabasauti_decoder_read(d,pcm,257,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==257);
  compare(pcm,&o,0,n,stream.channels);
  printf("PASS: SAP-%c public %s prefix=%zu seek/reset\n",info.type,model,length);
 }else{
 CHECK(maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
 const size_t checkpoint=length>=38u?(length-38u)/(10u*rate)*(10u*rate):0;
 const size_t window=length<37u?length:37u;
 const size_t first=length?1u:0u;
 const size_t targets[]={checkpoint+first,checkpoint,first,0,length-window,length-first,length};
 for(unsigned k=0;k<sizeof targets/sizeof targets[0];++k){uint64_t actual=999;
  CHECK(maktabasauti_decoder_seek(d,targets[k],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[k]);tag(d,(unsigned)song,model);
  maktabasauti_result_t r=maktabasauti_decoder_read(d,pcm,37,MAKTABASAUTI_FORMAT_S16,&n);
  size_t want=length-targets[k];if(want>37)want=37;
  CHECK(n==want&&r==(want?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));compare(pcm,&o,targets[k],n,stream.channels);
 }
 CHECK(maktabasauti_decoder_read(d,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
 const size_t resume=length-window<31u?length-window:31u;
 uint64_t actual=999;CHECK(maktabasauti_decoder_seek(d,resume,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==resume);
 actual=999;CHECK(maktabasauti_decoder_seek(d,length+1u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE&&actual==999);
 CHECK(maktabasauti_decoder_read(d,pcm,37,MAKTABASAUTI_FORMAT_S16,&n)==(window?MAKTABASAUTI_OK:MAKTABASAUTI_EOF)&&n==window);compare(pcm,&o,resume,n,stream.channels);
 CHECK(maktabasauti_decoder_reset(d)==MAKTABASAUTI_OK);tag(d,(unsigned)song,model);
 CHECK(maktabasauti_decoder_read(d,pcm,37,MAKTABASAUTI_FORMAT_S16,&n)==(window?MAKTABASAUTI_OK:MAKTABASAUTI_EOF)&&n==window);compare(pcm,&o,0,n,stream.channels);
 if(payload)printf("PASS: SAP-R rate=%lu channels=%u frames=%zu seek/reset/EOF\n",rate,(unsigned)stream.channels,length);
 else printf("PASS: real SAP-%c public %s: song=%ld rate=%lu, %zu exact PCM frames, %llu PLAYER calls, %llu missed deadlines, %llu unfinished services, owned input, registry/tags, seek, reset and EOF; duration_ms=%u declared_eof=1 loop=%u; complete declared TIME, no ASAP waveform claim\n",info.type,model,song,rate,length,(unsigned long long)(info.type=='B'||info.type=='C'?push->intervals:push->continuous_player_calls),(unsigned long long)push->missed_intervals,(unsigned long long)push->abandoned_calls,time.duration_ms,time.loop);
 }
 printf("PASS: public SAP selection=%s\n",selection);
 if(physical)puts("PASS: native reference timing=physical-STIMER; SDK configuration unchanged");
 maktabasauti_decoder_close(d);maktabasauti_registry_destroy(registry);free(input);free(push);free(o.pcm);return 0;
}
