/* Functional witness for authored SAPIRQ1 guests; no reference IRQ feeds CPU.
 * Own PCM is compared with/without observation, not to an external renderer. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include "../src/decoders/retro/atari8/atari8_sapb_stream.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while(0)
enum { FRAMES=4800 };
typedef struct { uint64_t hash,frames,nonzero;int16_t (*pcm)[2]; } Audio;
typedef struct { unsigned entries,returns,rti;uint16_t loop;uint64_t entry_cycle,return_cycle; } Trace;
static void audio(void *context,const int16_t pcm[2])
{Audio *a=context;CHECK(a->frames<FRAMES);memcpy(a->pcm[a->frames],pcm,sizeof a->pcm[0]);for(unsigned i=0;i<2;++i){a->hash^=(uint16_t)pcm[i];a->hash*=UINT64_C(1099511628211);}a->nonzero+=pcm[0]!=0||pcm[1]!=0;++a->frames;}
static void observe(void *context,const Atari8Trace *t)
{
    Trace *s=context;
    if(t->pc==0x2200){
        CHECK(!s->entries++&&t->sp==0xfc&&t->a==0x5a&&t->x==0x33&&t->y==0xcc);
        CHECK((t->p&0x3cu)==0x24u);s->entry_cycle=t->cycle;
    }
    if(t->pc>=0x2200&&t->pc<0x2300&&t->opcode==0x40){
        CHECK(s->entries==1&&!s->rti++&&t->sp==0xfc);
        CHECK(t->a==0x5a&&t->x==0x33&&t->y==0xcc);
    }
    if(s->rti&&!s->returns&&t->pc==s->loop){
        CHECK(t->sp==0xff&&t->p==0x20&&t->a==0x5a&&t->x==0x33&&t->y==0xcc);
        ++s->returns;s->return_cycle=t->cycle;
    }
}
int main(int argc,char **argv)
{
    CHECK(argc==3&&strlen(argv[2])==1&&strchr("0124",argv[2][0]));
    unsigned mask=(unsigned)(argv[2][0]-'0'),expected=mask?1u:0u;
    FILE *f=fopen(argv[1],"rb");CHECK(f&&!fseek(f,0,SEEK_END));long size=ftell(f);
    CHECK(size>0&&size<65536&&!fseek(f,0,SEEK_SET));uint8_t *input=malloc((size_t)size);
    CHECK(input&&fread(input,1,(size_t)size,f)==(size_t)size&&!fclose(f));
    Atari8SapbInfo info;CHECK(atari8_sapb_parse(input,(size_t)size,&info)==ATARI8_SAPB_OK&&info.type=='D'&&!info.has_player);
    int16_t frames[2][FRAMES][2];
    Audio outputs[2]={{UINT64_C(14695981039346656037),0,0,frames[0]},{UINT64_C(14695981039346656037),0,0,frames[1]}};
    Trace trace={0};uint8_t final[2][8];
    for(unsigned observed=0;observed<2;++observed){
        Atari8Sapb *s=calloc(1,sizeof *s);CHECK(s);
        CHECK(atari8_sapb_open(s,input,(size_t)size,0,48000,audio,&outputs[observed])==ATARI8_SAPB_OK);
        CHECK(atari8_sapb_enable_declared_eof(s));
        CHECK(s->machine.master_cycles==0&&!memcmp(s->machine.ram+0x30f0,"SAPIRQ1\0",8));
        trace.loop=(uint16_t)(s->machine.ram[0x30f8]|(unsigned)s->machine.ram[0x30f9]<<8);
        if(observed){s->machine.observe_instruction=observe;s->machine.observer_context=&trace;}
        Atari8SapbResult result;
        do{result=atari8_sapb_interval(s);}while(result==ATARI8_SAPB_OK);
        CHECK(result==ATARI8_SAPB_EOF&&outputs[observed].frames==FRAMES);
        memcpy(final[observed],s->machine.ram+0x3000,8);
        CHECK(final[observed][0]==expected&&s->machine.cpu.sp==0xff);
        CHECK(s->machine.cpu.a==0x5a&&s->machine.cpu.x==0x33&&s->machine.cpu.y==0xcc&&s->machine.cpu.p==0x20);
        if(expected){
            CHECK(final[observed][1]==0x20);
            CHECK((unsigned)(final[observed][2]|(unsigned)final[observed][3]<<8)==trace.loop);
            CHECK(final[observed][4]==0x5a&&final[observed][5]==0x33&&final[observed][6]==0xcc);
            CHECK((final[observed][7]&mask)==0);
        }else for(unsigned i=0;i<8;++i)CHECK(!final[observed][i]);
        free(s);
    }
    CHECK(trace.entries==expected&&trace.rti==expected&&trace.returns==expected);
    CHECK(outputs[0].hash==outputs[1].hash&&!memcmp(frames[0],frames[1],sizeof frames[0])&&!memcmp(final[0],final[1],8));
    CHECK((outputs[0].nonzero>0)==(expected>0));
    Atari8SapbStream *stream=NULL;
    CHECK(atari8_sapb_stream_open(&stream,input,(size_t)size,0,48000,true,false)==ATARI8_SAPB_OK);
    uint64_t length=0;CHECK(atari8_sapb_stream_length(stream,&length)&&length==FRAMES);
    int16_t pcm[37][2];size_t offset=0,n;
    while(offset<FRAMES){size_t want=FRAMES-offset;if(want>37)want=37;
        CHECK(atari8_sapb_stream_read(stream,pcm,want,&n)==ATARI8_SAPB_OK&&n==want&&!memcmp(pcm,frames[0]+offset,n*sizeof pcm[0]));offset+=n;}
    CHECK(atari8_sapb_stream_read(stream,pcm,1,&n)==ATARI8_SAPB_EOF&&!n);
    static const unsigned targets[]={1,FRAMES-37,0,FRAMES-37};
    for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){
        CHECK(atari8_sapb_stream_seek(stream,targets[i])==ATARI8_SAPB_OK&&atari8_sapb_stream_tell(stream)==targets[i]);
        CHECK(atari8_sapb_stream_read(stream,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,frames[0]+targets[i],sizeof pcm));
    }
    CHECK(atari8_sapb_stream_seek(stream,FRAMES-37)==ATARI8_SAPB_OK);
    CHECK(atari8_sapb_stream_seek(stream,FRAMES+1)==ATARI8_SAPB_BAD_FORMAT&&atari8_sapb_stream_tell(stream)==FRAMES-37);
    CHECK(atari8_sapb_stream_read(stream,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,frames[0]+FRAMES-37,sizeof pcm));
    CHECK(atari8_sapb_stream_seek(stream,FRAMES)==ATARI8_SAPB_OK);
    CHECK(atari8_sapb_stream_read(stream,pcm,1,&n)==ATARI8_SAPB_EOF&&!n);
    CHECK(atari8_sapb_stream_seek(stream,0)==ATARI8_SAPB_OK);
    CHECK(atari8_sapb_stream_read(stream,pcm,37,&n)==ATARI8_SAPB_OK&&n==37&&!memcmp(pcm,frames[0],sizeof pcm));
    atari8_sapb_stream_close(stream);
    printf("{\"handlers\":%u,\"rti\":%u,\"returns\":%u,\"entry_cycle\":%" PRIu64 ",\"return_cycle\":%" PRIu64 ",\"frames\":%" PRIu64 ",\"nonzero_frames\":%" PRIu64 ",\"pcm_hash\":\"%016" PRIx64 "\",\"observer_pcm_identical\":true,\"stream_seek_reset_EOF\":true}\n",trace.entries,trace.rti,trace.returns,trace.entry_cycle,trace.return_cycle,outputs[0].frames,outputs[0].nonzero,outputs[0].hash);
    free(input);return 0;
}
