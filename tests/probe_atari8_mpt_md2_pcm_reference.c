/* Original external MPT 2.4 INIT -> native MD2 controller/pair PCM oracle.
 * No driver/music bytes bundled. No hardware state imported by native path. */
#include "../src/decoders/retro/atari8/atari8_mpt_md2_pcm.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {INIT,J7,K2,BANK,MODE,ACTIVE,OWNER,SYNC1,SYNC2,PTR,FRAC,DRUM_PTR,END,STEP1,STEP2,DRUM1,DRUM2,IDLE,MELODY_END,K6,DAC,VOLUME_LOOKUP,NAMES};
static const char *names[]={"INIT","J7","K2","ADRSMP","TYPSMP","CZYSMP","KANSMP","K15H1Z","K15H2Z","ADRS1","LSBMSB","ADRS2","LENSMP","SMPL1Z","SMPL2Z","DRUM1Z","DRUM2Z","RESSMP","SMPL3Z","K6","VOLSTB","VOLSMP"};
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
typedef struct {Atari8MptPcmEvent writes[16];unsigned count;int16_t pcm[512][2];size_t frames;} Trace;
static void observe(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{Trace *t=user;CHECK(t->count<16);t->writes[t->count++]=(Atari8MptPcmEvent){cycle,address,value};}
static void capture(void *user,const int16_t pcm[2])
{Trace *t=user;CHECK(t->frames<512);memcpy(t->pcm[t->frames++],pcm,2*sizeof *pcm);}
static uint64_t frames;static unsigned configurations,pairs;
static void compare_audio(Atari8MptPcm *audio,Atari8Machine *m,Trace *trace)
{
    int16_t pcm[512][2];size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+17<=512);r=atari8_mpt_pcm_read(audio,pcm+total,17,&n);total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF&&total==trace->frames&&!memcmp(pcm,trace->pcm,total*sizeof pcm[0]));
    CHECK(audio->cycle==m->master_cycles&&!memcmp(&audio->core,&m->core,sizeof m->core)&&!memcmp(&audio->pcm,&m->pcm,sizeof m->pcm));
    frames+=total;memset(trace,0,sizeof *trace);
}
static void run(bool ntsc,unsigned rate,bool nonlinear,unsigned phase,bool warm,bool refresh)
{
    uint8_t music[4096],bytes[8224];size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;Atari8MptMd2Player player;Atari8MptPcm audio;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_player_open(&player,&module,&bank,0,100)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_open(&audio,rate,ntsc,true,nonlinear)==ATARI8_MPT_OK);
    Atari8Machine m;Trace trace={0};CHECK(atari8_machine_init(&m,ntsc,false,rate,true,capture,&trace));
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m.pcm,rate,1,true));
    atari8_pcm_set_band_limited(&m.pcm,true);
    m.nonlinear_mix=nonlinear;m.sap_host_scheduled=refresh;
    memcpy(m.ram,image,sizeof image);
    CHECK(atari8_machine_load(&m,module.load_address,music+6,ms-6));
    CHECK(atari8_machine_load(&m,0x3000,bytes,32));
    for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(&m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
    m.observe_pokey_write=observe;m.observer_context=&trace;
    CHECK(atari8_mpt_pcm_queue(&audio,NULL,0,phase)==ATARI8_MPT_OK);
    CHECK(atari8_machine_idle(&m,phase)==ATARI8_MACHINE_OK);compare_audio(&audio,&m,&trace);
    const unsigned commands[]={0,3,2};
    for(unsigned i=0;i<3;++i){
        unsigned command=commands[i];
        if(command==3){Atari8MptSamplerInitFrame out;
            CHECK(atari8_mpt_sampler_init_queue(&audio,3,0x30,(uint16_t)symbols[INIT],audio.cycle,refresh,&out)==ATARI8_MPT_OK);
        }else{Atari8MptInitFrame out;
            CHECK((refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,command,module.load_address,(uint16_t)symbols[INIT],audio.cycle,&out)==ATARI8_MPT_OK);}
        m.cpu.a=(uint8_t)command;m.cpu.x=command==3?0x30:command==0?(uint8_t)(module.load_address>>8):0;
        m.cpu.y=command==0?(uint8_t)module.load_address:0;
        CHECK(atari8_machine_call(&m,(uint16_t)symbols[INIT],5000)==ATARI8_MACHINE_OK);
        CHECK(trace.count==(command==3?0u:9u));compare_audio(&audio,&m,&trace);
    }
    Atari8MptMd2Tables tables={NULL,NULL,image+symbols[DAC],0,256};
    Atari8MptMd2PcmProfile profile={(uint16_t)symbols[INIT],(uint16_t)symbols[DAC],refresh};
    if(warm){
        player.control.volume_ready=true;player.control.volume_level=7;memcpy(player.control.volume,image+symbols[DAC]+112,16);
        profile.volume_address=(uint16_t)(symbols[DAC]+112);
        m.ram[symbols[VOLUME_LOOKUP]+1]=(uint8_t)profile.volume_address;
        m.ram[symbols[VOLUME_LOOKUP]+2]=(uint8_t)(profile.volume_address>>8);
        player.control.sampler.melody.fraction=0x80;m.ram[symbols[FRAC]]=0x80;
        player.control.sampler.melody.end_page=0xa7;m.ram[symbols[MELODY_END]+1]=0xa7;
        player.control.sampler.drum.address=0xffff;player.control.sampler.drum.pages=0;
        player.control.sampler.drum.enabled=true;m.ram[symbols[DRUM_PTR]]=m.ram[symbols[DRUM_PTR]+1]=0xff;
        m.ram[symbols[END]]=0;m.ram[symbols[DRUM1]]=m.ram[symbols[DRUM2]]=0x8d;
    }
    Atari8MptSamplerInitFrame init;
    CHECK(atari8_mpt_md2_pcm_init(&player,&audio,warm?NULL:&tables,&profile,audio.cycle,&init)==ATARI8_MPT_OK);
    m.cpu.a=6;m.cpu.x=m.cpu.y=0;m.cpu.pc=(uint16_t)symbols[INIT];
    m.ram[0x100u|m.cpu.sp]=0xff;--m.cpu.sp;m.ram[0x100u|m.cpu.sp]=0xfe;--m.cpu.sp;
    for(unsigned steps=0;m.cpu.pc!=symbols[K2];++steps){CHECK(steps<100);CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);}
    CHECK(init.next_address==symbols[K2]&&init.end_cycle==m.master_cycles&&trace.count==1&&
        trace.writes[0].cycle==init.write.cycle&&trace.writes[0].address==init.write.address&&trace.writes[0].value==init.write.value);
    CHECK(!memcmp(player.control.volume,m.ram+word(m.ram+symbols[VOLUME_LOOKUP]+1),16));
    compare_audio(&audio,&m,&trace);
    for(unsigned pair=0;pair<260;++pair){
        Atari8MptMd2TimedPair out;
        CHECK(atari8_mpt_md2_pcm_pair(&player,&audio,&profile,NULL,true,&out)==ATARI8_MPT_OK);
        unsigned steps=0;do{CHECK(++steps<300);CHECK(atari8_machine_step(&m)==ATARI8_MACHINE_OK);}while(m.cpu.pc!=symbols[K2]);
        CHECK(out.next_cycle==m.master_cycles&&trace.count==out.pair.write_count&&trace.count==2);
        for(unsigned i=0;i<trace.count;++i)CHECK(trace.writes[i].cycle==out.cycles[i]&&trace.writes[i].address==out.pair.writes[i].address&&trace.writes[i].value==out.pair.writes[i].value);
        CHECK(player.control.sampler.melody.address==word(m.ram+symbols[PTR])&&player.control.sampler.melody.fraction==m.ram[symbols[FRAC]]);
        CHECK(!player.control.sampler.melody.step&&!m.ram[symbols[STEP1]+1]&&!m.ram[symbols[STEP2]+1]);
        CHECK(player.control.sampler.drum.address==word(m.ram+symbols[DRUM_PTR])&&player.control.sampler.drum.pages==m.ram[symbols[END]]);
        CHECK(!player.control.sampler.drum.enabled&&out.pair.melody[0].external&&out.pair.melody[1].external);
        CHECK(!refresh||m.refresh_stalls>0);
        compare_audio(&audio,&m,&trace);++pairs;
    }
    ++configurations;
}
int main(int argc,char **argv)
{
    CHECK(argc==3);load(argv[1],argv[2]);const unsigned rates[]={8000,44100,192000},phases[]={0,25,57,113};
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned rate=0;rate<3;++rate)
    for(unsigned mix=0;mix<2;++mix)for(unsigned phase=0;phase<4;++phase)for(unsigned warm=0;warm<2;++warm)for(unsigned refresh=0;refresh<2;++refresh)
        run(ntsc!=0,rates[rate],mix!=0,phases[phase],warm!=0,refresh!=0);
    printf("PASS: original MD2 INIT-to-pair PCM: %u configurations, %u pairs, %llu exact frames; clean hardware start, fresh/warm controller, idle DAC, raw/refreshed PAL/NTSC and fractional continuity\n",configurations,pairs,(unsigned long long)frames);return 0;
}
