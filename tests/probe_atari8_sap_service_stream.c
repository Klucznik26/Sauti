/* Optional native push/pull equivalence. Default: SAP-D service stack.
 * Append --standard for B/C, continuous D and S, or --frame-restart for B. Both paths use
 * physical STIMER and native CPU/POKEY. This is not an ASAP PCM oracle. */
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
 bool standard=argc>2&&!strcmp(argv[argc-1],"--standard");
 bool restart=argc>2&&!strcmp(argv[argc-1],"--frame-restart");
 bool service=!standard&&!restart;
 if(!service)--argc;
 unsigned flags=service?ATARI8_TIMING_SERVICE_STACK:0;
 CHECK(argc==2||argc==4||(argc==5&&!strcmp(argv[4],"--declared-time")));bool declared=argc==5;int song=-1;unsigned long rate=8000;
 if(argc>=4){char *end;long selected=strtol(argv[2],&end,10);CHECK(!*end&&selected>=-1&&selected<=255);song=(int)selected;
  rate=strtoul(argv[3],&end,10);CHECK(!*end&&rate>=8000&&rate<=192000);}
 FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long bytes=ftell(f);CHECK(bytes>0&&bytes<=1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *input=malloc((size_t)bytes);CHECK(input&&fread(input,1,(size_t)bytes,f)==(size_t)bytes&&!fclose(f));
 Atari8SapbInfo info;CHECK(atari8_sapb_parse(input,(size_t)bytes,&info)==ATARI8_SAPB_OK);
 CHECK(service ? info.type=='D'&&info.has_player : info.type=='B'||
       (standard&&(info.type=='C'||info.type=='S'||(info.type=='D'&&!info.has_player))));
 unsigned selected=song<0?info.default_song:(unsigned)song;CHECK(selected<info.songs);
 uint32_t duration=11000;
 if(declared){CHECK(info.time[selected].status==ATARI8_SAP_TIME_VALID&&info.time[selected].duration_ms<=3600000u);duration=info.time[selected].duration_ms;}
 uint64_t count=(uint64_t)rate*duration/1000u;CHECK(count<=SIZE_MAX/sizeof(int16_t[2]));
 const size_t length=(size_t)count;Output o={calloc(length?length:1,sizeof *o.pcm),0,length};CHECK(o.pcm);
 Atari8Sapb *push=malloc(sizeof *push);CHECK(push);
 CHECK(atari8_sapb_open_model(push,input,(size_t)bytes,song,(uint32_t)rate,capture,&o,!standard,flags|ATARI8_TIMING_STIMER)==ATARI8_SAPB_OK);
 if(declared)CHECK(atari8_sapb_enable_declared_eof(push));
 else{push->machine.limit_output=true;push->machine.output_limit=length;}
 Atari8SapbResult result;
 uint64_t origin=push->machine.master_cycles;
 size_t crossings[2]={0},found=0,largest_block=0;
 /* TIME is bounded at one hour. Derive fallback distances from actual
  * linear producer boundaries, independent of the pull cache. */
 size_t replay[361]={0};
 const size_t spacing=10u*rate;
 do{
  uint64_t before=push->machine.master_cycles;
  size_t prior=o.n;
  result=atari8_sapb_interval(push);
  if(o.n-prior>largest_block)largest_block=o.n-prior;
  for(size_t slot=prior/spacing+1;slot<=o.n/spacing;++slot){
   size_t target=slot*spacing;
   if(o.n-target>65536u)replay[slot]=target-prior;
  }
  /* Record real overshoots, including a handler crossing FASTPLAY.
   * Check one early and one later window without assuming a song layout. */
  if(info.type=='B'&&found<2&&result==ATARI8_SAPB_OK){
   uint64_t boundary=push->next_deadline;
   if(boundary>before&&push->machine.master_cycles>boundary){
    uint64_t frame=(boundary-origin)*rate/push->machine.pcm.clock_hz;
    if(frame>0&&frame+257<count&&(!found||frame>crossings[0]+rate))
     crossings[found++]=(size_t)frame;
   }
  }
 }while(result==ATARI8_SAPB_OK);
 if(result!=ATARI8_SAPB_EOF||o.n!=length){fprintf(stderr,"push result=%u frames=%zu expected=%zu\n",result,o.n,length);exit(1);}
 printf("largest PCM block=%zu frames\n",largest_block);
 /* Overlong services legitimately retain nested frames in this explicit
  * model. Equivalence must cover them, not filter those subsongs out. */
 Atari8SapbStream *pull;CHECK(atari8_sapb_stream_open_model(&pull,input,(size_t)bytes,song,(uint32_t)rate,declared,!standard,flags)==ATARI8_SAPB_OK);
 free(input);int16_t pcm[257][2];size_t offset=0,n;uint64_t reported=UINT64_MAX;
 CHECK(atari8_sapb_stream_length(pull,&reported)==declared);if(declared)CHECK(reported==length);
 while(offset<length){size_t want=length-offset;if(want>257)want=257;
  CHECK(atari8_sapb_stream_read(pull,pcm,want,&n)==ATARI8_SAPB_OK&&n==want&&!memcmp(pcm,o.pcm+offset,n*sizeof pcm[0]));offset+=n;}
 CHECK(atari8_sapb_stream_info(pull)->songs==push->info.songs);
 if(song>=0)CHECK(push->selected_song==(unsigned)song);
 /* Walk backwards before any reset or replay can replace a snapshot.
  * One more frame than the maximum cached tail forces fresh emulation
  * whenever enough of the declared song remains. */
 if(declared&&length){
  size_t end=length/spacing,checked=0,extended=0;
  for(size_t slot=end;slot&&checked<32u;--slot){
   size_t start=slot*spacing;
   if(start==length){++checked;continue;}
   size_t span=length-start;
   if(span>65537u)span=65537u;
   CHECK(atari8_sapb_stream_seek(pull,start)==ATARI8_SAPB_OK);
   CHECK(atari8_sapb_stream_last_seek_replayed(pull)==replay[slot]);
   for(size_t pos=0;pos<span;pos+=n){
    size_t want=span-pos>257?257:span-pos;
    CHECK(atari8_sapb_stream_read(pull,pcm,want,&n)==ATARI8_SAPB_OK&&n==want);
    CHECK(!memcmp(pcm,o.pcm+start+pos,n*sizeof pcm[0]));
   }
   CHECK(atari8_sapb_stream_tell(pull)==start+span);
   extended+=span==65537u;
   ++checked;
  }
  printf("SAP-%c reverse checkpoints=%zu beyond maximum cached tail=%zu\n",
         info.type,checked-(length%spacing==0),extended);
 }
 /* A declared TIME can be empty or shorter than one seek window.
  * Retain the ten-second checkpoint checks when there is room. */
 size_t window=length<37u?length:37u;
 size_t checkpoint=length>window?(length-window-1u)/(10u*rate)*(10u*rate):0;
 if(length){
  const size_t targets[]={checkpoint+(length>window),checkpoint,length>window,0,length-window};
  for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){
   CHECK(atari8_sapb_stream_seek(pull,targets[i])==ATARI8_SAPB_OK&&atari8_sapb_stream_tell(pull)==targets[i]);
   if(!i&&checkpoint)CHECK(atari8_sapb_stream_last_seek_replayed(pull)==1+replay[checkpoint/spacing]);
   CHECK(atari8_sapb_stream_read(pull,pcm,window,&n)==ATARI8_SAPB_OK&&n==window&&!memcmp(pcm,o.pcm+targets[i],n*sizeof pcm[0]));
  }
 }else{
  CHECK(declared&&!push->intervals&&push->machine.master_cycles==origin);
  CHECK(atari8_sapb_interval(push)==ATARI8_SAPB_EOF&&!push->intervals);
  CHECK(atari8_sapb_stream_read(pull,pcm,1,&n)==ATARI8_SAPB_EOF&&!n);
 }
 if(!service&&checkpoint){
  printf("checkpoint replay=%zu frames\n",replay[checkpoint/spacing]);
  /* Read beyond the cached unread tail into newly emulated audio. */
  size_t span=rate/20u;
  if(span>length-checkpoint)span=length-checkpoint;
  CHECK(atari8_sapb_stream_seek(pull,checkpoint)==ATARI8_SAPB_OK);
  CHECK(atari8_sapb_stream_last_seek_replayed(pull)==replay[checkpoint/spacing]);
  for(size_t pos=0;pos<span;pos+=n){
   size_t want=span-pos>257?257:span-pos;
   CHECK(atari8_sapb_stream_read(pull,pcm,want,&n)==ATARI8_SAPB_OK&&n==want);
   CHECK(!memcmp(pcm,o.pcm+checkpoint+pos,n*sizeof pcm[0]));
  }
  for(size_t i=found;i>0;--i){
   size_t pos=crossings[i-1]-1;
   CHECK(atari8_sapb_stream_seek(pull,pos)==ATARI8_SAPB_OK);
   CHECK(atari8_sapb_stream_read(pull,pcm,257,&n)==ATARI8_SAPB_OK&&n==257);
   CHECK(!memcmp(pcm,o.pcm+pos,n*sizeof pcm[0]));
  }
  printf("SAP-%c %s: overshoot windows=%zu at %zu,%zu cached samples=%zu\n",
         info.type,standard?"standard":"frame-restart",found,crossings[0],crossings[1],span);
 }
 if(declared){
  if(length){
   CHECK(atari8_sapb_stream_seek(pull,length-1u)==ATARI8_SAPB_OK);
   CHECK(atari8_sapb_stream_read(pull,pcm,37,&n)==ATARI8_SAPB_EOF&&n==1&&!memcmp(pcm,o.pcm+length-1u,sizeof pcm[0]));
   CHECK(atari8_sapb_stream_read(pull,pcm,37,&n)==ATARI8_SAPB_EOF&&!n);
  }
  CHECK(atari8_sapb_stream_seek(pull,length)==ATARI8_SAPB_OK&&atari8_sapb_stream_tell(pull)==length);
  CHECK(atari8_sapb_stream_read(pull,pcm,1,&n)==ATARI8_SAPB_EOF&&!n);
  CHECK(atari8_sapb_stream_seek(pull,length-window)==ATARI8_SAPB_OK);
  CHECK(atari8_sapb_stream_seek(pull,length+1u)==ATARI8_SAPB_BAD_FORMAT&&atari8_sapb_stream_tell(pull)==length-window);
  if(window)CHECK(atari8_sapb_stream_read(pull,pcm,window,&n)==ATARI8_SAPB_OK&&n==window&&!memcmp(pcm,o.pcm+length-window,n*sizeof pcm[0]));
  CHECK(atari8_sapb_stream_seek(pull,0)==ATARI8_SAPB_OK);
  if(window)CHECK(atari8_sapb_stream_read(pull,pcm,window,&n)==ATARI8_SAPB_OK&&n==window&&!memcmp(pcm,o.pcm,n*sizeof pcm[0]));
  else CHECK(atari8_sapb_stream_read(pull,pcm,37,&n)==ATARI8_SAPB_EOF&&!n);
 }
 printf("PASS: real SAP-%c diagnostic buffered service: song=%u rate=%lu, %zu exact PCM frames, %llu PLAYER calls, %llu missed deadlines, %llu unfinished services, copied input, seek and reset, checkpoint=%zu; duration_ms=%u declared_eof=%u loop=%u; %s, no ASAP waveform claim\n",info.type,push->selected_song,rate,length,(unsigned long long)(info.type=='B'||info.type=='C'?push->intervals:push->continuous_player_calls),(unsigned long long)push->missed_intervals,(unsigned long long)push->abandoned_calls,checkpoint,duration,declared,push->info.time[selected].loop,declared?"complete declared TIME":"11-second native prefix");
 atari8_sapb_stream_close(pull);free(push);free(o.pcm);return 0;
}
