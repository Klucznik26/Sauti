#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include "../src/decoders/retro/atari8/atari8_sapb_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);return 1;}}while(0)
typedef struct {unsigned outer,inner,rti;uint8_t outer_sp,inner_sp;} Trace;
static void observe(void *context,const Atari8Trace *t){
 Trace *s=context;
 if(t->pc==0x2200){++s->outer;s->outer_sp=t->sp;}
 if(t->pc==0x2400){++s->inner;s->inner_sp=t->sp;}
 if(t->opcode==0x40)++s->rti;
}
typedef struct {unsigned frames,nonzero;int16_t data[4800][2];} Audio;
static void audio(void *context,const int16_t pcm[2]){
 Audio *s=context;if(s->frames>=4800)abort();memcpy(s->data[s->frames++],pcm,4);s->nonzero+=pcm[0]!=0||pcm[1]!=0;
}
int main(int argc,char **argv){
 CHECK(argc==2);FILE *f=fopen(argv[1],"rb");CHECK(f);uint8_t data[65536];size_t size=fread(data,1,sizeof data,f);CHECK(!ferror(f)&&!fclose(f)&&size&&size<sizeof data);
 Audio *a=calloc(2,sizeof *a);CHECK(a);Trace trace={0};uint8_t final[2][16];unsigned pc=0,p=0,sp=0,aa=0,x=0,y=0;
 for(unsigned seen=0;seen<2;++seen){
  Atari8Sapb *s=calloc(1,sizeof *s);CHECK(s);CHECK(atari8_sapb_open(s,data,size,0,48000,audio,&a[seen])==ATARI8_SAPB_OK);CHECK(atari8_sapb_enable_declared_eof(s));
  if(seen){s->machine.observe_instruction=observe;s->machine.observer_context=&trace;}
  Atari8SapbResult r;do{r=atari8_sapb_interval(s);}while(r==ATARI8_SAPB_OK);CHECK(r==ATARI8_SAPB_EOF&&a[seen].frames==4800);
  memcpy(final[seen],s->machine.ram+0x3000,16);pc=s->machine.cpu.pc;p=s->machine.cpu.p;sp=s->machine.cpu.sp;aa=s->machine.cpu.a;x=s->machine.cpu.x;y=s->machine.cpu.y;free(s);
 }
 CHECK(!memcmp(a[0].data,a[1].data,sizeof a[0].data)&&!memcmp(final[0],final[1],16));
 static const uint8_t expected[16]={1,1,1,249,243,160,165,105,150,176,32,0,0,0,0,0};
 CHECK(!memcmp(final[0],expected,16)&&aa==90&&x==51&&y==204&&p==32&&sp==255);
 CHECK(trace.outer==1&&trace.inner==1&&trace.rti==2&&trace.outer_sp==252&&trace.inner_sp==246);
 CHECK(a[0].nonzero&&a[1].nonzero);
 Atari8SapbStream *stream=NULL;
 CHECK(atari8_sapb_stream_open(&stream,data,size,0,48000,true,false)==ATARI8_SAPB_OK);
 uint64_t length=0;CHECK(atari8_sapb_stream_length(stream,&length)&&length==4800);
 int16_t pcm[37][2];size_t offset=0,n;
 while(offset<4800){size_t want=4800-offset;if(want>37)want=37;
  CHECK(atari8_sapb_stream_read(stream,pcm,want,&n)==ATARI8_SAPB_OK&&n==want&&!memcmp(pcm,a[0].data+offset,n*sizeof pcm[0]));offset+=n;
 }
 CHECK(atari8_sapb_stream_read(stream,pcm,1,&n)==ATARI8_SAPB_EOF&&!n);
 static const unsigned targets[]={1,16,32,64,4763,0};
 for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){
  CHECK(atari8_sapb_stream_seek(stream,targets[i])==ATARI8_SAPB_OK);
  CHECK(atari8_sapb_stream_read(stream,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,a[0].data+targets[i],sizeof pcm));
 }
 CHECK(atari8_sapb_stream_seek(stream,4763)==ATARI8_SAPB_OK);
 CHECK(atari8_sapb_stream_seek(stream,4801)==ATARI8_SAPB_BAD_FORMAT&&atari8_sapb_stream_tell(stream)==4763);
 CHECK(atari8_sapb_stream_read(stream,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,a[0].data+4763,sizeof pcm));
 CHECK(atari8_sapb_stream_seek(stream,4800)==ATARI8_SAPB_OK);
 CHECK(atari8_sapb_stream_read(stream,pcm,1,&n)==ATARI8_SAPB_EOF&&!n);
 atari8_sapb_stream_close(stream);

 printf("{\"pc\":%u,\"a\":%u,\"x\":%u,\"y\":%u,\"p\":%u,\"sp\":%u,\"outer\":%u,\"inner\":%u,\"rti\":%u,\"outer_sp\":%u,\"inner_sp\":%u,\"frames\":%u,\"nonzero\":%u,\"observer_PCM_equal\":true,\"ram\":[",pc,aa,x,y,p,sp,trace.outer,trace.inner,trace.rti,trace.outer_sp,trace.inner_sp,a[0].frames,a[0].nonzero);
 for(unsigned i=0;i<16;++i){printf("%s%u",i?",":"",final[0][i]);}
 puts("]}");free(a);return 0;
}
