/* External original MPT 2.4 only. Native timing has no CPU trace inputs. */
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {INIT,J7,K2,BANK,MODE,ACTIVE,OWNER,SYNC1,SYNC2,PTR,FRAC,DRUM_PTR,END,STEP1,STEP2,DRUM1,DRUM2,IDLE,MELODY_END,NAMES};
static const char *names[]={"INIT","J7","K2","ADRSMP","TYPSMP","CZYSMP","KANSMP","K15H1Z","K15H2Z","ADRS1","LSBMSB","ADRS2","LENSMP","SMPL1Z","SMPL2Z","DRUM1Z","DRUM2Z","RESSMP","SMPL3Z"};
static unsigned symbols[NAMES];static uint8_t image[65536];
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void load(const char *binary,const char *labels)
{
    FILE *f=fopen(labels,"r");CHECK(f);char line[256];
    while(fgets(line,sizeof line,f)){
        char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);
        for(unsigned i=0;i<NAMES;++i){
            if(n==2&&!strcmp(b,names[i]))symbols[i]=(unsigned)strtoul(a,NULL,16);
            if(n==3&&!strcmp(c,names[i]))symbols[i]=(unsigned)strtoul(b,NULL,16);
        }
    }
    CHECK(!ferror(f)&&!fclose(f));for(unsigned i=0;i<NAMES;++i)CHECK(symbols[i]&&symbols[i]<65533);
    f=fopen(binary,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<131072&&!fseek(f,0,SEEK_SET));
    uint8_t *bytes=malloc((size_t)n);CHECK(bytes&&fread(bytes,1,(size_t)n,f)==(size_t)n&&!fclose(f));
    size_t off=0;while(off<(size_t)n){CHECK((size_t)n-off>=2);unsigned a=word(bytes+off);off+=2;if(a==65535)continue;
        CHECK((size_t)n-off>=2);unsigned end=word(bytes+off);off+=2;CHECK(end>=a&&end+1u-a<=(size_t)n-off);
        memcpy(image+a,bytes+off,end+1u-a);off+=end+1u-a;}
    free(bytes);
}
typedef struct {Atari8MptPcmEvent event;unsigned writes;int16_t pcm[64][2];size_t count;} Trace;
static void write_event(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{Trace *t=user;CHECK(!t->writes++);t->event=(Atari8MptPcmEvent){cycle,address,value};}
static void capture(void *user,const int16_t pcm[2])
{Trace *t=user;CHECK(t->count<64);memcpy(t->pcm[t->count++],pcm,2*sizeof *pcm);}
static uint64_t frames;static unsigned cases;
static void run(unsigned command,unsigned x,unsigned phase,bool refresh,bool ntsc,unsigned rate)
{
    Atari8Machine m;Trace trace={0};CHECK(atari8_machine_init(&m,ntsc,false,rate,true,capture,&trace));
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m.pcm,rate,1,true));
    memcpy(m.ram,image,sizeof image);m.sap_host_scheduled=refresh;
    CHECK(atari8_core_write(&m.core,0xd200,17)&&atari8_core_write(&m.core,0xd201,0xaf)&&
        atari8_core_write(&m.core,0xd207,0xb7)&&atari8_core_write(&m.core,0xd20f,3));
    CHECK(atari8_machine_idle(&m,phase)==ATARI8_MACHINE_OK);trace.count=0;
    /* Warm sampler state: verify initialization retains what it does not
     * explicitly change, including melodic fraction/end and drum cursor. */
    m.ram[symbols[MODE]]=2;m.ram[symbols[ACTIVE]]=1;m.ram[symbols[OWNER]]=3;
    m.ram[symbols[PTR]]=0x34;m.ram[symbols[PTR]+1]=0x56;m.ram[symbols[FRAC]]=0x78;
    m.ram[symbols[DRUM_PTR]]=0x9a;m.ram[symbols[DRUM_PTR]+1]=0xbc;m.ram[symbols[END]]=0xde;
    m.ram[symbols[MELODY_END]+1]=0xa7;
    Atari8MptPcm audio;CHECK(atari8_mpt_pcm_seed(&audio,&m.core,&m.pcm,m.master_cycles,false)==ATARI8_MPT_OK);
    Atari8MptSamplerInitFrame plan;
    CHECK(atari8_mpt_sampler_init_queue(&audio,command,(uint8_t)x,(uint16_t)symbols[INIT],m.master_cycles,refresh,&plan)==ATARI8_MPT_OK);
    m.observe_pokey_write=write_event;m.observer_context=&trace;m.cpu.a=(uint8_t)command;m.cpu.x=(uint8_t)x;m.cpu.y=0x5a;
    if(command==3||command==7)CHECK(atari8_machine_call(&m,(uint16_t)symbols[INIT],500)==ATARI8_MACHINE_OK);
    else{
        /* Synthetic caller frame, identical to machine_call; stop before the
         * first loop opcode, never execute a bounded fake sampler return. */
        m.ram[0x100u|m.cpu.sp]=0xff;--m.cpu.sp;m.ram[0x100u|m.cpu.sp]=0xfe;--m.cpu.sp;
        m.cpu.pc=(uint16_t)symbols[INIT];unsigned target=symbols[command==5?J7:K2],steps=0;
        while(m.cpu.pc!=target){CHECK(++steps<100);CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);}
        CHECK(plan.next_address==target);
    }
    if(plan.end_cycle!=m.master_cycles){fprintf(stderr,"INIT=%04x cmd=%u x=%u entry=%u refresh=%u native=%llu cpu=%llu\n",
        symbols[INIT],command,x,phase,refresh,(unsigned long long)plan.end_cycle,(unsigned long long)m.master_cycles);CHECK(false);}
    CHECK(trace.writes==plan.write_count);
    CHECK(plan.boundary==(command==5?ATARI8_MPT_INIT_MD1_J7:command==6?ATARI8_MPT_INIT_MD2_K2:ATARI8_MPT_INIT_RETURN));
    if(trace.writes)CHECK(trace.event.cycle==plan.write.cycle&&trace.event.address==plan.write.address&&trace.event.value==plan.write.value);
    CHECK(m.ram[symbols[FRAC]]==0x78&&m.ram[symbols[MELODY_END]+1]==0xa7&&m.ram[symbols[END]]==0xde&&word(m.ram+symbols[DRUM_PTR])==0xbc9a);
    if(command==3){CHECK(word(m.ram+symbols[BANK])==(x<<8|0x5a));CHECK(m.ram[symbols[MODE]]==2&&m.ram[symbols[OWNER]]==3&&m.ram[symbols[ACTIVE]]==1);}
    if(command==7)CHECK(!m.ram[symbols[MODE]]&&!m.ram[symbols[ACTIVE]]&&m.ram[symbols[OWNER]]==255);
    if(command==5){
        CHECK(m.ram[symbols[MODE]]==1&&!m.ram[symbols[ACTIVE]]&&m.ram[symbols[OWNER]]==3);
        for(unsigned i=0;i<2;++i){unsigned a=symbols[i?SYNC2:SYNC1];
            CHECK(m.ram[a]==((x&1u)?0xea:0x8d)&&m.ram[a+1]==((x&1u)?0xea:0x0a)&&m.ram[a+2]==((x&1u)?0xea:0xd4));}
    }
    if(command==6)CHECK(m.ram[symbols[MODE]]==2&&m.ram[symbols[OWNER]]==2&&m.ram[symbols[ACTIVE]]==1&&
        word(m.ram+symbols[PTR])==symbols[IDLE]+1&&!m.ram[symbols[STEP1]+1]&&!m.ram[symbols[STEP2]+1]&&
        m.ram[symbols[DRUM1]]==0xad&&m.ram[symbols[DRUM2]]==0xad);
    if(command!=6)CHECK(word(m.ram+symbols[PTR])==0x5634);
    int16_t pcm[64][2];size_t n;
    CHECK(atari8_mpt_pcm_read(&audio,pcm,64,&n)==ATARI8_MPT_EOF&&n==trace.count&&!memcmp(pcm,trace.pcm,n*sizeof pcm[0]));
    CHECK(!memcmp(&audio.core,&m.core,sizeof m.core)&&!memcmp(&audio.pcm,&m.pcm,sizeof m.pcm));
    frames+=n;++cases;
}
int main(int argc,char **argv)
{
    CHECK(argc==3||(argc==4&&!strcmp(argv[3],"--short")));load(argv[1],argv[2]);const unsigned commands[]={3,5,6,7};
    bool short_run=argc==4;const unsigned rates[]={8000,44100,192000};
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned c=0;c<4;++c)for(unsigned x=0;x<(short_run?2u:256u);++x)
        run(commands[c],x,x%114u,refresh!=0,ntsc!=0,8000);
    if(!short_run)for(unsigned refresh=0;refresh<2;++refresh)for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned c=0;c<4;++c)for(unsigned phase=0;phase<114;++phase)for(unsigned x=0;x<2;++x)
        run(commands[c],x,phase,refresh!=0,ntsc!=0,44100);
    for(unsigned rate=0;rate<3;++rate)for(unsigned c=0;c<4;++c)for(unsigned refresh=0;refresh<2;++refresh)
        run(commands[c],(c&1u),113,refresh!=0,true,rates[rate]);
    printf("PASS: original sampler INIT 3/5/6/7: %u cases, %llu exact PCM frames; MD1 J7 / MD2 K2 boundaries, raw/refresh, warm state, D8/D15 patches and retained latches\n",cases,(unsigned long long)frames);return 0;
}
