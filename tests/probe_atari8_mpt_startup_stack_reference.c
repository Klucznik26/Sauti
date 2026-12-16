/* Original MPT instructions on Sauti CPU vs native physical stack model.
 * Explicit contexts, no independent PCM renderer or whole-dispatch claim. */
#include "../src/decoders/retro/atari8/atari8_mpt_stack_play.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_startup_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {INIT,PLAY,J7,K2,BASS_LO,BASS_HI,COUNT};
static const char *const names[]={"INIT","PLAY","J7","K2","BSFRQL","BSFRQH"};
static unsigned sym[COUNT],cases;static uint64_t comparisons,services;
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static uint8_t *read_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);
    CHECK(n>0&&n<=65536&&!fseek(f,0,SEEK_SET));uint8_t *p=malloc((size_t)n);CHECK(p);
    CHECK(fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static void labels(const char *path)
{
    FILE *f=fopen(path,"r");CHECK(f);char line[256];
    while(fgets(line,sizeof line,f)){
        char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);
        if(n!=2&&n!=3)continue;
        for(unsigned i=0;i<COUNT;++i)if(!strcmp(n==2?b:c,names[i])){
            char *end;unsigned long v=strtoul(n==2?a:b,&end,16);CHECK(!*end&&v>0&&v<65536);sym[i]=(unsigned)v;
        }
    }
    CHECK(!ferror(f)&&!fclose(f));for(unsigned i=0;i<COUNT;++i)CHECK(sym[i]);
}
static void load(Atari8Machine *m,const uint8_t *p,size_t size)
{
    size_t off=0;
    while(off<size){
        CHECK(size-off>=2);if(word(p+off)==65535){off+=2;continue;}
        CHECK(size-off>=4);unsigned first=word(p+off),last=word(p+off+2);off+=4;
        CHECK(last>=first&&last-first+1<=size-off);
        CHECK(atari8_machine_load(m,(uint16_t)first,p+off,last-first+1));off+=last-first+1;
    }
}
static void compare(const Atari8MptStack *s,const Atari8Machine *m)
{
    CHECK(s->sp==m->cpu.sp);
    for(unsigned i=0;i<256;++i){
        if(s->bytes[i]!=m->ram[0x100u+i]){
            fprintf(stderr,"stack case=%u address=%04x native=%02x original=%02x pc=%04x SP=%02x\n",cases,0x100u+i,s->bytes[i],m->ram[0x100u+i],m->cpu.pc,s->sp);exit(1);
        }
        ++comparisons;
    }
}
static void until(Atari8Machine *m,uint16_t pc,uint8_t sp)
{
    for(unsigned i=0;i<100000;++i){
        CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        if(m->cpu.pc==pc&&m->cpu.sp==sp)return;
    }
    CHECK(false);
}
static void run(const uint8_t *code,size_t size,unsigned profile,unsigned prefix,unsigned sp)
{
    uint8_t music[4096];size_t length=mpt_startup_music(music);
    unsigned off=word(music+6)-0x4000u+6u,high=word(music+68)-0x4000u+6u;
    for(unsigned step=0;step<32;step+=2){
        music[off+step+1]=(uint8_t)(sp&7u);music[high+step+1]=(uint8_t)((sp+3u)&7u);
    }
    music[off+32]=(uint8_t)(((sp>>3)&7u)*16u+3u);music[high+32]=music[off+32];
    music[off+35]=0x16; /* Paired bass and filters; upper voices retain 60. */
    Atari8Mpt module;Atari8MptEngine engine;
    CHECK(atari8_mpt_parse(music,length,profile==2?ATARI8_MPT_MD2:ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_open_mode0(&engine,&module,0,100)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,false,false,8000,false,NULL,NULL));
    m->count_only=true;m->sap_continuous=true;load(m,code,size);
    CHECK(atari8_machine_load(m,module.load_address,music+6,length-6));
    Atari8MptStack stack;
    uint8_t initial[256];for(unsigned i=0;i<256;++i)initial[i]=(uint8_t)(i*37u+sp+profile);
    CHECK(atari8_mpt_stack_seed(&stack,initial,(uint8_t)sp));memcpy(m->ram+0x100,initial,256);
    const unsigned commands[]={0,3,2};
    for(unsigned c=0;c<3;++c){
        unsigned command=commands[c];
        CHECK(atari8_mpt_stack_asap_init(&stack,command,(uint16_t)sym[INIT])==ATARI8_MPT_OK);
        m->ram[0x1fe]=0xff;m->ram[0x1ff]=0xd1;m->cpu.sp=0xfd;
        m->cpu.pc=(uint16_t)(sym[PLAY]-3u);m->cpu.a=(uint8_t)command;
        m->cpu.x=command==0?(uint8_t)(module.load_address>>8):command==3?0x20:0;
        m->cpu.y=command==0?(uint8_t)module.load_address:command==3?0xe0:0;
        until(m,0xd200,0xff);compare(&stack,m);
    }
    Atari8MptBassTable bass={m->ram+sym[BASS_LO],m->ram+sym[BASS_HI],256};const uint8_t random[4]={0};
    const uint8_t masks[]={1,2,4,64,128};
    for(unsigned call=0;call<prefix;++call){
        Atari8MptStackContext ctx={(uint16_t)(sym[PLAY]-3u),(uint8_t)(profile==2?6:5),(uint8_t)(profile==1),0,0x20};
        for(unsigned b=0;b<5;++b)if(sp&(1u<<b))ctx.flags|=masks[b];
        ctx.x^=(uint8_t)(sp*13u+call);ctx.y=(uint8_t)(call*29u+sp);
        Atari8MptEngine before=engine;Atari8MptEngineFrame frame;
        CHECK(atari8_mpt_engine_step(&engine,random,&bass,&frame)==ATARI8_MPT_OK);
        stack.sp=(uint8_t)sp;
        CHECK(atari8_mpt_stack_mode0_play(&stack,&ctx,&before,&frame,(uint16_t)sym[PLAY],0xd200)==ATARI8_MPT_OK);
        m->cpu.pc=ctx.pc;m->cpu.a=ctx.a;m->cpu.x=ctx.x;m->cpu.y=ctx.y;m->cpu.p=ctx.flags;m->cpu.sp=(uint8_t)sp;
        CHECK(atari8_machine_sap_service(m,(uint16_t)sym[PLAY]));until(m,ctx.pc,(uint8_t)sp);
        CHECK(m->cpu.a==ctx.a&&m->cpu.x==ctx.x&&m->cpu.y==ctx.y&&m->cpu.p==ctx.flags);
        compare(&stack,m);++services;
    }
    stack.sp=(uint8_t)sp;m->cpu.sp=(uint8_t)sp;
    unsigned command=profile==2?6:5;
    CHECK(atari8_mpt_stack_mode0_sampler_init(&stack,command,(uint16_t)sym[INIT])==ATARI8_MPT_OK);
    m->cpu.pc=(uint16_t)(sym[PLAY]-3u);m->cpu.a=(uint8_t)command;m->cpu.x=profile==1;m->cpu.y=0;
    until(m,(uint16_t)sym[profile==2?K2:J7],stack.sp);compare(&stack,m);
    free(m);++cases;
}
int main(int argc,char **argv)
{
    CHECK(argc==3);size_t size;uint8_t *code=read_file(argv[1],&size);labels(argv[2]);
    const unsigned prefixes[]={0,1,3,5,7};
    for(unsigned profile=0;profile<3;++profile)for(unsigned p=0;p<5;++p)for(unsigned sp=0;sp<256;++sp)
        run(code,size,profile,prefixes[p],sp);
    free(code);printf("PASS: original MPT startup stack: %u cases, %llu preserving PLAYs, %llu byte comparisons; all SP, flag/action/mode variants, INIT vectors, direct INIT5/6; no PCM/dispatcher claim\n",cases,(unsigned long long)services,(unsigned long long)comparisons);return 0;
}
