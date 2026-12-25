/* Optional original MPT 2.4 instruction oracle. No player code is bundled.
 * Callbacks below are explicit RAM changes with supplied host duration,
 * not a periodic music grid or hardware interrupt timing. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_exec.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_run.h"
#include "../src/decoders/retro/atari8/atari8_mpt_load.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_stream.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_stack.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
#ifdef MD1_PUBLIC_ORACLE
#include "mpt_md1_public_oracle.h"
static const bool public_oracle=true;
#else
static const bool public_oracle=false;
#endif
enum {INIT,TRIGGER,J7,POINTER,END,ACTIVE,OFFSET,MODE,PLAY,BASS_LOW,BASS_HIGH,TIMER,POSITION,ROW,SYMS};
static const char *names[]={"INIT","N6","J7","ADRS2","LENSMP","CZYSMP","WSKSMP","TYPSMP","PLAY","BSFRQL","BSFRQH","ZEGAR","POZSNG","POZPTR"};
static unsigned sym[SYMS];
static unsigned word(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static uint8_t *file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<=131072&&!fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static void labels(const char *path)
{
    FILE *f=fopen(path,"r");CHECK(f);char line[256];
    while(fgets(line,sizeof line,f)){char a[40],b[40],c[40],*address,*name;int n=sscanf(line,"%39s %39s %39s",a,b,c);
        if(n==2){address=a;name=b;}else if(n==3){address=b;name=c;}else continue;
        for(unsigned i=0;i<SYMS;++i)if(!strcmp(name,names[i])){char *end;unsigned long v=strtoul(address,&end,16);CHECK(!*end&&v<65536);sym[i]=(unsigned)v;}}
    CHECK(!ferror(f)&&!fclose(f));for(unsigned i=0;i<SYMS;++i)CHECK(sym[i]);
}
static void load(Atari8Machine *m,const uint8_t *p,size_t size)
{
    for(size_t off=0;off<size;){CHECK(size-off>=2);if(word(p+off)==65535){off+=2;continue;}
        CHECK(size-off>=4);unsigned first=word(p+off),last=word(p+off+2);off+=4;
        CHECK(last>=first&&last-first+1<=size-off);CHECK(atari8_machine_load(m,(uint16_t)first,p+off,last-first+1));off+=last-first+1;}
}
typedef struct {unsigned count;uint64_t cycle;uint16_t address;uint8_t value;} Write;
static void observe(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{Write *w=context;++w->count;w->cycle=cycle;w->address=address;w->value=value;}
typedef struct {uint64_t cycle;uint16_t address;uint8_t value;} GuestRead;
static GuestRead *guest_reads;
static size_t guest_count,guest_capacity;
static bool record_guest,hash_pcm;
static bool memory_mode;
static const Atari8MptMd1Resident *guest_resident;
static const Atari8MptMd1Exec *guest_sampler;
static uint64_t resident_reads;
static uint64_t memory_reads,memory_nonzero,workspace_reads,workspace_nonzero;
static uint64_t expected_hash,expected_frames;
static uint64_t hash_frame(uint64_t hash,const int16_t pcm[2])
{for(unsigned i=0;i<2;++i){hash^=(uint16_t)pcm[i];hash*=UINT64_C(1099511628211);}return hash;}
static bool guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{
    Atari8Machine *m=context;*out=m->ram[address];
    if(guest_resident&&atari8_mpt_md1_resident_read(guest_resident,guest_sampler,address,out)){
        CHECK(*out==m->ram[address]);++resident_reads;
    }
    if(record_guest){
        if(memory_mode){++memory_reads;memory_nonzero+=*out!=0;
            if(address>=0xecu&&address<256u){++workspace_reads;workspace_nonzero+=*out!=0;}}

        if(guest_count==guest_capacity){size_t capacity=guest_capacity?guest_capacity*2u:256u;
            GuestRead *next=realloc(guest_reads,capacity*sizeof *next);CHECK(next);guest_reads=next;guest_capacity=capacity;}
        guest_reads[guest_count++]=(GuestRead){cycle,address,*out};
    }
    return true;
}
/* Replay only the original guest's out-of-bank byte reads. No observed
 * callback timing or RANDOM drives the stream's scheduler. Pure lookup
 * lets reset/seek reproduce the explicitly supplied guest-memory profile. */
static bool recorded_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{
    (void)context;size_t first=0,last=guest_count;
    while(first<last){size_t mid=first+(last-first)/2u;
        if(guest_reads[mid].cycle<cycle)first=mid+1u;else last=mid;}
    if(first==guest_count||guest_reads[first].cycle!=cycle||guest_reads[first].address!=address)return false;
    *out=guest_reads[first].value;return true;
}
static void compare(const Atari8MptMd1Exec *s,const Atari8Machine *m,unsigned step)
{
    if(s->pc!=m->cpu.pc||s->cycle!=m->master_cycles||s->a!=m->cpu.a||s->x!=m->cpu.x||s->y!=m->cpu.y||
       s->flags!=m->cpu.p||s->active!=m->ram[sym[ACTIVE]]||s->pointer_page!=m->ram[sym[POINTER]+1u]||
       s->end_page!=m->ram[sym[END]]||s->write_offset!=m->ram[sym[OFFSET]]||s->mode!=m->ram[sym[MODE]]){
        fprintf(stderr,"step=%u native pc=%04x cycle=%llu AXYF=%02x/%02x/%02x/%02x RAM=%u/%u/%u/%u/%u\n",
            step,s->pc,(unsigned long long)s->cycle,s->a,s->x,s->y,s->flags,s->active,s->pointer_page,s->end_page,s->write_offset,s->mode);
        fprintf(stderr,"original pc=%04x cycle=%llu AXYF=%02x/%02x/%02x/%02x RAM=%u/%u/%u/%u/%u\n",
            m->cpu.pc,(unsigned long long)m->master_cycles,m->cpu.a,m->cpu.x,m->cpu.y,m->cpu.p,
            m->ram[sym[ACTIVE]],m->ram[sym[POINTER]+1u],m->ram[sym[END]],m->ram[sym[OFFSET]],m->ram[sym[MODE]]);exit(1);
    }
}
/* Independent original opcodes, with all binary P inputs and complete byte
 * inputs. This detects losing I/V/U at loads, shifts, CMP and index updates;
 * the original CPU computes the expected flags, not a copied formula. */
static void flag_vectors(const uint8_t *code,size_t size)
{
    static const unsigned offsets[]={5,9,14,16,19,23,47,50,52,54,130};
    static const uint8_t operands[]={0,1,127,128,255};
    uint8_t bytes[8224];Atari8MptBank bank;
    size_t bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);
    CHECK(m&&atari8_machine_init(m,false,false,48000,true,NULL,NULL));
    m->count_only=true;load(m,code,size);unsigned cases=0;
    for(unsigned flags=0;flags<256;++flags){
        if((flags&0x38u)!=0x20u)continue;
        for(unsigned op=0;op<sizeof offsets/sizeof offsets[0];++op)
        for(unsigned value=0;value<256;++value)
        for(unsigned operand=0;operand<(offsets[op]==54u?5u:1u);++operand){
            Atari8MptMd1Exec state;Atari8MptMd1ExecFrame frame;
            CHECK(atari8_mpt_md1_exec_open(&state,&bank,(uint16_t)sym[INIT],0,false)==ATARI8_MPT_OK);
            state.pc=(uint16_t)(sym[J7]+offsets[op]);state.flags=(uint8_t)flags;
            state.a=(uint8_t)value;state.x=(uint8_t)(value^0x55u);
            state.y=offsets[op]==14u?5u:(uint8_t)value;
            state.pointer_page=offsets[op]==14u?0u:(uint8_t)value;
            state.end_page=operands[operand];state.write_offset=(uint8_t)(2u*(value%4u));state.mode=(uint8_t)(value&1u);
            m->ram[sym[POINTER]]=0;m->ram[sym[POINTER]+1u]=state.pointer_page;
            m->ram[sym[END]]=state.end_page;m->ram[sym[ACTIVE]]=state.active;
            m->ram[sym[OFFSET]]=state.write_offset;m->ram[sym[MODE]]=state.mode;m->ram[5]=(uint8_t)value;
            atari8_cpu_init(&m->cpu,m->cpu.read,m->cpu.write,m,state.pc);
            m->cpu.a=state.a;m->cpu.x=state.x;m->cpu.y=state.y;m->cpu.p=state.flags;
            m->master_cycles=0;
            CHECK(atari8_mpt_md1_exec_step(&state,guest,m,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
            compare(&state,m,cases);++cases;
        }
    }
    free(m);
    printf("PASS: original MD1 full-P instruction vectors: %u exact register/flag/cycle/RAM states, 32 binary P inputs, all byte inputs and five CMP operands\n",cases);
}
static bool stack_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{(void)cycle;return atari8_mpt_md1_stack_read(context,address,out);}
static void stack_read_vectors(const uint8_t *code,size_t size)
{
    uint8_t bytes[8224],seed[256];Atari8MptBank bank;Atari8MptMd1Stack stack;
    size_t bs=mpt_md1_fixture_bank(bytes,2);unsigned cases=0;
    for(unsigned i=0;i<256;++i)seed[i]=(uint8_t)(i*73u+19u);
    CHECK(atari8_mpt_md1_stack_open(&stack,seed,0xfd)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,false,false,48000,true,NULL,NULL));
    m->count_only=true;load(m,code,size);memcpy(m->ram+0x100,seed,256);
    m->ram[sym[POINTER]]=0;m->ram[sym[POINTER]+1u]=1;
    m->ram[sym[END]]=2;m->ram[sym[ACTIVE]]=2;m->ram[sym[OFFSET]]=0;m->ram[sym[MODE]]=1;
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant){
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        for(unsigned refresh=0;refresh<2;++refresh)for(unsigned phase=0;phase<114;++phase)
        for(unsigned y=0;y<256;++y)for(unsigned load_index=0;load_index<2;++load_index){
            Atari8MptMd1Exec state;Atari8MptMd1ExecFrame frame;
            CHECK(atari8_mpt_md1_exec_open(&state,&bank,(uint16_t)sym[INIT],phase,refresh!=0)==ATARI8_MPT_OK);
            state.pc=(uint16_t)(sym[J7]+(load_index?34u:14u));state.pointer_page=1;state.end_page=2;
            state.active=2;state.a=0x55;state.x=0;state.y=(uint8_t)y;state.flags=0x65;
            atari8_cpu_init(&m->cpu,m->cpu.read,m->cpu.write,m,state.pc);
            m->cpu.a=state.a;m->cpu.x=state.x;m->cpu.y=state.y;m->cpu.p=state.flags;
            m->master_cycles=phase;m->sap_host_scheduled=refresh!=0;
            CHECK(atari8_mpt_md1_exec_step(&state,stack_guest,&stack,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);compare(&state,m,cases);
            CHECK(state.a==seed[y]);++cases;
        }
    }
    free(m);printf("PASS: original MD1 physical stack loads: %u exact instruction states, all 256 addresses, both LDA sites, D8/D15 and all raw/refresh phases\n",cases);
}
typedef struct {int16_t frames[8192][2];size_t count;Atari8MptPcmEvent events[16];unsigned writes;} Capture;
static void capture_pcm(void *context,const int16_t pcm[2])
{Capture *c=context;CHECK(c->count<8192);memcpy(c->frames[c->count++],pcm,sizeof c->frames[0]);}
static void capture_write(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{Capture *c=context;CHECK(c->writes<16);c->events[c->writes++]=(Atari8MptPcmEvent){cycle,address,value};}
static void window(Atari8MptPcm *audio,Atari8Machine *m,Capture *c,uint64_t *total)
{
    int16_t pcm[37][2];size_t count,index=0;Atari8MptResult r;
    do{r=atari8_mpt_pcm_read(audio,pcm,37,&count);CHECK(index+count<=c->count);
        CHECK(!memcmp(pcm,c->frames+index,count*sizeof pcm[0]));
        if(hash_pcm){for(size_t i=0;i<count;++i)expected_hash=hash_frame(expected_hash,c->frames[index+i]);expected_frames+=count;}
        index+=count;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF&&index==c->count&&audio->cycle==m->master_cycles);
    CHECK(!memcmp(&audio->core,&m->core,sizeof audio->core)&&!memcmp(&audio->pcm,&m->pcm,sizeof audio->pcm));
    *total+=index;c->count=0;c->writes=0;
}
static void until(Atari8Machine *m,uint64_t end)
{while(m->master_cycles<end)CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);CHECK(m->master_cycles==end);}
static void stack_compare(const Atari8MptMd1Stack *s,const Atari8Machine *m,uint64_t calls)
{
    CHECK(s->sp==m->cpu.sp);
    if(memcmp(s->bytes,m->ram+0x100,256))for(unsigned i=0;i<256;++i)if(s->bytes[i]!=m->ram[0x100u+i]){
        fprintf(stderr,"STACK mismatch calls=%llu pc=%04x address=%04x native=%02x original=%02x SP=%02x\n",
            (unsigned long long)calls,m->cpu.pc,0x100u+i,s->bytes[i],m->ram[0x100u+i],s->sp);exit(1);
    }
}
static void resident_compare(const Atari8MptMd1Resident *s,const Atari8MptMd1Exec *e,
    const Atari8Machine *m,uint64_t calls,bool full)
{
    const unsigned live[]={0x918,0x91a,0x91b};
    for(unsigned i=0;i<(full?ATARI8_MPT_MD1_RESIDENT_SIZE:3u);++i){
        uint16_t address=(uint16_t)(s->address+(full?i:live[i]));uint8_t value;
        CHECK(atari8_mpt_md1_resident_read(s,e,address,&value));
        if(value!=m->ram[address]){fprintf(stderr,"RESIDENT mismatch calls=%llu pc=%04x address=%04x native=%02x original=%02x\n",
            (unsigned long long)calls,m->cpu.pc,address,value,m->ram[address]);exit(1);}
    }
}
typedef struct {const Atari8MptMd1Resident *resident;const Atari8MptMd1Exec *sampler;} ResidentGuest;
static bool resident_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *out)
{(void)cycle;ResidentGuest *g=context;return atari8_mpt_md1_resident_read(g->resident,g->sampler,address,out);}
static void resident_load_vectors(const uint8_t *code,size_t size)
{
    uint8_t music[4096],bytes[8224];Atari8Mpt module;Atari8MptBank bank;unsigned cases=0;
    size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant){
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        Atari8MptMd1Player player;CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,64)==ATARI8_MPT_OK);
        Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,false,false,48000,true,NULL,NULL));
        m->count_only=true;load(m,code,size);uint8_t cold[ATARI8_MPT_MD1_RESIDENT_SIZE];memcpy(cold,m->ram+sym[PLAY]-3u,sizeof cold);
        Atari8MptMd1Resident resident;CHECK(atari8_mpt_md1_resident_open(&resident,cold,sizeof cold,(uint16_t)sym[PLAY],&player)==ATARI8_MPT_OK);
        CHECK(atari8_machine_load(m,module.load_address,music+6,ms-6));CHECK(atari8_machine_load(m,0x3000,bytes,32));
        const unsigned commands[]={0,3,2};
        for(unsigned i=0;i<3;++i){unsigned cmd=commands[i];m->cpu.a=(uint8_t)cmd;
            m->cpu.x=cmd==3?0x30:(cmd==0?(uint8_t)(module.load_address>>8):0);m->cpu.y=cmd==0?(uint8_t)module.load_address:0;
            CHECK(atari8_machine_call(m,(uint16_t)sym[INIT],200000)==ATARI8_MACHINE_OK);}
        m->ram[0x100u|m->cpu.sp--]=0xff;m->ram[0x100u|m->cpu.sp--]=0xfe;
        m->cpu.a=5;m->cpu.x=variant==ATARI8_MPT_D15;m->cpu.y=0;m->cpu.pc=(uint16_t)sym[INIT];
        while(m->cpu.pc!=sym[J7])CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        m->ram[sym[POINTER]]=0;m->ram[sym[ACTIVE]]=2;m->ram[sym[OFFSET]]=6;
        for(unsigned refresh=0;refresh<2;++refresh)for(unsigned phase=0;phase<114;++phase)
        for(unsigned offset=0;offset<ATARI8_MPT_MD1_RESIDENT_SIZE;++offset)for(unsigned load_index=0;load_index<2;++load_index){
            uint16_t address=(uint16_t)(resident.address+offset);Atari8MptMd1Exec e;Atari8MptMd1ExecFrame frame;
            CHECK(atari8_mpt_md1_exec_open(&e,&bank,(uint16_t)sym[INIT],phase,refresh!=0)==ATARI8_MPT_OK);
            e.pc=(uint16_t)(sym[J7]+(load_index?34u:14u));e.pointer_page=(uint8_t)(address>>8);e.y=(uint8_t)address;
            e.active=2;e.write_offset=6;e.flags=0x65;m->ram[sym[POINTER]+1u]=e.pointer_page;
            atari8_cpu_init(&m->cpu,m->cpu.read,m->cpu.write,m,e.pc);m->cpu.a=e.a;m->cpu.x=e.x;m->cpu.y=e.y;m->cpu.p=e.flags;
            m->master_cycles=phase;m->sap_host_scheduled=refresh!=0;ResidentGuest g={&resident,&e};
            CHECK(atari8_mpt_md1_exec_step(&e,resident_guest,&g,&frame)==ATARI8_MPT_OK);
            CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);compare(&e,m,cases);++cases;
        }
        free(m);
    }
    printf("PASS: original MD1 physical resident loads: %u exact instruction states, all 2336 addresses, both LDA sites, D8/D15 and all raw/refresh phases\n",cases);
}
static unsigned real_calls=1000;static bool real_track0;
#include "atari8_mpt_finite_reference.h"
static void run_pcm(const uint8_t *code,size_t size,const uint8_t *real_music,size_t real_ms,
    const uint8_t *real_bank,size_t real_bs,Atari8MptVariant real_variant,unsigned header_address)
{
    unsigned cases=0;uint64_t total_frames=0,calls=0,samples=0,late=0,stack_checks=0,resident_checks=0;bool seen[136]={0},seen_j5=false;const unsigned periods[]={1,37,memory_mode?250u:156u,memory_mode?256u:262u,memory_mode?266u:312u};
    for(unsigned initial_mode=0;initial_mode<(memory_mode?2u:1u);++initial_mode)
    for(unsigned variant=real_music?real_variant:ATARI8_MPT_D8;variant<=(unsigned)(real_music?real_variant:ATARI8_MPT_D15);++variant)
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned ntsc=0;ntsc<2;++ntsc)
    for(unsigned random=0;random<2;++random)for(unsigned grid=0;grid<5;++grid)
    for(unsigned phase=0;phase<((grid==2u&&random&&refresh&&!ntsc)?114u:1u);++phase){
        if(public_oracle&&(!refresh||(phase!=0u&&phase!=1u&&phase!=37u&&phase!=113u)))continue;
        if(real_music&&(!refresh||ntsc||random||grid!=4u))continue;
        if(memory_mode&&(grid==0u||random))continue;
        hash_pcm=false;record_guest=false;guest_count=0;
        uint8_t music[4096],bytes[8224];size_t ms=real_music?real_ms:mpt_md1_control_music(music,random!=0);
        size_t bs=real_bank?real_bs:mpt_md1_fixture_bank(bytes,2);
        const uint8_t *music_data=real_music?real_music:music,*bank_data=real_bank?real_bank:bytes;
        Atari8Mpt module;Atari8MptBank bank;Atari8MptMd1Player player;Atari8MptPcm audio;
        CHECK(atari8_mpt_parse(music_data,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bank_data,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        unsigned guest_header=header_address;uint8_t initial_low_ram[0xec]={0};
        if(memory_mode||public_oracle){
            Atari8MptLoadPlan plan;CHECK(atari8_mpt_load_plan(&module,&bank,&plan)==ATARI8_MPT_OK);
            CHECK(plan.module_address==module.load_address&&plan.bank_page==(bank.samples[0].address>>8));
            guest_header=plan.bank_address;
            if(initial_mode)for(unsigned byte=0;byte<sizeof initial_low_ram;++byte)
                initial_low_ram[byte]=(uint8_t)(byte*73u+19u);
        }

        unsigned start=0;
        const char *song=getenv("MD1_ORACLE_SUBSONG");
        if(song){
            CHECK(real_music && public_oracle);
            char *end;unsigned long index=strtoul(song,&end,10);
            Atari8MptSongs songs;
            CHECK(*song && !*end && atari8_mpt_songs(&module,&songs)==ATARI8_MPT_OK && index<songs.count);
            start=songs.positions[index];
            printf("MD1 subsong %lu/%u start=%u\n",index,songs.count,start);
        }
        CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,start,real_music?real_calls:64u)==ATARI8_MPT_OK);
        if(real_music&&real_track0)CHECK(atari8_mpt_sequence_set_end_policy(&player.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_pcm_open(&audio,48000,ntsc!=0,true,public_oracle||random!=0)==ATARI8_MPT_OK);
        Capture capture={0};Atari8Machine *m=calloc(1,sizeof *m);
        CHECK(m&&atari8_machine_init(m,ntsc!=0,false,48000,true,capture_pcm,&capture));
        m->sap_host_scheduled=refresh!=0;m->nonlinear_mix=public_oracle||random!=0;
        if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,48000,1,true));
        atari8_pcm_set_band_limited(&m->pcm,true);
        m->observe_pokey_write=capture_write;m->observer_context=&capture;load(m,code,size);
        uint8_t cold[ATARI8_MPT_MD1_RESIDENT_SIZE];memcpy(cold,m->ram+sym[PLAY]-3u,sizeof cold);
        Atari8MptMd1Resident resident;
        CHECK(atari8_mpt_md1_resident_open(&resident,cold,sizeof cold,(uint16_t)sym[PLAY],&player)==ATARI8_MPT_OK);
        if(memory_mode)memcpy(m->ram,initial_low_ram,sizeof initial_low_ram);
        CHECK(atari8_machine_load(m,module.load_address,music_data+6,ms-6));CHECK(atari8_machine_load(m,(uint16_t)guest_header,bank_data,32));
        for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
        const unsigned commands[]={0,3,2};
        Atari8MptMd1Stack stack;CHECK(atari8_mpt_md1_stack_open(&stack,NULL,m->cpu.sp)==ATARI8_MPT_OK);
        for(unsigned i=0;i<3;++i){unsigned cmd=commands[i];m->cpu.a=(uint8_t)cmd;
            m->cpu.x=cmd==3?(uint8_t)(guest_header>>8):(cmd==0?(uint8_t)(module.load_address>>8):(uint8_t)start);m->cpu.y=cmd==0?(uint8_t)module.load_address:(cmd==3?(uint8_t)guest_header:0);
            if(cmd==3){Atari8MptSamplerInitFrame frame;CHECK(atari8_mpt_sampler_init_queue(&audio,3,m->cpu.x,(uint16_t)sym[INIT],audio.cycle,refresh!=0,&frame)==ATARI8_MPT_OK);}
            else{Atari8MptInitFrame frame;CHECK((refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,cmd,module.load_address,(uint16_t)sym[INIT],audio.cycle,&frame)==ATARI8_MPT_OK);}
            CHECK(atari8_machine_call(m,(uint16_t)sym[INIT],200000)==ATARI8_MACHINE_OK);window(&audio,m,&capture,&total_frames);
            CHECK(atari8_mpt_md1_stack_init_call(&stack,cmd,(uint16_t)sym[INIT],0xffff)==ATARI8_MPT_OK);
            stack_compare(&stack,m,0);++stack_checks;
        }
        Atari8MptSamplerInitFrame init;CHECK(atari8_mpt_sampler_init_queue(&audio,5,variant==ATARI8_MPT_D15,(uint16_t)sym[INIT],audio.cycle,refresh!=0,&init)==ATARI8_MPT_OK);
        m->ram[0x100u|m->cpu.sp]=0xff;--m->cpu.sp;m->ram[0x100u|m->cpu.sp]=0xfe;--m->cpu.sp;
        m->cpu.pc=(uint16_t)sym[INIT];m->cpu.a=5;m->cpu.x=variant==ATARI8_MPT_D15;m->cpu.y=0;
        until(m,init.end_cycle);CHECK(m->cpu.pc==sym[J7]);window(&audio,m,&capture,&total_frames);
        CHECK(atari8_mpt_md1_stack_sampler(&stack,(uint16_t)sym[INIT],0xffff)==ATARI8_MPT_OK);
        stack_compare(&stack,m,0);++stack_checks;
        uint8_t wrapper[]={0x08,0x48,0x8a,0x48,0x98,0x48,0x20,(uint8_t)sym[PLAY],(uint8_t)(sym[PLAY]>>8),0x68,0xa8,0x68,0xaa,0x68,0x40};
        uint16_t wrapper_address=memory_mode&&initial_mode?0x2f8u:0x200u;
        CHECK(atari8_machine_load(m,wrapper_address,wrapper,sizeof wrapper));
        Atari8MptMd1Run run;uint64_t first=audio.cycle+(memory_mode?74u:real_music?111u:((grid==2u&&random&&refresh&&!ntsc)?phase:(grid*37u)%114u));
        CHECK(atari8_mpt_md1_run_open(&run,&bank,(uint16_t)sym[INIT],audio.cycle,first,periods[grid],refresh!=0)==ATARI8_MPT_OK);
        run.sampler.flags|=atari8_mpt_init_overflow(module.load_address);
        resident_compare(&resident,&run.sampler,m,0,true);++resident_checks;
        guest_resident=&resident;guest_sampler=&run.sampler;
        Atari8MptBassTable bass={m->ram+sym[BASS_LOW],m->ram+sym[BASS_HIGH],256};
        Atari8MptMd1PlaySchedule profile={{0,0,(uint16_t)sym[PLAY],(uint16_t)sym[BASS_LOW],(uint16_t)sym[BASS_HIGH],refresh!=0},{&bank,(uint16_t)guest_header},0};
        uint64_t reference_deadline=first,reference_period=(uint64_t)periods[grid]*114u;
        Atari8MptMd1StreamConfig stream_config={0};stream_config.bass=bass;
        stream_config.wrapper_address=wrapper_address;
        stream_config.resident=cold;stream_config.resident_size=sizeof cold;
        stream_config.call_limit=real_music?real_calls:64u;stream_config.first_play_delay=first-audio.cycle;
        stream_config.start_position=start;stream_config.rate=48000;stream_config.scanlines=periods[grid];stream_config.init_address=(uint16_t)sym[INIT];
        stream_config.end_policy=real_music&&real_track0?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;
        stream_config.play_address=(uint16_t)sym[PLAY];stream_config.bass_low_address=(uint16_t)sym[BASS_LOW];
        stream_config.bass_high_address=(uint16_t)sym[BASS_HIGH];stream_config.ntsc=ntsc!=0;
        stream_config.dc_block=true;stream_config.nonlinear=public_oracle||random!=0;stream_config.refresh=refresh!=0;
        stream_config.guest_read=memory_mode?NULL:recorded_guest;
        stream_config.initial_low_ram=memory_mode?initial_low_ram:NULL;
        hash_pcm=true;record_guest=true;expected_hash=UINT64_C(14695981039346656037);expected_frames=0;
        Atari8MptMd1ZeroPage workspace;CHECK(atari8_mpt_md1_zero_page_open(&workspace,memory_mode?initial_low_ram:NULL,(uint16_t)guest_header)==ATARI8_MPT_OK);
        bool reference_stopped=false,reference_finite=false;
        const char *reference_end="limit";
        for(unsigned step=0;;++step){
            CHECK((uint64_t)step<(real_music?(uint64_t)real_calls*25000u:1000000u));Atari8MptMd1RunFrame predicted;uint16_t saved_pc=m->cpu.pc;uint8_t saved_sp=m->cpu.sp;
            CHECK(run.next_play==reference_deadline&&run.music_stopped==reference_stopped);
            uint64_t deadline=reference_deadline,entry=m->master_cycles;
            bool reference_due=!reference_stopped&&entry>=reference_deadline;
            /* Finite container policy, independently located in original
             * driver RAM before the next PLAY, not inferred from native EOF. */
            if(real_music&&real_track0&&reference_due&&calls&&m->ram[sym[ROW]]>=module.pattern_rows&&
               m->ram[sym[TIMER]]==1u&&(m->ram[sym[POSITION]]==(uint8_t)module.track_length[0]||atari8_mpt_reference_reserved_track0(music_data,ms,m->ram[sym[POSITION]]))){
                Atari8MptMd1RunFrame boundary;
                CHECK(atari8_mpt_md1_run_next(&run,&player,&audio,&bass,&profile,guest,m,&boundary)==ATARI8_MPT_EOF&&
                    player.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0&&run.sampler.cycle==m->master_cycles);
                reference_finite=true;reference_end=atari8_mpt_reference_reserved_track0(music_data,ms,m->ram[sym[POSITION]])?"track0-reserved":"track0";break;
            }
            if(real_music&&reference_due&&player.sequence.calls==real_calls){
                Atari8MptMd1Run saved=run;Atari8MptMd1Player previous=player;Atari8MptPcm prior=audio;
                Atari8MptMd1RunFrame guard;memset(&predicted,0xa5,sizeof predicted);guard=predicted;
                CHECK(atari8_mpt_md1_run_next(&run,&player,&audio,&bass,&profile,guest,m,&predicted)==ATARI8_MPT_LIMIT);
                CHECK(!memcmp(&saved,&run,sizeof run)&&!memcmp(&previous,&player,sizeof player)&&
                    !memcmp(&prior,&audio,sizeof audio)&&!memcmp(&guard,&predicted,sizeof predicted));break;
            }
            Atari8MptMd1Exec stack_entry=run.sampler;Atari8MptMd1Player stack_player=player;
            Atari8MptResult r=atari8_mpt_md1_run_next(&run,&player,&audio,&bass,&profile,guest,m,&predicted);
            if(r==ATARI8_MPT_EOF){
                if(run.sampler.returned){
                    CHECK(run.music_stopped&&reference_stopped&&m->ram[sym[MODE]]==0&&m->cpu.pc==0xffffu);
                    if(real_music){reference_finite=true;reference_end="stop";}
                }
                else CHECK(real_music&&player.sequence.calls==real_calls&&!player.sequence.playing&&
                    run.sampler.pc==m->cpu.pc&&run.sampler.cycle==m->master_cycles);
                break;
            }
            if(r!=ATARI8_MPT_OK||predicted.is_music!=reference_due)fprintf(stderr,"RUN mismatch result=%u due=%u calls=%llu sequence=%llu pc=%04x cycle=%llu active=%u page=%u y=%u\n",(unsigned)r,reference_due,(unsigned long long)calls,(unsigned long long)player.sequence.calls,run.sampler.pc,(unsigned long long)run.sampler.cycle,run.sampler.active,run.sampler.pointer_page,run.sampler.y);
            CHECK(r==ATARI8_MPT_OK&&predicted.is_music==reference_due);
            if(predicted.is_music){
                CHECK(entry>=deadline);late+=entry>deadline;
                uint16_t pc_offset=(uint16_t)(saved_pc-sym[J7]);
                if(pc_offset<136u)seen[pc_offset]=true;else{CHECK(pc_offset==65507u);seen_j5=true;}
                m->ram[0x100u|m->cpu.sp]=(uint8_t)(saved_pc>>8);--m->cpu.sp;
                m->ram[0x100u|m->cpu.sp]=(uint8_t)saved_pc;--m->cpu.sp;m->cpu.pc=wrapper_address;
                until(m,predicted.entry_cycle);CHECK(m->cpu.pc==sym[PLAY]);
                until(m,predicted.music.return_cycle);
                if(m->cpu.pc!=(uint16_t)(wrapper_address+9u)){fprintf(stderr,"PLAY return mismatch calls=%llu pc=%04x entry=%llu return=%llu raw=%u phase=%u AXYF=%02x/%02x/%02x/%02x\n",(unsigned long long)calls,m->cpu.pc,(unsigned long long)predicted.entry_cycle,(unsigned long long)predicted.music.return_cycle,refresh,(unsigned)(entry%114u),m->cpu.a,m->cpu.x,m->cpu.y,m->cpu.p);}
                CHECK(m->cpu.pc==(uint16_t)(wrapper_address+9u));
                until(m,predicted.end_cycle);CHECK(m->cpu.pc==saved_pc&&m->cpu.sp==saved_sp);
                CHECK(capture.writes==predicted.music.frame.music.write_count);
                for(unsigned w=0;w<capture.writes;++w)CHECK(capture.events[w].cycle==predicted.music.writes[w].cycle&&
                    capture.events[w].address==predicted.music.writes[w].address&&capture.events[w].value==predicted.music.writes[w].value);
                reference_deadline+=reference_period;
                reference_stopped=m->ram[sym[MODE]]==0;
                CHECK(atari8_mpt_md1_zero_page_play(&workspace,&player,&predicted.music.frame)==ATARI8_MPT_OK);
                ++calls;
            }else{
                CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
                CHECK(capture.writes==(unsigned)predicted.instruction.has_write);
                if(predicted.instruction.has_write){CHECK(capture.events[0].cycle==predicted.end_cycle&&
                    capture.events[0].address==predicted.instruction.address&&capture.events[0].value==predicted.instruction.value);++samples;}
            }
            CHECK((predicted.is_music?atari8_mpt_md1_stack_play(&stack,&stack_entry,&stack_player,
                &predicted.music.frame,(uint16_t)sym[PLAY],wrapper_address):
                atari8_mpt_md1_stack_step(&stack,&stack_entry,&predicted.instruction))==ATARI8_MPT_OK);
            if(predicted.is_music){CHECK(atari8_mpt_md1_resident_play(&resident,&stack_player,&player,&predicted.music.frame)==ATARI8_MPT_OK);++resident_checks;}
            resident_compare(&resident,&run.sampler,m,calls,predicted.is_music);
            stack_compare(&stack,m,calls);++stack_checks;
            if(!run.sampler.returned)compare(&run.sampler,m,step);
            for(unsigned address=0xec;address<256u;++address){uint8_t value;
                CHECK(atari8_mpt_md1_zero_page_read(&workspace,&run.sampler,(uint16_t)address,&value));
                if(value!=m->ram[address]){fprintf(stderr,"WORKSPACE mismatch address=%04x expected=%02x actual=%02x calls=%llu pc=%04x\n",address,value,m->ram[address],(unsigned long long)calls,m->cpu.pc);exit(1);}}

            window(&audio,m,&capture,&total_frames);
        }
        hash_pcm=false;record_guest=false;
        if(real_music)printf("Original MD1 boundary: %s, calls=%llu frames=%llu\n",reference_end,(unsigned long long)calls,(unsigned long long)expected_frames);
        Atari8MptMd1Stream *stream=NULL;
        CHECK(atari8_mpt_md1_stream_open(&stream,&module,&bank,&stream_config,NULL)==ATARI8_MPT_OK);
        if(memory_mode)memset(initial_low_ram,0xa5,sizeof initial_low_ram);
        uint64_t actual_hash=UINT64_C(14695981039346656037),actual_frames=0;
#ifdef MD1_PUBLIC_ORACLE
        int16_t last_frame[2]={0};
#endif
        while(actual_frames<expected_frames){
            int16_t pcm[37][2];size_t n;uint64_t left=expected_frames-actual_frames;
            CHECK(atari8_mpt_md1_stream_read(stream,pcm,left>37u?37u:(size_t)left,&n)==ATARI8_MPT_OK&&n);
            for(size_t i=0;i<n;++i){actual_hash=hash_frame(actual_hash,pcm[i]);}
            actual_frames+=n;
#ifdef MD1_PUBLIC_ORACLE
            memcpy(last_frame,pcm[n-1u],sizeof last_frame);
#endif
        }
        CHECK(actual_hash==expected_hash&&atari8_mpt_md1_stream_tell(stream)==expected_frames);
        int16_t tail[1][2];size_t n;
        CHECK(atari8_mpt_md1_stream_read(stream,tail,1,&n)==(real_music&&!reference_finite?ATARI8_MPT_LIMIT:ATARI8_MPT_EOF)&&!n);
        if(memory_mode||public_oracle){
            CHECK(atari8_mpt_md1_stream_reset(stream)==ATARI8_MPT_OK);
            actual_hash=UINT64_C(14695981039346656037);actual_frames=0;
            while(actual_frames<expected_frames){int16_t pcm[37][2];size_t produced;uint64_t left=expected_frames-actual_frames;
                CHECK(atari8_mpt_md1_stream_read(stream,pcm,left>37u?37u:(size_t)left,&produced)==ATARI8_MPT_OK&&produced);
                for(size_t i=0;i<produced;++i)actual_hash=hash_frame(actual_hash,pcm[i]);
                actual_frames+=produced;}
            CHECK(actual_hash==expected_hash);
        }
#ifdef MD1_PUBLIC_ORACLE
        CHECK(expected_frames&&atari8_mpt_md1_stream_seek(stream,expected_frames-1u)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_stream_tell(stream)==expected_frames-1u);
        CHECK(atari8_mpt_md1_stream_read(stream,tail,1,&n)==ATARI8_MPT_OK&&n==1u&&!memcmp(tail[0],last_frame,sizeof last_frame));
        CHECK(atari8_mpt_md1_stream_read(stream,tail,1,&n)==(real_music&&!reference_finite?ATARI8_MPT_LIMIT:ATARI8_MPT_EOF)&&!n);
        if(real_music)printf("PASS: real MD1 public boundary: end=%s calls=%llu frames=%llu, reset and tail seek\n",reference_end,(unsigned long long)player.sequence.calls,(unsigned long long)expected_frames);
#endif
        guest_resident=NULL;guest_sampler=NULL;atari8_mpt_md1_stream_close(stream);++cases;free(m);
    }
    if(public_oracle)puts("Oracle target: public MD1 registry/decoder API, owned memory without guest replay, refreshed nonlinear profile");
    free(guest_reads);guest_reads=NULL;guest_capacity=guest_count=0;
    CHECK(calls&&(real_music||(samples&&late)));unsigned pcs=seen_j5;for(unsigned i=0;i<136;++i)pcs+=seen[i];
    printf("PASS: original MD1 full stack: %u configurations, %llu complete 256-byte/SP comparisons at INIT/instruction/PLAY boundaries\n",cases,(unsigned long long)stack_checks);
    printf("PASS: original MD1 resident: %u configurations, %llu complete 2336-byte comparisons at INIT/PLAY, live sampler fields every instruction, %llu own resident reads\n",cases,(unsigned long long)resident_checks,(unsigned long long)resident_reads);
    if(memory_mode){
        if(!public_oracle)CHECK(memory_reads&&memory_nonzero&&workspace_reads&&workspace_nonzero);
        printf("PASS: original MD1 owned zero page: %u configurations, %llu calls, %llu exact frames, %llu guest reads/%llu nonzero, %llu workspace reads/%llu nonzero; complete live workspace every instruction, matching canonical bank header, cold/nonzero initial RAM, copied seed, native stream PCM/reset without guest replay\n",cases,(unsigned long long)calls,(unsigned long long)total_frames,(unsigned long long)memory_reads,(unsigned long long)memory_nonzero,(unsigned long long)workspace_reads,(unsigned long long)workspace_nonzero);
    }else
    printf("PASS: original MD1 automatic callback grid/PCM%s: %u configurations, %llu calls, %llu DAC writes, %llu exact frames, %llu delayed entries, %u callback PCs; cold native INIT, D8/D15, PAL/exact NTSC, raw/refresh, own RANDOM, preserving wrapper, instruction-boundary grid; fixture STOP or bounded real prefix; owning stream PCM hash/EOF/LIMIT also verified; external guest trace only for private target; explicit profile, no pin-level IRQ/full dispatcher claim\n",
        real_music?" (bounded real module)":"",cases,(unsigned long long)calls,(unsigned long long)samples,(unsigned long long)total_frames,(unsigned long long)late,pcs);
}

int main(int argc,char **argv)
{
    const char *policy=getenv("MD1_ORACLE_END");
    if(policy){CHECK(argc==7&&(!strcmp(policy,"track0")||!strcmp(policy,"strict")));real_track0=!strcmp(policy,"track0");}
    const char *limit=getenv("MD1_ORACLE_CALL_LIMIT");
    if(limit){
        CHECK(argc==7 && limit[0]>='0' && limit[0]<='9');
        char *end;unsigned long value=strtoul(limit,&end,10);
        CHECK(!*end && value>0 && value<=100000);
        real_calls=(unsigned)value;
        printf("MD1 real verification budget=%u\n",real_calls);
        fflush(stdout);
    }
    CHECK(argc==3||argc==4||argc==7);size_t size;uint8_t *code=file(argv[1],&size);labels(argv[2]);
    CHECK(sym[J7]==sym[INIT]+0xb3u);
    if(argc==4){CHECK(!strcmp(argv[3],"run")||!strcmp(argv[3],"run-memory"));memory_mode=!strcmp(argv[3],"run-memory");run_pcm(code,size,NULL,0,NULL,0,ATARI8_MPT_D8,0x3000);free(code);return 0;}
    if(argc==7){
        CHECK(!strcmp(argv[3],"song"));Atari8MptVariant variant;CHECK(atari8_mpt_variant(argv[5],&variant)==ATARI8_MPT_OK);
        size_t ms,bs;uint8_t *music=file(argv[4],&ms),*bank=file(argv[6],&bs);
        Atari8Mpt module;Atari8MptBank parsed;
        CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_parse(bank,bs,variant,&parsed)==ATARI8_MPT_OK&&parsed.count);
        Atari8MptLoadPlan plan;CHECK(atari8_mpt_load_plan(&module,&parsed,&plan)==ATARI8_MPT_OK);
        uint8_t *module_image=malloc(plan.module_file_size),*bank_image=malloc(plan.bank_file_size);CHECK(module_image&&bank_image);
        size_t module_size,bank_size;
        CHECK(atari8_mpt_module_image(&module,plan.module_address,module_image,plan.module_file_size,&module_size)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_bank_image(&parsed,plan.bank_page,bank_image,plan.bank_file_size,&bank_size)==ATARI8_MPT_OK);
        run_pcm(code,size,module_image,module_size,bank_image,bank_size,variant,plan.bank_address);
        free(module_image);free(bank_image);free(music);free(bank);free(code);return 0;
    }
    unsigned cases=0;uint64_t instructions=0,writes=0,callbacks=0;
    flag_vectors(code,size);
    stack_read_vectors(code,size);
    resident_load_vectors(code,size);
    for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
    for(unsigned refresh=0;refresh<2;++refresh)for(unsigned phase=0;phase<114;++phase){
        uint8_t bytes[8224];size_t bs=mpt_md1_fixture_bank(bytes,2);Atari8MptBank bank;
        CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)variant,&bank)==ATARI8_MPT_OK);
        Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,false,false,48000,true,NULL,NULL));
        m->count_only=true;m->sap_host_scheduled=refresh!=0;load(m,code,size);
        CHECK(atari8_machine_load(m,0x3000,bytes,32));
        for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
        m->cpu.a=3;m->cpu.x=0x30;m->cpu.y=0;CHECK(atari8_machine_call(m,(uint16_t)sym[INIT],10000)==ATARI8_MACHINE_OK);
        unsigned wait=(phase+114u-(unsigned)(m->master_cycles%114u))%114u;CHECK(atari8_machine_idle(m,wait)==ATARI8_MACHINE_OK);
        Atari8MptSamplerInitFrame init;CHECK(atari8_mpt_sampler_init_plan(5,variant==ATARI8_MPT_D15,
            (uint16_t)sym[INIT],m->master_cycles,refresh!=0,&init)==ATARI8_MPT_OK);
        m->ram[0x100u|m->cpu.sp]=0xff;--m->cpu.sp;m->ram[0x100u|m->cpu.sp]=0xfe;--m->cpu.sp;
        m->cpu.pc=(uint16_t)sym[INIT];m->cpu.a=5;m->cpu.x=variant==ATARI8_MPT_D15;m->cpu.y=0;
        while(m->cpu.pc!=sym[J7])CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
        CHECK(m->master_cycles==init.end_cycle);
        Atari8MptMd1Exec state;CHECK(atari8_mpt_md1_exec_open(&state,&bank,(uint16_t)sym[INIT],init.end_cycle,refresh!=0)==ATARI8_MPT_OK);
        compare(&state,m,0);Write actual={0};m->observe_pokey_write=observe;m->observer_context=&actual;
        for(unsigned step=0;step<22000;++step){
            if(step==1||step==151||step==501||step==2001||step==7001){
                unsigned note=step==501?16u:(step==2001?2u:1u),channel=step%4u;Atari8Cpu saved=m->cpu;
                m->cpu.a=(uint8_t)(note-1u);m->cpu.x=(uint8_t)channel;
                CHECK(atari8_machine_call(m,(uint16_t)sym[TRIGGER],10000)==ATARI8_MACHINE_OK);
                m->cpu.pc=saved.pc;m->cpu.a=saved.a;m->cpu.x=saved.x;m->cpu.y=saved.y;m->cpu.p=saved.p;CHECK(m->cpu.sp==saved.sp);
                CHECK(atari8_mpt_md1_exec_trigger(&state,(uint8_t)note,channel)==ATARI8_MPT_OK);
                CHECK(atari8_mpt_md1_exec_pause(&state,m->master_cycles)==ATARI8_MPT_OK);++callbacks;
            }
            if(step==3001){m->ram[sym[ACTIVE]]=0;CHECK(atari8_mpt_md1_exec_cancel(&state)==ATARI8_MPT_OK);}
            if(step==20000){m->ram[sym[ACTIVE]]=m->ram[sym[MODE]]=m->ram[sym[OFFSET]]=0;CHECK(atari8_mpt_md1_exec_stop(&state)==ATARI8_MPT_OK);}
            compare(&state,m,step);actual.count=0;Atari8MptMd1ExecFrame predicted;
            CHECK(atari8_mpt_md1_exec_step(&state,guest,m,&predicted)==ATARI8_MPT_OK);
            CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);++instructions;
            CHECK(actual.count==(unsigned)predicted.has_write);
            if(predicted.has_write){CHECK(actual.cycle==predicted.end_cycle&&actual.address==predicted.address&&actual.value==predicted.value);++writes;}
            if(state.returned){CHECK(m->cpu.pc==0xffffu);CHECK(step>=20000);break;}
            compare(&state,m,step+1u);CHECK(step+1u<22000);
        }
        ++cases;free(m);
    }
    printf("PASS: original MD1 native instruction execution: %u configurations, %llu instructions, %llu exact DAC edges, %llu explicit callbacks; D8/D15, all refresh phases, registers/flags/RAM, page tails and inactive K1; callback time supplied, no automatic IRQ/PCM claim\n",
        cases,(unsigned long long)instructions,(unsigned long long)writes,(unsigned long long)callbacks);
    free(code);return 0;
}
