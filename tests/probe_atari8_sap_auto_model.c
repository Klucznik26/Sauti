/* External corpus acceptance: complete bounded auto preflight, then compare
 * the owned PCM prefix with the explicit instruction-backed D model.
 * This is execution/selection evidence, not independent waveform fidelity. */
#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned number(const char *p,unsigned max)
{unsigned n=0;CHECK(p&&*p);while(*p){unsigned d=(unsigned char)*p++-'0';CHECK(d<10&&d<=max&&n<=(max-d)/10);n=n*10+d;}return n;}
int main(int argc,char **argv)
{
 if(argc!=4){fprintf(stderr,"usage: probe INPUT SONG MAX_MS\n");return 1;}
 unsigned song=number(argv[2],255),max_ms=number(argv[3],3600000);
 FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long bytes=ftell(f);
 CHECK(bytes>0&&bytes<=64*1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *input=malloc((size_t)bytes);CHECK(input&&fread(input,1,(size_t)bytes,f)==(size_t)bytes&&!fclose(f));
 Atari8SapbInfo info;CHECK(atari8_sapb_parse(input,(size_t)bytes,&info)==ATARI8_SAPB_OK&&info.type=='D'&&info.has_player&&song<info.songs);
 Atari8SapStream *automatic=NULL,*explicit=NULL;bool restart=false;
 Atari8SapbResult r=atari8_sap_stream_open_auto(&automatic,input,(size_t)bytes,(int)song,8000,max_ms,&restart);
 if(r!=ATARI8_SAPB_OK){
  CHECK(!automatic&&!restart);
  if(r==ATARI8_SAPB_LIMIT){printf("LIMIT: TIME status=%u duration_ms=%u max_ms=%u\n",(unsigned)info.time[song].status,info.time[song].duration_ms,max_ms);free(input);return 2;}
  bool old=false;Atari8SapbResult legacy=atari8_sapb_select_mode(input,(size_t)bytes,(int)song,8000,max_ms,&old);
  printf("FAIL: auto=%u legacy=%u legacy_restart=%u\n",(unsigned)r,(unsigned)legacy,(unsigned)old);free(input);return 1;
 }
 CHECK(restart&&atari8_sap_stream_info(automatic)->stack_service);
 CHECK(atari8_sap_stream_open_model(&explicit,input,(size_t)bytes,(int)song,8000,true,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
 uint64_t length;CHECK(atari8_sap_stream_length(automatic,&length));
 memset(input,0xcc,(size_t)bytes);int16_t a[37][2],b[37][2];size_t na=999,nb=999;
 Atari8SapbResult ra=atari8_sap_stream_read(automatic,a,37,&na),rb=atari8_sap_stream_read(explicit,b,37,&nb);
 CHECK(ra==rb&&(ra==ATARI8_SAPB_OK||ra==ATARI8_SAPB_EOF)&&na==nb&&na==(length<37?(size_t)length:37)&&!memcmp(a,b,na*sizeof a[0]));
 printf("PASS: auto D service duration_ms=%u frames=%llu prefix=%zu\n",info.time[song].duration_ms,(unsigned long long)length,na);
 atari8_sap_stream_close(automatic);atari8_sap_stream_close(explicit);free(input);return 0;
}
