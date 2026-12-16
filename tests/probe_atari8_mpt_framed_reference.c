/* Complete framed cold prefix, first preserving PLAY and sampler INIT.
 * Original MPT executes on Sauti CPU/POKEY, not an independent renderer. */
#include "../src/decoders/retro/atari8/atari8_mpt_startup.h"
#include "../src/decoders/retro/atari8/atari8_cpu_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_startup_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {INIT,PLAY,J7,K2,IDLE,BASS_LO,BASS_HI,COUNT};
static const char *const names[]={"INIT","PLAY","J7","K2","RESSMP","BSFRQL","BSFRQH"};
static unsigned sym[COUNT],cases;static uint64_t pcm_frames,byte_checks;
typedef struct {Atari8MptPcmEvent events[16];unsigned count;int16_t pcm[8192][2];size_t n;} Trace;
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static uint8_t *read_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<=65536&&!fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static void labels(const char *path)
{
    FILE *f=fopen(path,"r");CHECK(f);char line[256];
    while(fgets(line,sizeof line,f)){
        char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);if(n!=2&&n!=3)continue;
        for(unsigned i=0;i<COUNT;++i)if(!strcmp(n==2?b:c,names[i])){char *end;unsigned long v=strtoul(n==2?a:b,&end,16);CHECK(!*end&&v>0&&v<65536);sym[i]=(unsigned)v;}
    }
    CHECK(!ferror(f)&&!fclose(f));for(unsigned i=0;i<COUNT;++i)CHECK(sym[i]);
}
static void load(Atari8Machine *m,const uint8_t *p,size_t size)
{
    size_t off=0;while(off<size){CHECK(size-off>=2);if(word(p+off)==65535){off+=2;continue;}
        CHECK(size-off>=4);unsigned first=word(p+off),last=word(p+off+2);off+=4;CHECK(last>=first&&last-first+1<=size-off);
        CHECK(atari8_machine_load(m,(uint16_t)first,p+off,last-first+1));off+=last-first+1;}
}
static void capture_write(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{Trace *t=context;CHECK(t->count<16);t->events[t->count++]=(Atari8MptPcmEvent){cycle,address,value};}
static void capture_pcm(void *context,const int16_t pcm[2])
{Trace *t=context;CHECK(t->n<8192);memcpy(t->pcm[t->n++],pcm,sizeof t->pcm[0]);}
static void until(Atari8Machine *m,uint16_t pc,uint8_t sp)
{
    for(unsigned n=0;n<100000;++n){CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);if(m->cpu.pc==pc&&m->cpu.sp==sp)return;}
    CHECK(false);
}
static void check_audio(Atari8MptPcm *audio,Atari8Machine *m,Trace *t)
{
    CHECK(audio->end_cycle==m->master_cycles&&audio->count==t->count);
    for(unsigned i=0;i<t->count;++i)CHECK(audio->events[i].cycle==t->events[i].cycle&&audio->events[i].address==t->events[i].address&&audio->events[i].value==t->events[i].value);
    int16_t pcm[8192][2];size_t n;CHECK(atari8_mpt_pcm_read(audio,pcm,8192,&n)==ATARI8_MPT_EOF);
    CHECK(n==t->n&&!memcmp(pcm,t->pcm,n*sizeof pcm[0]));pcm_frames+=n;
    CHECK(!memcmp(&audio->core,&m->core,sizeof m->core)&&!memcmp(&audio->pcm,&m->pcm,sizeof m->pcm));t->count=0;t->n=0;
}
static void check_memory(const Atari8MptStartup *s,const Atari8Machine *m)
{
    CHECK(s->stack.sp==m->cpu.sp);
    for(unsigned i=0;i<256;++i){CHECK(s->stack.bytes[i]==m->ram[0x100u+i]&&s->zero_page.bytes[i]==m->ram[i]);byte_checks+=2;}
    for(unsigned i=0;i<ATARI8_MPT_RESIDENT_SIZE;++i){
        if(s->resident.bytes[i]!=m->ram[s->resident.address+i]){fprintf(stderr,"resident %04x native=%02x original=%02x\n",s->resident.address+i,s->resident.bytes[i],m->ram[s->resident.address+i]);exit(1);}++byte_checks;
    }
}
/* Independent fixture rebasing: no production relocation helper. */
static void rebase(uint8_t *p,unsigned delta)
{
    mpt_put16(p+2,word(p+2)+delta);mpt_put16(p+4,word(p+4)+delta);
    for(unsigned i=0;i<96;++i){unsigned at=i<32?6u+i*2u:0x46u+(i-32u)*2u;unsigned v=word(p+at);if(v)mpt_put16(p+at,v+delta);}
    for(unsigned ch=0;ch<4;++ch){unsigned v=p[0x1c6+ch]|(unsigned)p[0x1ca+ch]<<8;v+=delta;p[0x1c6+ch]=(uint8_t)v;p[0x1ca+ch]=(uint8_t)(v>>8);}
}
static void run(const uint8_t *code,size_t size,unsigned profile,unsigned low,unsigned position,bool ntsc,unsigned rate)
{
    uint8_t music[4096];size_t length=mpt_startup_music(music);rebase(music,low);Atari8Mpt module;
    CHECK(atari8_mpt_parse(music,length,profile==2?ATARI8_MPT_MD2:ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,ntsc,false,rate,true,NULL,NULL));
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
    m->sap_host_scheduled=true;m->sap_continuous=true;m->cpu.p=0x20;
    load(m,code,size);CHECK(atari8_machine_load(m,module.load_address,music+6,length-6));
    uint8_t cold[ATARI8_MPT_RESIDENT_SIZE];memcpy(cold,m->ram+sym[PLAY]-3u,sizeof cold);
    Atari8MptStartupConfig cfg={&module,cold,sizeof cold,100,rate,(uint16_t)(sym[PLAY]-3u),0x20e0,position,
        profile==1?ATARI8_MPT_D15:ATARI8_MPT_D8,ATARI8_MPT_END_STRICT,ntsc,true,false};
    Atari8MptStartup s;CHECK(atari8_mpt_startup_prefix_open(&s,&cfg)==ATARI8_MPT_OK);
    const unsigned commands[]={0,3,2};Trace t={0};m->observe_pokey_write=capture_write;m->observer_context=&t;
    Atari8MptPcm stages;CHECK(atari8_mpt_pcm_open(&stages,rate,ntsc,true,false)==ATARI8_MPT_OK);
    for(unsigned i=0;i<3;++i){
        unsigned command=commands[i];Atari8MptFramedInitFrame f;
        CHECK(atari8_mpt_framed_init_queue(&stages,command,module.load_address,cfg.player_address,stages.cycle,ntsc,&f)==ATARI8_MPT_OK);
        m->ram[0x1fe]=0xff;m->ram[0x1ff]=0xd1;m->cpu.sp=0xfd;m->cpu.pc=cfg.player_address;
        m->cpu.a=(uint8_t)command;m->cpu.x=command==0?(uint8_t)(module.load_address>>8):command==3?0x20:(uint8_t)position;
        m->cpu.y=command==0?(uint8_t)module.load_address:command==3?0xe0:0;
        until(m,0xd200,0xff);CHECK(m->master_cycles==f.return_cycle);
        CHECK(atari8_machine_idle(m,(uint32_t)(f.end_cycle-m->master_cycles))==ATARI8_MACHINE_OK);
        /* Discard silent INIT samples independently on both sides. */
        int16_t discard[8192][2];size_t n;CHECK(atari8_mpt_pcm_read(&stages,discard,8192,&n)==ATARI8_MPT_EOF);
        CHECK(t.count==f.write_count);for(unsigned j=0;j<t.count;++j)CHECK(t.events[j].cycle==f.writes[j].cycle&&t.events[j].address==f.writes[j].address&&t.events[j].value==0);
        CHECK(!memcmp(&stages.core,&m->core,sizeof m->core)&&!memcmp(&stages.pcm,&m->pcm,sizeof m->pcm));t.count=0;
    }
    CHECK(m->master_cycles==s.audio.cycle&&!memcmp(&s.audio.core,&m->core,sizeof m->core));
    CHECK(m->cpu.a==1&&m->cpu.x==255&&m->cpu.y==2&&m->cpu.p==s.pending.flags);
    CHECK(ntsc?atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true):atari8_pcm_init(&m->pcm,m->core.pokey[0].clock_hz,rate,1,true));
    CHECK(!memcmp(&s.audio.pcm,&m->pcm,sizeof m->pcm));check_memory(&s,m);
    m->cpu.pc=cfg.player_address;m->cpu.a=(uint8_t)(profile==2?6:5);m->cpu.x=profile==1;m->cpu.sp=255;
    CHECK(s.pending.pc==m->cpu.pc&&s.pending.a==m->cpu.a&&s.pending.x==m->cpu.x&&s.pending.y==m->cpu.y);
    Atari8MptPcm before_audio=s.audio;Atari8MptEngine before=s.mode0;Atari8MptPlayFrame played;
    Atari8MptBassTable bass={cold+0x4c6,cold+0x505,256};
    Atari8MptPlaySchedule schedule={s.first_service+sauti_atari8_cpu_clocks(9,22),0,(uint16_t)sym[PLAY],(uint16_t)sym[BASS_LO],(uint16_t)sym[BASS_HI],true};
    CHECK(atari8_mpt_play_pcm_step(&s.mode0,&s.clock,&s.audio,&bass,&schedule,&played)==ATARI8_MPT_OK);
    uint64_t returned=played.return_cycle+sauti_atari8_cpu_clocks((uint32_t)(played.return_cycle%114u),22);
    CHECK(atari8_mpt_pcm_queue(&before_audio,s.audio.events,s.audio.count,returned)==ATARI8_MPT_OK);s.audio=before_audio;
    CHECK(atari8_mpt_stack_mode0_play(&s.stack,&s.pending,&before,&played.frame,(uint16_t)sym[PLAY],0xd200)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_zero_page_mode0_play(&s.zero_page,&s.mode0,&played.frame)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_resident_mode0_play(&s.resident,&before,&s.mode0,&played.frame,&s.clock)==ATARI8_MPT_OK);
    m->sink=capture_pcm;m->sink_context=&t;
    CHECK(atari8_machine_idle(m,9)==ATARI8_MACHINE_OK&&atari8_machine_sap_service(m,(uint16_t)sym[PLAY]));
    until(m,s.pending.pc,255);check_audio(&s.audio,m,&t);check_memory(&s,m);
    unsigned command=profile==2?6:5;
    CHECK(atari8_mpt_resident_mode0_sampler_init_regs(&s.resident,command,s.pending.x,s.pending.y)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_zero_page_mode0_sampler_init(&s.zero_page,command,(uint16_t)(sym[IDLE]+1))==ATARI8_MPT_OK);
    CHECK(atari8_mpt_stack_mode0_sampler_init(&s.stack,command,(uint16_t)sym[INIT])==ATARI8_MPT_OK);
    Atari8MptSamplerInitFrame init;uint64_t dispatch=s.audio.cycle+sauti_atari8_cpu_clocks((uint32_t)(s.audio.cycle%114u),3);
    CHECK(atari8_mpt_sampler_init_queue(&s.audio,command,s.pending.x,(uint16_t)sym[INIT],dispatch,true,&init)==ATARI8_MPT_OK);
    until(m,(uint16_t)sym[profile==2?K2:J7],s.stack.sp);check_audio(&s.audio,m,&t);check_memory(&s,m);
    CHECK(s.resident.bytes[0x236]==2);free(m);++cases;
}
int main(int argc,char **argv)
{
    CHECK(argc==3);size_t size;uint8_t *code=read_file(argv[1],&size);labels(argv[2]);
    const unsigned lows[]={0,63,64,127,128,191,192,255},rates[]={8000,44100,192000};
    for(unsigned p=0;p<3;++p)for(unsigned l=0;l<8;++l)for(unsigned position=0;position<2;++position)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned r=0;r<3;++r)
        run(code,size,p,lows[l],position,ntsc!=0,rates[r]);
    free(code);printf("PASS: original framed MPT prefix/first PLAY/INIT5/6: %u cases, %llu PCM frames, %llu memory byte checks; native ANTIC timing, frame waits, fresh PCM origin, pending registers/Y=2\n",cases,(unsigned long long)pcm_frames,(unsigned long long)byte_checks);return 0;
}
