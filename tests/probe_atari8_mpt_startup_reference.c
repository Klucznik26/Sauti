/* External original MPT 2.4 instructions vs native mode-0 -> INIT -> PLAY.
 * CPU/POKEY/PCM are Sauti's; no independent renderer or full-dispatch claim.
 * No sampler instructions between calls: deliberately isolate the handoff. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "../src/decoders/retro/atari8/atari8_mpt_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_memory.h"
#include "mpt_startup_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {INIT,PLAY,J7,K2,BASS_LO,BASS_HI,PITCH_LO,PITCH_HI,DAC,IDLE,OWNER,INSTR_LO,INSTR_HI,VOLUME,ENV_AUDCTL,ENV_VOLUME,FREQ,CURSOR,COUNT};
static const char *const names[]={"INIT","PLAY","J7","K2","BSFRQL","BSFRQH","FRSMPL","FRSMPH","VOLSTB","RESSMP","KANSMP","ADRINL","ADRINH","VOLSMP","AUDZER","VOLUME","FREQ","LICSLP"};
static unsigned sym[COUNT];
static uint64_t frames,writes,calls,resident_checks,zero_page_checks,workspace_checks;static unsigned cases;
typedef struct {
    Atari8MptPcmEvent events[16];unsigned count;
    int16_t pcm[8192][2];size_t samples;
} Trace;
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void capture_write(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{
    Trace *t=context;CHECK(t->count<16);
    t->events[t->count++]=(Atari8MptPcmEvent){cycle,address,value};
}
static void capture_pcm(void *context,const int16_t frame[2])
{
    Trace *t=context;CHECK(t->samples<8192);
    memcpy(t->pcm[t->samples++],frame,sizeof t->pcm[0]);
}
static void compare(Atari8Machine *m,Atari8MptPcm *audio,Trace *t)
{
    CHECK(audio->end_cycle==m->master_cycles&&audio->count==t->count);
    for(unsigned i=0;i<t->count;++i){
        CHECK(audio->events[i].cycle==t->events[i].cycle);
        CHECK(audio->events[i].address==t->events[i].address&&audio->events[i].value==t->events[i].value);
    }
    int16_t pcm[8192][2];size_t n;
    CHECK(atari8_mpt_pcm_read(audio,pcm,8192,&n)==ATARI8_MPT_EOF);
    CHECK(n==t->samples&&!memcmp(pcm,t->pcm,n*sizeof pcm[0]));
    CHECK(!memcmp(&audio->core,&m->core,sizeof m->core)&&!memcmp(&audio->pcm,&m->pcm,sizeof m->pcm));
    frames+=n;writes+=t->count;t->count=0;t->samples=0;
}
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
            char *end;unsigned long value=strtoul(n==2?a:b,&end,16);
            CHECK(!*end&&value>0&&value<65536);sym[i]=(unsigned)value;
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
static void compare_resident(const Atari8MptResident *resident,const Atari8Machine *m)
{
    for(unsigned i=0;i<ATARI8_MPT_RESIDENT_SIZE;++i){
        uint16_t address=(uint16_t)(resident->address+i);uint8_t value;
        CHECK(atari8_mpt_resident_read(resident,address,&value));
        if(value!=m->ram[address]){
            fprintf(stderr,"resident address=%04x native=%02x original=%02x calls=%llu\n",
                address,value,m->ram[address],(unsigned long long)calls);exit(1);
        }
        ++resident_checks;
    }
}
static void compare_zero_page(const Atari8MptZeroPage *s,const Atari8Machine *m,bool full)
{
    for(unsigned address=0;address<256;++address){
        if(!full&&address>=0xf8u&&address<=0xfdu)continue;
        uint8_t value;CHECK(atari8_mpt_zero_page_read(s,(uint16_t)address,&value));
        if(value!=m->ram[address]){
            fprintf(stderr,"zero-page address=%02x native=%02x original=%02x calls=%llu\n",
                address,value,m->ram[address],(unsigned long long)calls);exit(1);
        }
        if(full)++zero_page_checks;else ++workspace_checks;
    }
}
static void run(const uint8_t *original,size_t original_size,unsigned variant,
    unsigned bank_variant,unsigned prefix,bool ntsc,bool refresh,unsigned rate)
{
    uint8_t music[4096],bytes[8224];size_t size=mpt_startup_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    unsigned off=word(music+6)-0x4000u+6u;
    if(prefix&1u)for(unsigned i=0;i<32;i+=2)music[off+i+1]=7; /* Timed RANDOM. */
    if(prefix==5||prefix==7){
        unsigned high=word(music+68)-0x4000u+6u;
        for(unsigned i=0;i<32;i+=2)music[high+i+1]=(uint8_t)(prefix==5?4:3);
    }
    if(prefix==5)for(unsigned ch=0;ch<2;++ch){
        unsigned pattern=word(music+0x46+ch*2u)-0x4000u+6u;
        music[pattern+2u]=0xfe; /* Only the high instrument-31 voices have notes. */
    }
    Atari8Mpt module;Atari8MptBank bank;Atari8MptEngine mode0;Atari8MptControlClock clock={0};
    CHECK(atari8_mpt_parse(music,size,(Atari8MptVariant)variant,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,(Atari8MptVariant)bank_variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_engine_open_mode0(&mode0,&module,0,100)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m);Trace trace={0};
    CHECK(atari8_machine_init(m,ntsc,false,rate,true,capture_pcm,&trace));m->sap_host_scheduled=refresh;
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
    atari8_pcm_set_band_limited(&m->pcm,true);
    m->observe_pokey_write=capture_write;m->observer_context=&trace;
    load(m,original,original_size);CHECK(atari8_machine_load(m,module.load_address,music+6,size-6));
    uint8_t cold[ATARI8_MPT_RESIDENT_SIZE];memcpy(cold,m->ram+sym[PLAY]-3u,sizeof cold);
    Atari8MptResident resident;
    CHECK(atari8_mpt_resident_open_mode0(&resident,cold,sizeof cold,(uint16_t)sym[PLAY],&mode0.sequence)==ATARI8_MPT_OK);
    const uint16_t header=0x20e0;
    for(unsigned a=0;a<0xecu;++a)m->ram[a]=(uint8_t)(a*29u+prefix);
    uint8_t initial_zero_page[256];memcpy(initial_zero_page,m->ram,256);
    Atari8MptZeroPage zero_page;
    CHECK(atari8_mpt_zero_page_open_mode0(&zero_page,initial_zero_page,header)==ATARI8_MPT_OK);
    CHECK(atari8_machine_load(m,header,bytes,32));
    Atari8MptPcm audio;CHECK(atari8_mpt_pcm_open(&audio,rate,ntsc,true,false)==ATARI8_MPT_OK);
    const unsigned commands[]={0,3,2};
    for(unsigned i=0;i<3;++i){
        unsigned command=commands[i];
        if(command==3){Atari8MptSamplerInitFrame f;
            CHECK(atari8_mpt_sampler_init_queue(&audio,3,header>>8,(uint16_t)sym[INIT],audio.cycle,refresh,&f)==ATARI8_MPT_OK);
        }else{Atari8MptInitFrame f;
            CHECK((refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,command,module.load_address,(uint16_t)sym[INIT],audio.cycle,&f)==ATARI8_MPT_OK);
        }
        m->cpu.a=(uint8_t)command;m->cpu.x=command==0?(uint8_t)(module.load_address>>8):command==3?(uint8_t)(header>>8):0;
        m->cpu.y=command==0?(uint8_t)module.load_address:command==3?(uint8_t)header:0;
        CHECK(atari8_machine_call(m,(uint16_t)sym[INIT],200000)==ATARI8_MACHINE_OK);compare(m,&audio,&trace);
    }
    compare_resident(&resident,m);compare_zero_page(&zero_page,m,true);
    Atari8MptBassTable bass={m->ram+sym[BASS_LO],m->ram+sym[BASS_HI],256};
    Atari8MptMd2Tables tables={m->ram+sym[PITCH_LO],m->ram+sym[PITCH_HI],m->ram+sym[DAC],256,256};
    for(unsigned i=0;i<prefix;++i){
        Atari8MptPlaySchedule s={audio.cycle,0,(uint16_t)sym[PLAY],(uint16_t)sym[BASS_LO],(uint16_t)sym[BASS_HI],refresh};
        Atari8MptEngine before=mode0;
        Atari8MptPlayFrame f;CHECK(atari8_mpt_play_pcm_step(&mode0,&clock,&audio,&bass,&s,&f)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_resident_mode0_play(&resident,&before,&mode0,&f.frame,&clock)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_zero_page_mode0_play(&zero_page,&mode0,&f.frame)==ATARI8_MPT_OK);
        CHECK(atari8_machine_call(m,(uint16_t)sym[PLAY],200000)==ATARI8_MACHINE_OK);compare(m,&audio,&trace);++calls;
        compare_resident(&resident,m);compare_zero_page(&zero_page,m,true);
        CHECK(clock.sample_owner==m->ram[sym[OWNER]]);
        CHECK(word(m->ram+sym[VOLUME]+1)==sym[DAC]+16u*clock.volume_level);
    }
    Atari8MptMd1Player md1;Atari8MptMd2Player md2;
    if(variant==ATARI8_MPT_MD1){
        CHECK(atari8_mpt_md1_player_from_mode0(&md1,&mode0,&clock,&bank)==ATARI8_MPT_OK);
    }else{
        Atari8MptWrite init;
        CHECK(atari8_mpt_md2_player_from_mode0(&md2,&mode0,&clock,&bank,(uint16_t)(sym[IDLE]+1),&tables,&init)==ATARI8_MPT_OK);
        CHECK(init.address==0xd207&&init.value==0x18);
    }
    unsigned command=variant==ATARI8_MPT_MD1?5:6;
    CHECK(atari8_mpt_resident_mode0_sampler_init(&resident,command,bank_variant==ATARI8_MPT_D15)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_zero_page_mode0_sampler_init(&zero_page,command,(uint16_t)(sym[IDLE]+1u))==ATARI8_MPT_OK);
    Atari8MptSamplerInitFrame init;
    CHECK(atari8_mpt_sampler_init_queue(&audio,command,bank_variant==ATARI8_MPT_D15,(uint16_t)sym[INIT],audio.cycle,refresh,&init)==ATARI8_MPT_OK);
    m->cpu.a=(uint8_t)command;m->cpu.x=bank_variant==ATARI8_MPT_D15;m->cpu.y=0;m->cpu.pc=(uint16_t)sym[INIT];
    for(unsigned steps=0;m->cpu.pc!=init.next_address;++steps){CHECK(steps<100);CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);}
    compare(m,&audio,&trace);compare_resident(&resident,m);compare_zero_page(&zero_page,m,true);
    CHECK(word(m->ram+sym[VOLUME]+1)==sym[DAC]+16u*clock.volume_level);
    if(variant==ATARI8_MPT_MD1){
        CHECK(md1.sampler.channel==m->ram[sym[OWNER]]);
        for(unsigned ch=0;ch<4;++ch)CHECK(md1.instrument_live[ch]==((m->ram[sym[INSTR_LO]+ch]|m->ram[sym[INSTR_HI]+ch])!=0));
    }else CHECK(md2.control.volume_level==clock.volume_level&&!memcmp(md2.control.volume,m->ram+sym[DAC]+16u*clock.volume_level,16));
    bool stopped=false;
    for(unsigned i=0;i<32&&!stopped;++i){
        Atari8MptPlaySchedule s={audio.cycle,0,(uint16_t)sym[PLAY],(uint16_t)sym[BASS_LO],(uint16_t)sym[BASS_HI],refresh};
        if(variant==ATARI8_MPT_MD1){
            Atari8MptMd1PlaySchedule profile={s,{&bank,header},0};Atari8MptMd1PlayFrame f;
            CHECK(atari8_mpt_md1_play_pcm_step(&md1,&audio,&bass,&profile,&f)==ATARI8_MPT_OK);stopped=f.frame.music.control.stopped;
            uint8_t live=0;for(unsigned ch=0;ch<4;++ch)if(md1.instrument_live[ch])live|=(uint8_t)(1u<<ch);
            CHECK(atari8_mpt_zero_page_play_state(&zero_page,&module,&md1.instrument,&f.frame.music.control,&f.frame.music.registers,live,1)==ATARI8_MPT_OK);
        }else{
            Atari8MptMd2PlaySchedule profile={s,{&bank,header,(uint16_t)sym[PITCH_LO],(uint16_t)sym[PITCH_HI]}};Atari8MptMd2PlayFrame f;
            CHECK(atari8_mpt_md2_play_pcm_step(&md2,&audio,&tables,&bass,&profile,&f)==ATARI8_MPT_OK);stopped=f.frame.samples.music.stopped;
            uint8_t live=0;for(unsigned ch=0;ch<4;++ch)if(md2.control.sequence.channels[ch].instrument_selected)live|=(uint8_t)(1u<<ch);
            CHECK(atari8_mpt_zero_page_play_state(&zero_page,&module,&md2.instrument,&f.frame.samples.music,&f.frame.registers,live,2)==ATARI8_MPT_OK);
        }
        CHECK(atari8_machine_call(m,(uint16_t)sym[PLAY],200000)==ATARI8_MACHINE_OK);compare(m,&audio,&trace);++calls;
        compare_zero_page(&zero_page,m,false);
        const Atari8MptInstrument *instrument=variant==ATARI8_MPT_MD1?&md1.instrument:&md2.instrument;
        for(unsigned ch=0;ch<4;++ch){
            CHECK(instrument->envelopes[ch].volume==m->ram[sym[ENV_VOLUME]+ch]);
            CHECK(instrument->envelopes[ch].audctl==m->ram[sym[ENV_AUDCTL]+ch]);
            CHECK(instrument->envelopes[ch].offset==m->ram[sym[CURSOR]+ch]);
            CHECK(instrument->channels[ch].frequency==m->ram[sym[FREQ]+ch]);
        }
    }
    CHECK(stopped);++cases;free(m);
}
int main(int argc,char **argv)
{
    CHECK(argc==3);size_t size;uint8_t *player=read_file(argv[1],&size);labels(argv[2]);
    const unsigned prefixes[]={0,1,3,5,7},rates[]={8000,44100,192000};
    for(unsigned profile=0;profile<3;++profile)for(unsigned p=0;p<5;++p)
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)for(unsigned r=0;r<3;++r){
        fprintf(stderr,"case=%u profile=%u prefix=%u ntsc=%u refresh=%u rate=%u\n",cases,profile,prefixes[p],ntsc,refresh,rates[r]);
        run(player,size,profile==2?ATARI8_MPT_MD2:ATARI8_MPT_MD1,profile==1?ATARI8_MPT_D15:ATARI8_MPT_D8,prefixes[p],ntsc,refresh,rates[r]);
    }
    printf("PASS: mode-0/INIT zero page: %llu physical byte comparisons; resumed PLAY workspace: %llu byte comparisons excluding live sampler F8..FD\n",(unsigned long long)zero_page_checks,(unsigned long long)workspace_checks);
    printf("PASS: complete mode-0/INIT resident: %llu physical byte comparisons\n",(unsigned long long)resident_checks);
    free(player);printf("PASS: original MPT mode-0/INIT5/6/resumed-PLAY handoff: %u cases, %llu calls, %llu writes, %llu exact PCM frames; no sampler interleaving or dispatcher claim\n",cases,(unsigned long long)calls,(unsigned long long)writes,(unsigned long long)frames);return 0;
}
