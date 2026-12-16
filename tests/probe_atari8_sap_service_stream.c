/* Optional real-file push/pull equivalence for the explicit SAP-D service
 * model. Both use native CPU/POKEY; this is not an ASAP PCM oracle. */
#include "../src/decoders/retro/atari8/atari8_sapb_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {int16_t (*pcm)[2];size_t n,limit;} Output;
static void capture(void *context,const int16_t pcm[2])
{Output *o=context;CHECK(o->n<o->limit);memcpy(o->pcm[o->n++],pcm,sizeof o->pcm[0]);}
int main(int argc,char **argv)
{
 CHECK(argc==2);FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long bytes=ftell(f);CHECK(bytes>0&&bytes<=1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *input=malloc((size_t)bytes);CHECK(input&&fread(input,1,(size_t)bytes,f)==(size_t)bytes&&!fclose(f));
 const size_t length=88000;Output o={calloc(length,sizeof *o.pcm),0,length};CHECK(o.pcm);
 Atari8Sapb *push=malloc(sizeof *push);CHECK(push);
 CHECK(atari8_sapb_open_model(push,input,(size_t)bytes,-1,8000,capture,&o,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
 push->machine.limit_output=true;push->machine.output_limit=length;Atari8SapbResult result;
 do{result=atari8_sapb_interval(push);}while(result==ATARI8_SAPB_OK);
 CHECK(result==ATARI8_SAPB_EOF&&o.n==length&&!push->missed_intervals&&!push->abandoned_calls);
 Atari8SapbStream *pull;CHECK(atari8_sapb_stream_open_model(&pull,input,(size_t)bytes,-1,8000,false,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
 free(input);int16_t pcm[257][2];size_t offset=0,n;
 while(offset<length){size_t want=length-offset;if(want>257)want=257;
  CHECK(atari8_sapb_stream_read(pull,pcm,want,&n)==ATARI8_SAPB_OK&&n==want&&!memcmp(pcm,o.pcm+offset,n*sizeof pcm[0]));offset+=n;}
 const size_t targets[]={80001,80000,1,0,87963};
 for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){
  CHECK(atari8_sapb_stream_seek(pull,targets[i])==ATARI8_SAPB_OK&&atari8_sapb_stream_tell(pull)==targets[i]);
  if(!i)CHECK(atari8_sapb_stream_last_seek_replayed(pull)==1);
  CHECK(atari8_sapb_stream_read(pull,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,o.pcm+targets[i],n*sizeof pcm[0]));
 }
 printf("PASS: real SAP-D diagnostic buffered service: 88000 exact PCM frames, %llu IRQ-sensitive PLAYER calls, copied input, checkpoint/fresh seek and reset; 11-second native prefix, no ASAP waveform claim\n",(unsigned long long)push->continuous_player_calls);
 atari8_sapb_stream_close(pull);free(push);free(o.pcm);return 0;
}
