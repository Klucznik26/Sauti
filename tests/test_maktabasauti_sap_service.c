/* Explicit public SAP-D service model versus native push execution. */
#include "maktabasauti/maktabasauti_codec.h"
#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
extern const maktabasauti_codec_t maktabasauti_sap_desc;
typedef struct {int16_t (*pcm)[2];size_t n,length;} Output;
static void capture(void *context,const int16_t pcm[2])
{Output *o=context;CHECK(o->n<o->length);memcpy(o->pcm[o->n++],pcm,sizeof o->pcm[0]);}
static size_t fixture(uint8_t *p,char type,bool player,bool ntsc,bool stereo,unsigned ms)
{
 int n=snprintf((char *)p,512,"SAP\r\nTYPE %c\r\n%s%s%s%s%sSONGS 2\r\nDEFSONG 1\r\nTIME 00:%02u.%03u\r\nTIME 00:%02u.%03u LOOP\r\n",
  type,type=='C'?"MUSIC 2000\r\n":"INIT 2000\r\n",player?"PLAYER 2100\r\n":"",
  ntsc?"NTSC\r\n":"",stereo?"STEREO\r\n":"","FASTPLAY 2\r\n",ms/1000u,ms%1000u,ms/1000u,ms%1000u);CHECK(n>0&&n<256);
 uint8_t *q=p+n;
 const uint8_t init[]={0x85,0x80,0xa9,0x5c,0xa2,0x3a,0xa0,0x55,0xd8,0x18,0x58,0x4c,8,0x20};
 const uint8_t body[]={8,0x68,0x29,4,0x49,0x1f,0x45,0x80,0x29,0x1f,0x09,0x10,0x8d,1,0xd2,0x8d,0x11,0xd2,0xf8,0x38,0xa9,0x99,0xa2,0x88,0xa0,0x77,0x60};
 const uint8_t seg1[]={0xff,0xff,0,0x20,(uint8_t)(sizeof init-1u),0x20},seg2[]={0,0x21,(uint8_t)(sizeof body-1u),0x21};
 memcpy(q,seg1,sizeof seg1);q+=sizeof seg1;memcpy(q,init,sizeof init);q+=sizeof init;
 memcpy(q,seg2,sizeof seg2);q+=sizeof seg2;memcpy(q,body,sizeof body);q+=sizeof body;return (size_t)(q-p);
}
static void tag(maktabasauti_decoder_t *d)
{
 char text[24];size_t needed;
 CHECK(maktabasauti_decoder_get_tag(d,"SAP.SCHEDULER.SELECTED",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"service-stack"));
 CHECK(maktabasauti_decoder_get_tag(d,"sap.subsong.selected",text,sizeof text,&needed)==MAKTABASAUTI_OK&&!strcmp(text,"1"));
}
static unsigned cases;static uint64_t frames;
static void playback(bool ntsc,bool stereo,unsigned rate,unsigned ms,bool repeat,unsigned selection)
{
 uint8_t input[512];size_t size=fixture(input,'D',true,ntsc,stereo,ms),length=(uint64_t)rate*ms/1000u;
 Output o={calloc(length,sizeof *o.pcm),0,length};CHECK(o.pcm);
 Atari8Sapb *push=malloc(sizeof *push);CHECK(push);
 CHECK(atari8_sapb_open_model(push,input,size,1,rate,capture,&o,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK&&atari8_sapb_enable_declared_eof(push));
 Atari8SapbResult result;do{result=atari8_sapb_interval(push);}while(result==ATARI8_SAPB_OK);
 CHECK(result==ATARI8_SAPB_EOF&&o.n==length);free(push);
 maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,&maktabasauti_sap_desc)==MAKTABASAUTI_OK);
 char rate_text[16];snprintf(rate_text,sizeof rate_text,"%u",rate);
 maktabasauti_option_t options[]={{"sample_rate",rate_text},{"loop",repeat?"on":"off"},
  {"sap.scheduler",selection==1?"AuTo":selection==2?"FoRmAt":"SeRvIcE-StAcK"}};
 maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
 params.registry=registry;params.options=options;params.option_count=selection==3?2:3;
 CHECK(maktabasauti_io_from_memory(input,size,NULL,&params.io)==MAKTABASAUTI_OK);
 maktabasauti_decoder_t *decoder=NULL;CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);tag(decoder);
 maktabasauti_stream_info_t info={0};info.struct_size=sizeof info;
 CHECK(maktabasauti_decoder_get_info(decoder,&info)==MAKTABASAUTI_OK&&info.channels==(stereo?2u:1u)&&info.total_frames==(repeat?MAKTABASAUTI_UNKNOWN_LENGTH:length));
 memset(input,0xcc,sizeof input);int16_t pcm[37*2];size_t at=0,n,limit=repeat?length*2u+37u:length;
 while(at<limit){size_t want=limit-at;if(want>37)want=37;
  CHECK(maktabasauti_decoder_read(decoder,pcm,want,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==want);
  for(size_t j=0;j<n;++j)for(unsigned ch=0;ch<info.channels;++ch)CHECK(pcm[j*info.channels+ch]==o.pcm[(at+j)%length][ch]);
  at+=n;
 }
 if(!repeat)CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_EOF&&!n);
 size_t targets[]={0,1,length/2,length-1,length};
 for(unsigned k=0;k<sizeof targets/sizeof targets[0];++k){uint64_t actual=999;
  CHECK(maktabasauti_decoder_seek(decoder,targets[k],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[k]);tag(decoder);
  maktabasauti_result_t r=maktabasauti_decoder_read(decoder,pcm,37,MAKTABASAUTI_FORMAT_S16,&n);
  size_t count=repeat?37:length-targets[k];if(count>37)count=37;
  CHECK(n==count&&r==(count?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));
  for(size_t j=0;j<n;++j)for(unsigned ch=0;ch<info.channels;++ch)CHECK(pcm[j*info.channels+ch]==o.pcm[(targets[k]+j)%length][ch]);
 }
 uint64_t actual=999;CHECK(maktabasauti_decoder_seek(decoder,31,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
 actual=999;CHECK(maktabasauti_decoder_seek(decoder,repeat?UINT64_MAX:length+1u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE&&actual==999);
 CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==1&&pcm[0]==o.pcm[31][0]);
 if(ms>10000){CHECK(maktabasauti_decoder_seek(decoder,10u*rate+1u,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);
  CHECK(maktabasauti_decoder_read(decoder,pcm,37,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==37);
  for(size_t j=0;j<n;++j)for(unsigned ch=0;ch<info.channels;++ch)CHECK(pcm[j*info.channels+ch]==o.pcm[10u*rate+1u+j][ch]);}
 CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);tag(decoder);
 CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==1&&pcm[0]==o.pcm[0][0]);
 maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);free(o.pcm);++cases;frames+=length;
}
typedef struct {const uint8_t *data;size_t size;unsigned calls,fail,live;} Host;
static void *MAKTABASAUTI_CALL allocate(void *context,size_t n)
{Host *h=context;if(++h->calls==h->fail)return NULL;void *p=malloc(n);if(p)++h->live;return p;}
static void *MAKTABASAUTI_CALL resize(void *context,void *pointer,size_t n)
{Host *h=context;if(++h->calls==h->fail)return NULL;bool fresh=!pointer;void *p=realloc(pointer,n);if(p&&fresh)++h->live;return p;}
static void MAKTABASAUTI_CALL release(void *context,void *p)
{Host *h=context;CHECK(p&&h->live);--h->live;free(p);}
static maktabasauti_result_t MAKTABASAUTI_CALL map(void *context,maktabasauti_reader_t *reader,const uint8_t **data,size_t *size)
{Host *h=context;(void)reader;*data=h->data;*size=h->size;return MAKTABASAUTI_OK;}
static const char *MAKTABASAUTI_CALL option(void *context,const char *key)
{(void)context;return !strcmp(key,"sap.scheduler")?"service-stack":!strcmp(key,"sample_rate")?"8000":NULL;}
static const char *MAKTABASAUTI_CALL auto_option(void *context,const char *key)
{return !strcmp(key,"sap.scheduler")?"auto":!strcmp(key,"sap.preflight_limit_ms")?"40":option(context,key);}
static const char *MAKTABASAUTI_CALL short_auto_option(void *context,const char *key)
{return !strcmp(key,"sap.preflight_limit_ms")?"39":auto_option(context,key);}
static const char *MAKTABASAUTI_CALL default_option(void *context,const char *key)
{(void)context;return !strcmp(key,"sample_rate")?"8000":!strcmp(key,"sap.preflight_limit_ms")?"0":NULL;}
static const char *MAKTABASAUTI_CALL format_option(void *context,const char *key)
{return !strcmp(key,"sap.scheduler")?"FoRmAt":default_option(context,key);}
static const char *MAKTABASAUTI_CALL standard_option(void *context,const char *key)
{return !strcmp(key,"sap.scheduler")?"standard":default_option(context,key);}
static void format_guards(void)
{
 uint8_t input[512];Host h={0};h.data=input;
 maktabasauti_host_t host={0};host.struct_size=sizeof host;host.user=&h;host.alloc=allocate;host.realloc=resize;host.free=release;host.map=map;
 const maktabasauti_codec_t *codec=&maktabasauti_sap_desc;maktabasauti_stream_info_t info;void *state=NULL;
 for(unsigned selection=0;selection<2;++selection){
  host.option=selection?format_option:default_option;
  h.size=fixture(input,'D',true,false,false,40);h.calls=0;
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&h.calls==5);
  char model[24];size_t needed;
  CHECK(codec->get_tag(state,"sap.scheduler.selected",model,sizeof model,&needed)==MAKTABASAUTI_OK&&!strcmp(model,"service-stack"));
  codec->close(state);state=NULL;CHECK(!h.live);
  for(unsigned fail=1;fail<=5;++fail){h.calls=0;h.fail=fail;CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&!h.live);}h.fail=0;
  int16_t pcm[37];size_t count;
  h.size=fixture(input,'D',true,false,false,0);
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&!info.total_frames);
  CHECK(codec->read(state,pcm,1,&count)==MAKTABASAUTI_EOF&&!count);
  CHECK(codec->reset(state)==MAKTABASAUTI_OK);
  CHECK(codec->read(state,pcm,1,&count)==MAKTABASAUTI_EOF&&!count);
  codec->close(state);state=NULL;CHECK(!h.live);
  h.size=fixture(input,'D',true,false,false,40);
  /* Unknown TIME stays playable, unlike bounded offline auto. */
  for(unsigned k=0;k<2;++k){char *at=strstr((char *)input,"TIME ");CHECK(at);char *end=strstr(at,"\r\n");CHECK(end);size_t pos=(size_t)(at-(char *)input),size=(size_t)(end+2-at);memmove(input+pos,input+pos+size,h.size-pos-size);h.size-=size;}
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
  CHECK(codec->read(state,pcm,37,&count)==MAKTABASAUTI_OK&&count==37);
  CHECK(codec->reset(state)==MAKTABASAUTI_OK);codec->close(state);state=NULL;CHECK(!h.live);
  /* No CPU preflight at open; actual runtime JAM remains a read error. */
  h.size=fixture(input,'D',true,false,false,40);const uint8_t pattern[]={8,0x68,0x29,4};bool found=false;
  for(size_t i=0;i+sizeof pattern<=h.size;++i)if(!memcmp(input+i,pattern,sizeof pattern)){input[i]=2;found=true;break;}
  CHECK(found&&codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
  CHECK(codec->read(state,pcm,1,&count)==MAKTABASAUTI_E_CORRUPT_DATA&&!count);codec->close(state);state=NULL;CHECK(!h.live);
 }
 /* Explicit standard remains the legacy register-snapshot model. */
 host.option=standard_option;h.size=fixture(input,'D',true,false,false,40);
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
 char model[24];size_t needed;CHECK(codec->get_tag(state,"sap.scheduler.selected",model,sizeof model,&needed)==MAKTABASAUTI_OK&&!strcmp(model,"standard"));
 int16_t expected[320][2],pcm[320];Output o={expected,0,320};Atari8Sapb *push=malloc(sizeof *push);CHECK(push);
 CHECK(atari8_sapb_open_mode(push,input,h.size,1,8000,capture,&o,false)==ATARI8_SAPB_OK&&atari8_sapb_enable_declared_eof(push));
 Atari8SapbResult r;do{r=atari8_sapb_interval(push);}while(r==ATARI8_SAPB_OK);CHECK(r==ATARI8_SAPB_EOF&&o.n==320);
 size_t count;CHECK(codec->read(state,pcm,320,&count)==MAKTABASAUTI_OK&&count==320);
 for(size_t i=0;i<count;++i)CHECK(pcm[i]==expected[i][0]);
 free(push);codec->close(state);CHECK(!h.live);
 puts("PASS: default/format D: no disposable preflight, five allocation failures, zero/unknown TIME, runtime JAM and explicit standard PCM compatibility");
}
static void auto_guards(void)
{
 uint8_t input[512];Host h={0};h.data=input;h.size=fixture(input,'D',true,false,false,40);
 maktabasauti_host_t host={0};host.struct_size=sizeof host;host.user=&h;host.alloc=allocate;host.realloc=resize;host.free=release;host.map=map;host.option=auto_option;
 const maktabasauti_codec_t *codec=&maktabasauti_sap_desc;maktabasauti_stream_info_t info;void *state=NULL;
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);unsigned calls=h.calls;
 codec->close(state);state=NULL;CHECK(!h.live&&calls>5);
 for(unsigned fail=1;fail<=calls;++fail){h.calls=0;h.fail=fail;
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&!h.live);}
 h.fail=0;host.option=short_auto_option;
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state&&!h.live);
 host.option=auto_option;
 /* PLAYER JAM must remain a preflight error; no legacy fallback hides it. */
 const uint8_t pattern[]={8,0x68,0x29,4,0x49,0x1f};bool found=false;
 for(size_t i=0;i+sizeof pattern<=h.size;++i)if(!memcmp(input+i,pattern,sizeof pattern)){input[i]=2;found=true;break;}
 CHECK(found&&codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!h.live);
 h.size=fixture(input,'D',true,false,false,40);found=false;
 const uint8_t late[]={0xe6,0x81,0xa5,0x81,0xc9,3,0xd0,1,2,0x60};
 for(size_t i=0;i+sizeof late<=h.size;++i)if(!memcmp(input+i,pattern,sizeof pattern)){memcpy(input+i,late,sizeof late);found=true;break;}
 CHECK(found&&codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!h.live);
 h.size=fixture(input,'D',true,false,false,40);
 Atari8SapbInfo parsed;CHECK(atari8_sapb_parse(input,h.size,&parsed)==ATARI8_SAPB_OK);
 input[parsed.binary_offset+6]=2; /* INIT JAM after the first returning service. */
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_CORRUPT_DATA&&!state&&!h.live);
 h.size=fixture(input,'D',true,false,false,0);
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&!info.total_frames);
 int16_t pcm[2];size_t produced=999;
 CHECK(codec->read(state,pcm,1,&produced)==MAKTABASAUTI_EOF&&!produced);codec->close(state);state=NULL;CHECK(!h.live);
 h.size=fixture(input,'D',true,false,false,40);
 for(unsigned k=0;k<2;++k){char *at=strstr((char *)input,"TIME ");CHECK(at);char *end=strstr(at,"\r\n");CHECK(end);size_t pos=(size_t)(at-(char *)input),size=(size_t)(end+2-at);memmove(input+pos,input+pos+size,h.size-pos-size);h.size-=size;}
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state&&!h.live);
 puts("PASS: auto D service guards: TIME ceiling/zero/unknown, every open allocation failure, PLAYER/late PLAYER/INIT JAM without fallback");
}
static void guards(void)
{
 uint8_t input[512];Host h={0};h.data=input;h.size=fixture(input,'D',true,false,false,40);
 maktabasauti_host_t host={0};host.struct_size=sizeof host;host.user=&h;host.alloc=allocate;host.realloc=resize;host.free=release;host.map=map;host.option=option;
 const maktabasauti_codec_t *codec=&maktabasauti_sap_desc;maktabasauti_stream_info_t info;void *state=NULL;
 for(unsigned fail=1;fail<=5;++fail){h.calls=0;h.fail=fail;CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&!h.live);}
 h.calls=h.fail=0;CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&h.calls==5);
 int16_t reference[320][2];Output o={reference,0,320};Atari8Sapb *push=malloc(sizeof *push);CHECK(push);
 CHECK(atari8_sapb_open_model(push,input,h.size,1,8000,capture,&o,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK&&atari8_sapb_enable_declared_eof(push));
 Atari8SapbResult result;do{result=atari8_sapb_interval(push);}while(result==ATARI8_SAPB_OK);
 CHECK(result==ATARI8_SAPB_EOF&&o.n==320);free(push);
 int16_t pcm[37];size_t n;CHECK(codec->read(state,pcm,37,&n)==MAKTABASAUTI_OK&&n==37);
 for(size_t j=0;j<n;++j)CHECK(pcm[j]==reference[j][0]);
 h.fail=h.calls+1;uint64_t actual=999;CHECK(codec->seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_NO_MEMORY&&actual==999);
 h.fail=0;CHECK(codec->read(state,pcm,37,&n)==MAKTABASAUTI_OK&&n==37);
 for(size_t j=0;j<n;++j)CHECK(pcm[j]==reference[37u+j][0]);
 CHECK(codec->reset(state)==MAKTABASAUTI_OK&&codec->read(state,pcm,37,&n)==MAKTABASAUTI_OK&&n==37);
 for(size_t j=0;j<n;++j)CHECK(pcm[j]==reference[j][0]);
 codec->close(state);state=NULL;CHECK(!h.live);
 h.size=fixture(input,'D',true,false,false,0);
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==0);
 CHECK(codec->read(state,pcm,1,&n)==MAKTABASAUTI_EOF&&!n&&codec->reset(state)==MAKTABASAUTI_OK);
 codec->close(state);state=NULL;CHECK(!h.live);
 h.size=fixture(input,'D',true,false,false,40);
 const char *line="TIME 00:00.040";
 for(unsigned k=0;k<2;++k){char *at=strstr((char *)input,line);CHECK(at);char *end=strstr(at,"\r\n");CHECK(end);end+=2;size_t remove=(size_t)(end-at);memmove(at,end,h.size-(size_t)(end-(char *)input));h.size-=remove;}
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
 CHECK(codec->read(state,pcm,1,&n)==MAKTABASAUTI_OK&&n==1&&codec->reset(state)==MAKTABASAUTI_OK);
 codec->close(state);state=NULL;CHECK(!h.live);
 const char types[]={'B','C','S','D'};
 for(unsigned i=0;i<sizeof types;++i){h.size=fixture(input,types[i],types[i]!='D',false,false,40);
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state&&!h.live);}
 const char *header="SAP\r\nTYPE R\r\n\r\n";h.size=strlen(header);memcpy(input,header,h.size);memset(input+h.size,0,9);h.size+=9;
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!state&&!h.live);
 Atari8SapStream *guard=(void *)1;
 CHECK(atari8_sap_stream_open_model(&guard,input,h.size,0,8000,true,true,8)==ATARI8_SAPB_UNSUPPORTED&&!guard);
 h.size=fixture(input,'D',true,false,false,40);
 CHECK(atari8_sap_stream_open_model(&guard,input,h.size,0,8000,true,false,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_UNSUPPORTED&&!guard);
 puts("PASS: public service-stack guards: D+PLAYER only, invalid model flags, five open allocation failures and allocation-failed seek and reset recovery");
}
int main(void)
{
 guards();auto_guards();format_guards();const unsigned rates[]={8000,44100,48000,192000};
 for(unsigned selection=0;selection<4;++selection){
  for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned stereo=0;stereo<2;++stereo)for(unsigned r=0;r<4;++r)for(unsigned repeat=0;repeat<2;++repeat)
   playback(ntsc!=0,stereo!=0,rates[r],40,repeat!=0,selection);
  playback(false,false,8000,10040,false,selection);playback(true,true,48000,10040,false,selection);
 }
 printf("PASS: public SAP-D service-stack: %u configurations, %llu push-reference PCM frames; PAL/NTSC, mono/stereo, inherited I/flags, owned input, registry/tags, subsong, reset/seek/EOF and whole-song repeat\n",cases,(unsigned long long)frames);
 return 0;
}
