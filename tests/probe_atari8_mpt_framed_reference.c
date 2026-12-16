/* Complete framed cold prefix, first preserving PLAY and sampler INIT.
 * Original MPT executes on Sauti CPU/POKEY, not an independent renderer. */
#include "../src/decoders/retro/atari8/atari8_mpt_startup_run.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_stack.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_stack.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_memory.h"
#include "../src/decoders/retro/atari8/atari8_cpu_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_startup_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {INIT,PLAY,J7,K2,IDLE,BASS_LO,BASS_HI,COUNT};
static const char *const names[]={"INIT","PLAY","J7","K2","RESSMP","BSFRQL","BSFRQH"};
static bool periodic,to_stop;static uint64_t callbacks,sample_writes,stops,tail_instructions;
static unsigned sym[COUNT],cases;static uint64_t pcm_frames,byte_checks,instructions,music_rts;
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
    for(unsigned n=0;n<100000;++n){CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);if(m->cpu.pc==0xd209)music_rts=m->master_cycles;if(m->cpu.pc==pc&&m->cpu.sp==sp)return;}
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
typedef struct {const Atari8MptStartup *s;const Atari8MptMd1Exec *md1;const Atari8MptMd2Exec *md2;} Guest;
static bool read_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{
    const Guest *g=context;
    if(atari8_mpt_stack_read(&g->s->stack,address,out))return true;
    if(g->md1){
        if(atari8_mpt_md1_zero_page_read(&g->s->zero_page,g->md1,address,out)||
           atari8_mpt_md1_resident_read(&g->s->resident,g->md1,address,out))return true;
    }else if(atari8_mpt_md2_zero_page_read(&g->s->zero_page,g->md2,address,out)||
             atari8_mpt_md2_resident_read(&g->s->resident,g->md2,address,out))return true;
    if(address>=0xd200u&&address<0xd300u&&cycle>=g->s->audio.cycle){
        Atari8Core core=g->s->audio.core;uint64_t gap=cycle-g->s->audio.cycle;
        while(gap){uint32_t n=gap>UINT32_MAX?UINT32_MAX:(uint32_t)gap;atari8_core_step(&core,n);gap-=n;}
        return atari8_core_read(&core,address,out);
    }
    return false;
}
/* Diagnose the original unframed RTS only after native logical EOF has
 * been checked. This is outside the product PCM interval. */
static void unframed_return(Atari8Machine *m,unsigned tail)
{
    CHECK(m->cpu.sp==255&&m->ram[m->cpu.pc]==0x60&&tail>0);
    uint16_t target=(uint16_t)((m->ram[0x100u]|(unsigned)m->ram[0x101u]<<8)+1u);
    CHECK(target==1&&atari8_machine_step(m)==ATARI8_MACHINE_OK&&m->cpu.pc==target&&m->cpu.sp==1);
    ++stops;tail_instructions+=tail;
}
static void periodic_run(Atari8MptStartup *s,const Atari8MptStartupFrame *boot,
    const Atari8MptBank *bank,const Atari8MptBassTable *bass,Atari8Machine *m,
    Trace *trace,unsigned profile,bool ntsc)
{
    Atari8MptMd1Player p1;Atari8MptMd1Run r1;Atari8MptMd2Player p2;Atari8MptMd2Run r2;
    unsigned scanlines=ntsc?262u:312u;
    if(profile!=2)CHECK(atari8_mpt_startup_md1_run(&p1,&r1,s,boot,bank,scanlines)==ATARI8_MPT_OK);
    else CHECK(atari8_mpt_startup_md2_run(&p2,&r2,s,boot,bank,scanlines,ntsc)==ATARI8_MPT_OK);
    uint16_t play=(uint16_t)sym[PLAY];
    Atari8MptMd1PlaySchedule profile1={{0,0,play,(uint16_t)sym[BASS_LO],(uint16_t)sym[BASS_HI],true},{bank,0x20e0},0};
    Atari8MptMd2PlaySchedule profile2={{0,0,play,(uint16_t)sym[BASS_LO],(uint16_t)sym[BASS_HI],true},{bank,0x20e0,(uint16_t)(s->resident.address+0x645u),(uint16_t)(s->resident.address+0x681u)}};
    Atari8MptMd2Tables tables={s->resident.bytes+0x645u,s->resident.bytes+0x681u,s->resident.bytes+0x545u,256,256};
    uint64_t deadline=3u*scanlines*114u+scanlines*114u;unsigned calls=0,writes=0,tail=0;bool stopped=false;
    for(unsigned step=0;to_stop||calls<8;++step){
        CHECK(step<1000000);uint64_t begin=m->master_cycles,end,next;bool music;
        uint16_t pc;uint8_t a,x,y,flags;
        bool due=!stopped&&begin>=deadline;uint16_t old_pc=m->cpu.pc;uint8_t old_sp=m->cpu.sp;
        if(profile!=2){
            Atari8MptMd1Exec before=r1.sampler;Atari8MptMd1Player player=p1;Atari8MptMd1RunFrame f,guard;
            Atari8MptMd1Run saved=r1;Atari8MptPcm audio=s->audio;memset(&f,0xa5,sizeof f);guard=f;
            CHECK(r1.next_play==deadline);Guest g={s,&r1.sampler,NULL};
            Atari8MptResult result=atari8_mpt_md1_run_next(&r1,&p1,&s->audio,bass,&profile1,read_guest,&g,&f);
            if(result==ATARI8_MPT_EOF){
                CHECK(to_stop&&stopped&&calls>8&&r1.stop_before_outer_rts&&!r1.sampler.returned&&r1.sampler.pc==(uint16_t)(r1.sampler.init_address+0x13au));
                CHECK(!memcmp(&r1,&saved,sizeof saved)&&!memcmp(&p1,&player,sizeof player)&&!memcmp(&s->audio,&audio,sizeof audio)&&!memcmp(&f,&guard,sizeof f));
                CHECK(atari8_mpt_md1_run_next(&r1,&p1,&s->audio,bass,&profile1,read_guest,&g,&f)==ATARI8_MPT_EOF);
                CHECK(!memcmp(&r1,&saved,sizeof saved)&&!memcmp(&p1,&player,sizeof player)&&!memcmp(&s->audio,&audio,sizeof audio)&&!memcmp(&f,&guard,sizeof f));
                sample_writes+=writes;unframed_return(m,tail);return;
            }
            if(result!=ATARI8_MPT_OK){fprintf(stderr,"MD1 run result=%u step=%u calls=%u PC=%04x\n",result,step,calls,before.pc);exit(1);}
            music=f.is_music;end=f.end_cycle;next=r1.next_play;
            if(music){
                CHECK(atari8_mpt_md1_stack_play(&s->stack,&before,&player,&f.music.frame,play,0xd200)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md1_zero_page_play(&s->zero_page,&p1,&f.music.frame)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md1_resident_play(&s->resident,&player,&p1,&f.music.frame)==ATARI8_MPT_OK);
            }else{
                CHECK(atari8_mpt_md1_stack_step(&s->stack,&before,&f.instruction)==ATARI8_MPT_OK);
                writes+=f.instruction.has_write;
            }
            pc=r1.sampler.pc;a=r1.sampler.a;x=r1.sampler.x;y=r1.sampler.y;flags=r1.sampler.flags;
        }else{
            Atari8MptMd2Exec before=r2.sampler;Atari8MptMd2Player player=p2;Atari8MptMd2RunFrame f,guard;
            Atari8MptMd2Run saved=r2;Atari8MptPcm audio=s->audio;memset(&f,0xa5,sizeof f);guard=f;
            CHECK(r2.next_play==deadline);Guest g={s,NULL,&r2.sampler};
            Atari8MptResult result=atari8_mpt_md2_run_next(&r2,&p2,&s->audio,&tables,bass,&profile2,read_guest,&g,&f);
            if(result==ATARI8_MPT_EOF){
                CHECK(to_stop&&stopped&&calls>8&&r2.stop_before_outer_rts&&!r2.sampler.returned&&!r2.sampler.in_melody&&r2.sampler.pc==(uint16_t)(r2.sampler.pair_address+71u));
                CHECK(!memcmp(&r2,&saved,sizeof saved)&&!memcmp(&p2,&player,sizeof player)&&!memcmp(&s->audio,&audio,sizeof audio)&&!memcmp(&f,&guard,sizeof f));
                CHECK(atari8_mpt_md2_run_next(&r2,&p2,&s->audio,&tables,bass,&profile2,read_guest,&g,&f)==ATARI8_MPT_EOF);
                CHECK(!memcmp(&r2,&saved,sizeof saved)&&!memcmp(&p2,&player,sizeof player)&&!memcmp(&s->audio,&audio,sizeof audio)&&!memcmp(&f,&guard,sizeof f));
                sample_writes+=writes;unframed_return(m,tail);return;
            }
            if(result!=ATARI8_MPT_OK){fprintf(stderr,"MD2 run result=%u step=%u calls=%u PC=%04x\n",result,step,calls,before.pc);exit(1);}
            music=f.is_music;end=f.end_cycle;next=r2.next_play;
            if(music){
                CHECK(atari8_mpt_md2_stack_play(&s->stack,&before,&player,&f.music.frame,play,0xd200)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md2_zero_page_play(&s->zero_page,&p2,&f.music.frame)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md2_resident_play(&s->resident,&player,&p2,&f.music.frame)==ATARI8_MPT_OK);
            }else{
                CHECK(atari8_mpt_md2_stack_step(&s->stack,&before,&f.instruction)==ATARI8_MPT_OK);
                writes+=f.instruction.has_write;
            }
            pc=r2.sampler.pc;a=r2.sampler.a;x=r2.sampler.x;y=r2.sampler.y;flags=r2.sampler.flags;
        }
        CHECK(music==due);
        if(stopped&&!music)++tail;
        stopped=profile!=2?r1.music_stopped:r2.music_stopped;
        if(due){
            CHECK(atari8_machine_sap_service(m,play));until(m,old_pc,old_sp);
            deadline+=(uint64_t)scanlines*114u;++calls;++callbacks;
        }else{CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);++instructions;}
        CHECK(next==deadline);
        if(m->master_cycles!=end||m->cpu.pc!=pc||m->cpu.a!=a||m->cpu.x!=x||m->cpu.y!=y||m->cpu.p!=flags){
            fprintf(stderr,"periodic step=%u profile=%u calls=%u nativePC=%04x CPU=%04x nativeP=%02x CPU=%02x end=%llu CPUend=%llu\n",step,profile,calls,pc,m->cpu.pc,flags,m->cpu.p,(unsigned long long)end,(unsigned long long)m->master_cycles);exit(1);
        }
        check_audio(&s->audio,m,trace);CHECK(s->stack.sp==m->cpu.sp&&!memcmp(s->stack.bytes,m->ram+0x100,256));
        Guest g={s,profile!=2?&r1.sampler:NULL,profile==2?&r2.sampler:NULL};
        for(unsigned addr=0;addr<256;++addr){uint8_t v;CHECK(read_guest(&g,(uint16_t)addr,end,&v)&&v==m->ram[addr]);++byte_checks;}
        if(music)for(unsigned offset=0;offset<ATARI8_MPT_RESIDENT_SIZE;++offset){
            uint16_t addr=(uint16_t)(s->resident.address+offset);uint8_t v;
            CHECK(read_guest(&g,addr,end,&v));
            if(v!=m->ram[addr]){fprintf(stderr,"periodic resident addr=%04x native=%02x CPU=%02x profile=%u call=%u\n",addr,v,m->ram[addr],profile,calls);exit(1);}++byte_checks;
        }
    }
    CHECK(writes>0);sample_writes+=writes;
}
static void run(const uint8_t *code,size_t size,unsigned profile,unsigned low,unsigned position,bool ntsc,unsigned rate)
{
    uint8_t music[4096];size_t length=mpt_startup_music(music);rebase(music,low);Atari8Mpt module;
    CHECK(atari8_mpt_parse(music,length,profile==2?ATARI8_MPT_MD2:ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,ntsc,false,rate,true,NULL,NULL));
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
    m->sap_host_scheduled=true;m->sap_continuous=true;m->cpu.p=0x20;music_rts=0;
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
    uint8_t bytes[8224];size_t bank_size=mpt_md1_fixture_bank(bytes,periodic?16:2);Atari8MptBank bank;
    CHECK(atari8_mpt_bank_parse(bytes,bank_size,cfg.bank_variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_machine_load(m,cfg.bank_header,bytes,32));
    for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
    Atari8MptBassTable bass={cold+0x4c6,cold+0x505,256};Atari8MptStartupFrame boot;
    CHECK(atari8_mpt_startup_first_queue(&s,&bass,&boot)==ATARI8_MPT_OK);
    CHECK(s.audio.position==0&&s.audio.cycle==3u*(ntsc?262u:312u)*114u);
    m->sink=capture_pcm;m->sink_context=&t;
    CHECK(atari8_machine_idle(m,9)==ATARI8_MACHINE_OK&&atari8_machine_sap_service(m,(uint16_t)sym[PLAY]));
    until(m,s.pending.pc,255);
    CHECK(m->master_cycles==boot.wrapper_end&&music_rts==boot.music.return_cycle);
    CHECK(boot.music_stopped==(position==1));
    until(m,boot.sampler.next_address,s.stack.sp);check_audio(&s.audio,m,&t);check_memory(&s,m);
    CHECK(boot.sampler_context.pc==m->cpu.pc&&boot.sampler_context.a==m->cpu.a&&boot.sampler_context.x==m->cpu.x&&
          boot.sampler_context.y==m->cpu.y&&boot.sampler_context.flags==m->cpu.p);
    if(periodic){periodic_run(&s,&boot,&bank,&bass,m,&t,profile,ntsc);free(m);++cases;return;}
    Atari8MptMd1Player md1;Atari8MptMd1Exec e1;Atari8MptMd2Player md2;Atari8MptMd2Exec e2;
    if(profile!=2)CHECK(atari8_mpt_startup_md1_sampler(&md1,&e1,&s,&boot,&bank)==ATARI8_MPT_OK);
    else CHECK(atari8_mpt_startup_md2_sampler(&md2,&e2,&s,&boot,&bank,ntsc)==ATARI8_MPT_OK);
    for(unsigned step=0;step<128;++step){
        uint64_t end;uint16_t pc;uint8_t a,x,y,flags;Atari8MptPcmEvent event;bool write;
        if(profile!=2){
            Atari8MptMd1Exec before=e1;Atari8MptMd1ExecFrame frame;Guest g={&s,&e1,NULL};
            CHECK(atari8_mpt_md1_exec_step(&e1,read_guest,&g,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md1_stack_step(&s.stack,&before,&frame)==ATARI8_MPT_OK);
            end=e1.cycle;pc=e1.pc;a=e1.a;x=e1.x;y=e1.y;flags=e1.flags;
            event=(Atari8MptPcmEvent){frame.end_cycle,frame.address,frame.value};write=frame.has_write;
        }else{
            Atari8MptMd2Exec before=e2;Atari8MptMd2ExecFrame frame;Guest g={&s,NULL,&e2};
            CHECK(atari8_mpt_md2_exec_step(&e2,md2.control.volume,read_guest,&g,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_stack_step(&s.stack,&before,&frame)==ATARI8_MPT_OK);
            end=e2.cycle;pc=e2.pc;a=e2.a;x=e2.x;y=e2.y;flags=e2.flags;
            event=(Atari8MptPcmEvent){frame.end_cycle,frame.address,frame.value};write=frame.has_write;
        }
        CHECK(atari8_mpt_pcm_queue(&s.audio,&event,write?1u:0u,end)==ATARI8_MPT_OK);
        CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        if(m->master_cycles!=end||m->cpu.pc!=pc||m->cpu.a!=a||m->cpu.x!=x||m->cpu.y!=y||m->cpu.p!=flags){
            fprintf(stderr,"instruction=%u profile=%u low=%u nativePC=%04x CPU=%04x nativeP=%02x CPU=%02x\n",step,profile,low,pc,m->cpu.pc,flags,m->cpu.p);exit(1);
        }
        check_audio(&s.audio,m,&t);CHECK(s.stack.sp==m->cpu.sp&&!memcmp(s.stack.bytes,m->ram+0x100,256));
        Guest g={&s,profile!=2?&e1:NULL,profile==2?&e2:NULL};
        for(unsigned addr=0;addr<256;++addr){uint8_t v;CHECK(read_guest(&g,(uint16_t)addr,end,&v)&&v==m->ram[addr]);++byte_checks;}
        ++instructions;
    }
    CHECK(s.resident.bytes[0x236]==2);free(m);++cases;
}
int main(int argc,char **argv)
{
    CHECK(argc==3||(argc==4&&(!strcmp(argv[3],"--periodic")||!strcmp(argv[3],"--stop"))));periodic=argc==4;to_stop=argc==4&&!strcmp(argv[3],"--stop");size_t size;uint8_t *code=read_file(argv[1],&size);labels(argv[2]);
    const unsigned lows[]={0,63,64,127,128,191,192,255},rates[]={8000,44100,192000};
    if(periodic){
        for(unsigned p=0;p<3;++p)for(unsigned low=0;low<=64;low+=64)for(unsigned ntsc=0;ntsc<2;++ntsc)
            run(code,size,p,low,0,ntsc!=0,8000);
        if(to_stop){CHECK(stops==12);printf("PASS: unframed STOP: %llu endings, %llu in-flight instructions drained, no outer RTS/extra PCM, repeated EOF preserves state; original RTS goes to $0001\n",(unsigned long long)stops,(unsigned long long)tail_instructions);}
        free(code);printf("PASS: framed startup + periodic PLAY: %u cases, %llu callbacks, %llu instructions, %llu sampler writes, %llu PCM frames, %llu memory byte checks; native instruction-boundary grid, not ASAP event timing/EOF\n",cases,(unsigned long long)callbacks,(unsigned long long)instructions,(unsigned long long)sample_writes,(unsigned long long)pcm_frames,(unsigned long long)byte_checks);return 0;
    }
    for(unsigned p=0;p<3;++p)for(unsigned l=0;l<8;++l)for(unsigned position=0;position<2;++position)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned r=0;r<3;++r)
        run(code,size,p,lows[l],position,ntsc!=0,rates[r]);
    printf("PASS: production bootstrap to live samplers: %llu instruction boundaries, exact CPU/stack/ZP/PCM; no subsequent PLAY grid claim\n",(unsigned long long)instructions);
    free(code);printf("PASS: original framed MPT prefix/first PLAY/INIT5/6: %u cases, %llu PCM frames, %llu memory byte checks; native ANTIC timing, frame waits, fresh PCM origin, pending registers/Y=2\n",cases,(unsigned long long)pcm_frames,(unsigned long long)byte_checks);return 0;
}
