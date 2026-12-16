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
 CHECK(argc==2||argc==4);int song=-1;unsigned long rate=8000;
 if(argc==4){char *end;long selected=strtol(argv[2],&end,10);CHECK(!*end&&selected>=-1&&selected<=255);song=(int)selected;
  rate=strtoul(argv[3],&end,10);CHECK(!*end&&rate>=8000&&rate<=192000);}
 FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long bytes=ftell(f);CHECK(bytes>0&&bytes<=1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *input=malloc((size_t)bytes);CHECK(input&&fread(input,1,(size_t)bytes,f)==(size_t)bytes&&!fclose(f));
 const size_t length=(size_t)rate*11u;Output o={calloc(length,sizeof *o.pcm),0,length};CHECK(o.pcm);
 Atari8Sapb *push=malloc(sizeof *push);CHECK(push);
 CHECK(atari8_sapb_open_model(push,input,(size_t)bytes,song,(uint32_t)rate,capture,&o,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
 push->machine.limit_output=true;push->machine.output_limit=length;Atari8SapbResult result;
 do{result=atari8_sapb_interval(push);}while(result==ATARI8_SAPB_OK);
 if(result!=ATARI8_SAPB_EOF||o.n!=length){fprintf(stderr,"push result=%u frames=%zu expected=%zu\n",result,o.n,length);exit(1);}
 /* Overlong services legitimately retain nested frames in this explicit
  * model. Equivalence must cover them, not filter those subsongs out. */
 Atari8SapbStream *pull;CHECK(atari8_sapb_stream_open_model(&pull,input,(size_t)bytes,song,(uint32_t)rate,false,true,ATARI8_TIMING_SERVICE_STACK)==ATARI8_SAPB_OK);
 free(input);int16_t pcm[257][2];size_t offset=0,n;
 while(offset<length){size_t want=length-offset;if(want>257)want=257;
  CHECK(atari8_sapb_stream_read(pull,pcm,want,&n)==ATARI8_SAPB_OK&&n==want&&!memcmp(pcm,o.pcm+offset,n*sizeof pcm[0]));offset+=n;}
 CHECK(atari8_sapb_stream_info(pull)->songs==push->info.songs);
 if(song>=0)CHECK(push->selected_song==(unsigned)song);
 const size_t targets[]={10u*rate+1u,10u*rate,1,0,length-37u};
 for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){
  CHECK(atari8_sapb_stream_seek(pull,targets[i])==ATARI8_SAPB_OK&&atari8_sapb_stream_tell(pull)==targets[i]);
  if(!i)CHECK(atari8_sapb_stream_last_seek_replayed(pull)==1);
  CHECK(atari8_sapb_stream_read(pull,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,o.pcm+targets[i],n*sizeof pcm[0]));
 }
 printf("PASS: real SAP-D diagnostic buffered service: song=%u rate=%lu, %zu exact PCM frames, %llu PLAYER calls, %llu missed deadlines, %llu unfinished services, copied input, checkpoint/fresh seek and reset; 11-second native prefix, no ASAP waveform claim\n",push->selected_song,rate,length,(unsigned long long)push->continuous_player_calls,(unsigned long long)push->missed_intervals,(unsigned long long)push->abandoned_calls);
 atari8_sapb_stream_close(pull);free(push);free(o.pcm);return 0;
}
