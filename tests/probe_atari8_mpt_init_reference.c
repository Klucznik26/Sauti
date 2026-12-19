/* Optional original MPT INIT oracle. External player/labels only; no driver
 * bytes are bundled. Relocate its initialization block, not a rewritten CPU. */
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void put(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
static uint8_t image[65536];static unsigned original;
static void load(const char *binary,const char *labels)
{
    FILE *f=fopen(labels,"r");CHECK(f);char line[256];
    while(fgets(line,sizeof line,f)){
        char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);
        if(n==2&&!strcmp(b,"INIT"))original=(unsigned)strtoul(a,NULL,16);
        if(n==3&&!strcmp(c,"INIT"))original=(unsigned)strtoul(b,NULL,16);
    }
    CHECK(!ferror(f)&&!fclose(f)&&original>=16&&original<65000);
    f=fopen(binary,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<131072&&!fseek(f,0,SEEK_SET));
    uint8_t *data=malloc((size_t)n);CHECK(data&&fread(data,1,(size_t)n,f)==(size_t)n&&!fclose(f));
    size_t i=0;while(i<(size_t)n){CHECK((size_t)n-i>=2);unsigned a=word(data+i);i+=2;if(a==65535)continue;
        CHECK((size_t)n-i>=2);unsigned end=word(data+i);i+=2;CHECK(end>=a&&(size_t)n-i>=end+1u-a);
        memcpy(image+a,data+i,end+1u-a);i+=end+1u-a;}
    free(data);CHECK(image[original]==0x8e&&image[original+24]==0xad&&image[original+93]==0xa9&&image[original+139]==0x60);
}
static unsigned length(uint8_t op)
{
    switch(op){case 0x8e:case 0x8c:case 0xad:case 0xae:case 0x8d:case 0xb9:
        case 0x4c:case 0xbd:case 0x9d:case 0xce:case 0x20:return 3;
        case 0x29:case 0x69:case 0xa2:case 0xa9:case 0x90:case 0x10:return 2;
        case 0xa8:case 0x18:case 0xe8:case 0xca:case 0x60:case 0x0a:return 1;
        default:CHECK(false);return 0;}
}
static void relocate(Atari8Machine *m,unsigned target)
{
    memcpy(m->ram,image,sizeof image);memcpy(m->ram+target-16,image+original-16,156);
    for(unsigned i=0;i<140;){
        unsigned n=length(image[original+i]);CHECK(i+n<=140);
        if(n==3){unsigned a=word(image+original+i+1);
            if(a>=original-16&&a<original+140)put(m->ram+target+i+1,a+target-original);}
        i+=n;
    }
    for(unsigned mode=0;mode<3;++mode){
        unsigned a=image[original-16+mode]|(unsigned)image[original-8+mode]<<8;
        a+=target-original;m->ram[target-16+mode]=(uint8_t)a;m->ram[target-8+mode]=(uint8_t)(a>>8);
    }
}
typedef struct {Atari8MptPcmEvent events[9];unsigned count;int16_t pcm[512][2];size_t frames;} Trace;
static void observe(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{Trace *t=user;CHECK(t->count<9);t->events[t->count++]=(Atari8MptPcmEvent){cycle,address,value};}
static void capture(void *user,const int16_t pcm[2])
{Trace *t=user;CHECK(t->frames<512);memcpy(t->pcm[t->frames++],pcm,2*sizeof *pcm);}
static uint64_t frames;static bool refresh;
static void run(unsigned code,unsigned module,unsigned command,bool ntsc,unsigned rate,bool nonlinear,bool pcm,unsigned entry)
{
    Atari8Machine m;Trace trace={0};CHECK(atari8_machine_init(&m,ntsc,false,rate,true,pcm?capture:NULL,&trace));
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m.pcm,rate,1,true));
    m.sap_host_scheduled=refresh;m.count_only=!pcm;m.nonlinear_mix=nonlinear;relocate(&m,code);
    for(unsigned i=0;i<10;++i)m.ram[(uint16_t)(module+448u+i)]=(uint8_t)(17u+i);
    CHECK(atari8_core_write(&m.core,0xd200,7)&&atari8_core_write(&m.core,0xd201,0xaf)&&atari8_core_write(&m.core,0xd20f,3));
    CHECK(atari8_machine_idle(&m,refresh?entry:71u)==ATARI8_MACHINE_OK);trace.frames=0;
    Atari8MptPcm audio;CHECK(atari8_mpt_pcm_seed(&audio,&m.core,&m.pcm,m.master_cycles,nonlinear)==ATARI8_MPT_OK);
    Atari8MptInitFrame plan;CHECK((refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,command,(uint16_t)module,(uint16_t)code,m.master_cycles,&plan)==ATARI8_MPT_OK);
    m.observe_pokey_write=observe;m.observer_context=&trace;m.cpu.a=(uint8_t)command;
    m.cpu.x=(uint8_t)(module>>8);m.cpu.y=(uint8_t)module;
    CHECK(atari8_machine_call(&m,(uint16_t)code,5000)==ATARI8_MACHINE_OK);
    if(command==0)CHECK((m.cpu.p&0x40u)==atari8_mpt_init_overflow((uint16_t)module));
    CHECK(!refresh||m.refresh_stalls>0);
    if(m.master_cycles!=plan.end_cycle){fprintf(stderr,"init=%04X module=%04X command=%u native=%llu cpu=%llu\n",code,module,command,(unsigned long long)plan.end_cycle,(unsigned long long)m.master_cycles);CHECK(false);}
    CHECK(trace.count==9);
    for(unsigned i=0;i<9;++i)CHECK(trace.events[i].cycle==plan.writes[i].cycle&&trace.events[i].address==plan.writes[i].address&&!trace.events[i].value);
    if(pcm){int16_t out[512][2];size_t n=0;CHECK(atari8_mpt_pcm_read(&audio,out,512,&n)==ATARI8_MPT_EOF);
        CHECK(n==trace.frames&&!memcmp(out,trace.pcm,n*sizeof out[0]));
        CHECK(!memcmp(&audio.core,&m.core,sizeof audio.core)&&!memcmp(&audio.pcm,&m.pcm,sizeof audio.pcm));frames+=n;}
}
int main(int argc,char **argv)
{
    CHECK(argc==3);refresh=getenv("MPT_ENGINE_PCM_REFRESH")!=NULL;load(argv[1],argv[2]);unsigned cases=0;
    const unsigned lows[]={0,0x36,0x37,0x3f,0x40,0x7f,0xbf,0xc0,0xff};
    for(unsigned phase=0;phase<256;++phase)for(unsigned j=0;j<sizeof lows/sizeof lows[0];++j)for(unsigned command=0;command<3;++command){
        run(0x3200+phase,0x6000+lows[j],command,false,8000,false,false,(phase+j+command)%114u);++cases;}
    const unsigned rates[]={8000,44100,192000};unsigned pcm_cases=0;
    for(unsigned low=0;low<256;++low){run(original,0x6000+low,0,false,8000,false,false,0);++cases;}
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)for(unsigned mix=0;mix<2;++mix)for(unsigned command=0;command<3;++command){
        run(original,0x60ff,command,ntsc!=0,rates[rate],mix!=0,true,71);++pcm_cases;}
    unsigned entry_cases=0;
    if(refresh)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned phase=0;phase<114;++phase)for(unsigned command=0;command<3;++command){
        run(original,0x60ff,command,ntsc!=0,8000,false,false,phase);++entry_cases;}
    if(refresh)printf("PASS: original MPT refreshed INIT: %u additional PAL/NTSC entry-phase cases\n",entry_cases);
    printf("PASS: original MPT INIT: %u relocated timing cases, commands 0/1/2, carries and page crossings; %u PCM cases / %llu exact frames and final sound state\n",cases,pcm_cases,(unsigned long long)frames);return 0;
}
