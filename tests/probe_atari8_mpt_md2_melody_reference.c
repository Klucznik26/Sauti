/* Optional K6 oracle. Original player/data remain outside the repository. */
#include "../src/decoders/retro/atari8/atari8_mpt_md2_melody.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_drum.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_sampler.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_control.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_player.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "../src/decoders/retro/atari8/atari8_mpt_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_control_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_instrument_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "../src/decoders/retro/atari8/atari8_cpu_clock.h"
#include "mpt_md2_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { CALL,PTR,FRAC,LOW,HIGH,END,VOLUME,PITCH_LOW,PITCH_HIGH,DRUM,DRUM_PTR,PAGES,UPPER,LOWER,MODE,TRIGGER,INSTR,BANK,FIRST_RETURN,SECOND_RETURN,MELODY_TRIGGER,NOTE,MUSIC_INIT,MUSIC_PLAY,VOL_TABLE,MD2_INIT,BASS_LOW,BASS_HIGH,RANDOM_SITE,IDLE,CONTROL_END,STOP_ENTRY,COUNT };
static const char *const names[]={"K6","ADRS1","LSBMSB","SMPL1Z","SMPL2Z","SMPL3Z","VOLSMP","FRSMPL","FRSMPH","K2","ADRS2","LENSMP","DRUM1Z","DRUM2Z","TYPSMP","ND","NUMSMP","ADRSMP","K3","K5","NB","ADCDZW","INIT","PLAY","VOLSTB","INIC8","BSFRQL","BSFRQH","A8","RESSMP","R5","INIC2"};
static unsigned sym[COUNT];
static bool timing_pages_only,pair_timing_only,half_play_only,half_play_ntsc,control_clock_only;
static bool pair_refresh;
static uint32_t oracle_pcm_rate=8000;
static unsigned word(const uint8_t *p) { return p[0]|(unsigned)p[1]<<8; }
static uint8_t *read_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb"); CHECK(f && !fseek(f,0,SEEK_END)); long n=ftell(f);
    CHECK(n>0 && n<=131072 && !fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)n); CHECK(p && fread(p,1,(size_t)n,f)==(size_t)n && !fclose(f));
    *size=(size_t)n; return p;
}
static void labels(const char *path)
{
    FILE *f=fopen(path,"r"); CHECK(f); char line[256];
    while (fgets(line,sizeof line,f)) {
        char a[40],b[40],c[40],*address,*name; int n=sscanf(line,"%39s %39s %39s",a,b,c);
        if (n==2) { address=a; name=b; } else if (n==3) { address=b; name=c; } else continue;
        for (unsigned i=0;i<COUNT;++i) if (!strcmp(name,names[i])) {
            char *end; unsigned long value=strtoul(address,&end,16);
            CHECK(!*end && value>0 && value<65532); sym[i]=(unsigned)value;
        }
    }
    CHECK(!ferror(f) && !fclose(f)); for (unsigned i=0;i<COUNT;++i) CHECK(sym[i]);
}
static void load(Atari8Machine *m,const uint8_t *p,size_t size)
{
    for (size_t off=0;off<size;) {
        CHECK(size-off>=2); if (word(p+off)==65535) { off+=2; continue; }
        CHECK(size-off>=4); unsigned first=word(p+off),last=word(p+off+2); off+=4;
        CHECK(last>=first && last-first+1<=size-off);
        CHECK(atari8_machine_load(m,(uint16_t)first,p+off,last-first+1)); off+=last-first+1;
    }
}
typedef struct { uint8_t values[2]; unsigned count; } DrumWrites;
static void observe_drum(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{
    DrumWrites *writes=user; (void)cycle;
    if (address!=0xd207) return;
    CHECK(writes->count<2); writes->values[writes->count++]=value;
}
static void run_drum(Atari8Machine *m,const Atari8Mpt *module,const Atari8MptBank *bank,const uint8_t *bytes)
{
    DrumWrites writes={0}; m->observe_pokey_write=observe_drum; m->observer_context=&writes;
    memcpy(m->ram+0x3100,bytes,32); m->ram[sym[BANK]]=0; m->ram[sym[BANK]+1]=0x31;
    m->ram[sym[PTR]]=0; m->ram[sym[PTR]+1]=0x20; m->ram[0x2000]=0;
    m->ram[sym[FRAC]]=m->ram[sym[LOW]+1]=m->ram[sym[HIGH]+1]=0;
    m->ram[sym[VOLUME]+1]=0; m->ram[sym[VOLUME]+2]=0x30; memset(m->ram+0x3000,0x10,16);
    uint64_t pairs=0,total=0,ends=0;
    for (unsigned instrument=0;instrument<32;++instrument) {
        Atari8MptMd2Drum native; CHECK(atari8_mpt_md2_drum_open(&native,module,bank)==ATARI8_MPT_OK);
        native.address=0x567b; native.pages=0xa5;
        m->ram[sym[DRUM_PTR]]=0x7b; m->ram[sym[DRUM_PTR]+1]=0x56; m->ram[sym[PAGES]]=0xa5;
        m->ram[sym[INSTR]+3]=(uint8_t)instrument; m->cpu.p&=(uint8_t)~8u;
        CHECK(atari8_mpt_md2_drum_trigger(&native,instrument)==ATARI8_MPT_OK);
        CHECK(atari8_machine_call(m,(uint16_t)sym[TRIGGER],1000)==ATARI8_MACHINE_OK);
        CHECK(native.address==word(m->ram+sym[DRUM_PTR]) && native.pages==m->ram[sym[PAGES]]);
        CHECK(native.enabled==(m->ram[sym[UPPER]]==0x8d) && m->ram[sym[UPPER]]==m->ram[sym[LOWER]]);
        size_t size=(instrument&15u)<bank->count ? bank->samples[instrument&15u].size : 0;
        for (size_t j=0;j<size+3;++j) {
            Atari8MptMd2DrumFrame frame; CHECK(atari8_mpt_md2_drum_next(&native,&frame)==ATARI8_MPT_OK);
            writes.count=0; m->ram[sym[MODE]]=0; m->cpu.y=0;
            CHECK(atari8_machine_call(m,(uint16_t)sym[DRUM],2000)==ATARI8_MACHINE_OK);
            unsigned expected=frame.write_upper+frame.write_lower,index=0;
            CHECK(writes.count==expected);
            if (frame.write_upper) CHECK(writes.values[index++]==frame.upper);
            if (frame.write_lower) CHECK(writes.values[index++]==frame.lower);
            CHECK(native.address==word(m->ram+sym[DRUM_PTR]) && native.pages==m->ram[sym[PAGES]]);
            CHECK(native.enabled==(m->ram[sym[LOWER]]==0x8d));
            ++pairs; total+=writes.count; ends+=frame.ended;
        }
    }
    CHECK(ends);
    printf("PASS: original MD2 ND/K2/K4 drums: pairs=%llu DAC_writes=%llu ends=%llu; bytes/pointer/pages/patches, no timing claim\n",
        (unsigned long long)pairs,(unsigned long long)total,(unsigned long long)ends);
    m->observe_pokey_write=NULL; m->observer_context=NULL;
}
typedef struct { int16_t samples[1024][2];size_t count; } PcmTrace;
static uint64_t oracle_pcm_frames;
static void capture_pcm(void *user,const int16_t frame[2])
{
    PcmTrace *t=user;CHECK(t->count<1024);
    t->samples[t->count][0]=frame[0];t->samples[t->count++][1]=frame[1];
}
static void compare_pcm(Atari8MptPcm *audio,PcmTrace *trace,const Atari8MptPcmEvent *events,size_t n,Atari8Machine *machine)
{
    CHECK(atari8_mpt_pcm_queue(audio,events,n,machine->master_cycles)==ATARI8_MPT_OK);
    int16_t actual[1024][2];size_t total=0;
    for(;;){
        size_t got=0;CHECK(total+17u<=1024);
        Atari8MptResult r=atari8_mpt_pcm_read(audio,actual+total,17,&got);total+=got;
        if(r==ATARI8_MPT_EOF)break;
        CHECK(r==ATARI8_MPT_OK&&got==17u);
    }
    CHECK(total==trace->count&&!memcmp(actual,trace->samples,total*sizeof actual[0]));
    CHECK(!memcmp(&audio->core,&machine->core,sizeof audio->core));
    CHECK(!memcmp(&audio->pcm,&machine->pcm,sizeof audio->pcm));
    oracle_pcm_frames+=total;trace->count=0;
}
typedef struct {
    Atari8Machine *machine;
    Atari8MptMd2Write writes[4]; unsigned count; uint64_t cycles[4];
    bool seen[2]; uint16_t address[2],step[2]; uint8_t fraction[2],external[2],value[2];
} PairTrace;
static void observe_pair_write(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{
    PairTrace *t=user;
    if (address!=0xd205 && address!=0xd207) return;
    CHECK(t->count<4);t->cycles[t->count]=cycle;
    t->writes[t->count++]=(Atari8MptMd2Write){address,value};
}
static void observe_pair_return(void *user,const Atari8Trace *instruction)
{
    PairTrace *t=user; unsigned half;
    if (instruction->pc==sym[FIRST_RETURN]) half=0;
    else if (instruction->pc==sym[SECOND_RETURN]) half=1;
    else return;
    if (t->seen[half]) return;
    Atari8Machine *m=t->machine; t->seen[half]=true;
    t->address[half]=(uint16_t)word(m->ram+sym[PTR]);
    t->step[half]=(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8);
    t->fraction[half]=m->ram[sym[FRAC]]; t->external[half]=m->ram[t->address[half]];
    t->value[half]=instruction->a;
}
static void run_pair(Atari8Machine *m,const Atari8Mpt *module,const Atari8MptBank *bank,const uint8_t *bytes)
{
    PairTrace trace={0}; trace.machine=m;PcmTrace capture={0};
    bool old_count_only=m->count_only;m->count_only=false;
    m->sap_host_scheduled=pair_refresh;
    atari8_core_reset(&m->core,m->ntsc,false);
    CHECK(m->ntsc ? atari8_pcm_init_ntsc_exact(&m->pcm,oracle_pcm_rate,1,true)
        : atari8_pcm_init(&m->pcm,1773447,oracle_pcm_rate,1,true));
    atari8_pcm_set_band_limited(&m->pcm,true);
    memcpy(m->ram+0x3100,bytes,32); m->ram[sym[BANK]]=0; m->ram[sym[BANK]+1]=0x31;
    const unsigned instruments[]={0,bank->count-1u,16,31},notes[]={0,23,47,59};
    uint64_t pairs=0,writes=0,stops=0; unsigned cases=0;
    for (unsigned a=0;a<4;++a) for (unsigned b=0;b<4;++b) for (unsigned n=0;n<4;++n) {
        Atari8MptMd2Sampler native; CHECK(atari8_mpt_md2_sampler_open(&native,module,bank)==ATARI8_MPT_OK);
        uint8_t volume[16]; for (unsigned j=0;j<16;++j) volume[j]=(uint8_t)(0x10u|((j*(n+1u)+7u)&15u));
        memcpy(m->ram+0x3000,volume,16); m->ram[sym[VOLUME]+1]=0; m->ram[sym[VOLUME]+2]=0x30;
        uint16_t step=(uint16_t)(m->ram[sym[PITCH_LOW]+notes[n]]|(unsigned)m->ram[sym[PITCH_HIGH]+notes[n]]<<8);
        CHECK(atari8_mpt_md2_melody_trigger(&native.melody,instruments[a],step)==ATARI8_MPT_OK);
        m->ram[sym[NOTE]+2]=(uint8_t)notes[n]; m->ram[sym[INSTR]+2]=(uint8_t)instruments[a]; m->cpu.x=2; m->cpu.p&=(uint8_t)~8u;
        CHECK(atari8_machine_call(m,(uint16_t)sym[MELODY_TRIGGER],1000)==ATARI8_MACHINE_OK);
        CHECK(native.melody.address==word(m->ram+sym[PTR]) && native.melody.fraction==m->ram[sym[FRAC]]);
        CHECK(native.melody.step==(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8));
        native.drum.address=0x567b; native.drum.pages=0xa5;
        m->ram[sym[DRUM_PTR]]=0x7b; m->ram[sym[DRUM_PTR]+1]=0x56; m->ram[sym[PAGES]]=0xa5;
        m->ram[sym[INSTR]+3]=(uint8_t)instruments[b];
        CHECK(atari8_mpt_md2_drum_trigger(&native.drum,instruments[b])==ATARI8_MPT_OK);
        CHECK(atari8_machine_call(m,(uint16_t)sym[TRIGGER],1000)==ATARI8_MACHINE_OK);
        unsigned slot=instruments[b]&15u; size_t length=slot<bank->count ? bank->samples[slot].size : 0;
        size_t steps=length+3u; if (steps<520u) steps=520u;
        m->observe_pokey_write=observe_pair_write; m->observe_instruction=observe_pair_return; m->observer_context=&trace;
        for (size_t j=0;j<steps;++j) {
            trace.count=0; trace.seen[0]=trace.seen[1]=false;
            bool repeat=(j&1u)!=0;
            m->ram[sym[MODE]]=repeat?2:0; m->cpu.y=0;
            uint64_t entry=m->master_cycles,stalls=m->refresh_stalls;Atari8MptPcm audio;
            CHECK(atari8_mpt_pcm_seed(&audio,&m->core,&m->pcm,entry,m->nonlinear_mix)==ATARI8_MPT_OK);
            capture.count=0;m->sink=capture_pcm;m->sink_context=&capture;
            if(!repeat) CHECK(atari8_machine_call(m,(uint16_t)sym[DRUM],2000)==ATARI8_MACHINE_OK);
            else {
                m->cpu.pc=(uint16_t)sym[DRUM];unsigned instructions=0;
                do{CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);CHECK(++instructions<1000u);}
                while(m->cpu.pc!=sym[DRUM]);
            }
            CHECK(trace.seen[0] && trace.seen[1]);
            CHECK(!pair_refresh||m->refresh_stalls>stalls);
            Atari8MptMd2PairTiming timing={entry,(uint16_t)sym[DRUM],(uint16_t)sym[CALL],0x3000,m->ntsc,repeat,pair_refresh};
            Atari8MptMd2TimedPair timed;
            CHECK(atari8_mpt_md2_sampler_next_timed(&native,volume,trace.external,&timing,&timed)==ATARI8_MPT_OK);
            Atari8MptMd2SamplerFrame f=timed.pair;
            CHECK(f.write_count==trace.count);
            for (unsigned k=0;k<f.write_count;++k) {
                CHECK(f.writes[k].address==trace.writes[k].address && f.writes[k].value==trace.writes[k].value);
                if(timed.cycles[k]!=trace.cycles[k])fprintf(stderr,"pair time %u: native=%llu original=%llu entry=%llu\n",k,(unsigned long long)timed.cycles[k],(unsigned long long)trace.cycles[k],(unsigned long long)entry);
                CHECK(timed.cycles[k]==trace.cycles[k]);
            }
            CHECK(timed.next_cycle==m->master_cycles);
            Atari8MptPcmEvent events[4];for(unsigned k=0;k<f.write_count;k++)
                events[k]=(Atari8MptPcmEvent){timed.cycles[k],f.writes[k].address,f.writes[k].value};
            compare_pcm(&audio,&capture,events,f.write_count,m);
            for (unsigned half=0;half<2;++half) CHECK(f.melody[half].sample_address==trace.address[half] && f.melody[half].value==trace.value[half]);
            CHECK(native.melody.address==trace.address[1] && native.melody.fraction==trace.fraction[1] && native.melody.step==trace.step[1]);
            CHECK(native.drum.address==word(m->ram+sym[DRUM_PTR]) && native.drum.pages==m->ram[sym[PAGES]] && native.drum.enabled==(m->ram[sym[LOWER]]==0x8d));
            ++pairs; writes+=f.write_count; stops+=f.melody[0].stopped+f.melody[1].stopped;
        }
        m->observe_pokey_write=NULL; m->observe_instruction=NULL;m->sink=NULL;m->sink_context=NULL; ++cases;
    }
    m->count_only=old_count_only;m->observer_context=NULL;
    printf("PASS: original MD2 combined pairs: cases=%u pairs=%llu ordered_writes=%llu melody_stops=%llu; live melody/percussion, both K6 returns and all bus write cycles, uninterrupted pairs only\n",
        cases,(unsigned long long)pairs,(unsigned long long)writes,(unsigned long long)stops);
}
static void run_entry(Atari8Machine *m,const Atari8Mpt *module,const Atari8MptBank *bank)
{
    const uint8_t phases[]={0,127,128,255},pages[]={0,1,255},levels[]={0,3,7,15};
    const uint16_t cursors[]={0,255,65535};
    unsigned cases=0,pairs=0,writes=0;
    PairTrace trace={0}; trace.machine=m;
    m->observe_pokey_write=observe_pair_write; m->observe_instruction=observe_pair_return; m->observer_context=&trace;
    for (unsigned f=0;f<4;++f) for (unsigned d=0;d<3;++d)
    for (unsigned p=0;p<3;++p) for (unsigned v=0;v<4;++v) {
        Atari8MptMd2Player native;
        CHECK(atari8_mpt_md2_player_open(&native,module,bank,0,128)==ATARI8_MPT_OK);
        native.control.sampler.melody.fraction=phases[f];
        native.control.sampler.melody.end_page=0xa7; native.control.sampler.melody.step=0x1234;
        native.control.sampler.drum.address=cursors[d]; native.control.sampler.drum.pages=pages[p];
        native.control.sampler.drum.enabled=true;
        native.control.volume_ready=true; native.control.volume_level=levels[v];
        memcpy(native.control.volume,m->ram+sym[VOL_TABLE]+levels[v]*16u,16);
        m->ram[sym[FRAC]]=phases[f]; m->ram[sym[END]+1]=0xa7;
        m->ram[sym[LOW]+1]=0x34; m->ram[sym[HIGH]+1]=0x12;
        m->ram[sym[DRUM_PTR]]=(uint8_t)cursors[d]; m->ram[sym[DRUM_PTR]+1]=(uint8_t)(cursors[d]>>8); m->ram[sym[PAGES]]=pages[p];
        m->ram[sym[UPPER]]=m->ram[sym[LOWER]]=0x8d;
        unsigned pointer=sym[VOL_TABLE]+levels[v]*16u;
        m->ram[sym[VOLUME]+1]=(uint8_t)pointer; m->ram[sym[VOLUME]+2]=(uint8_t)(pointer>>8);
        trace.count=0; m->cpu.pc=(uint16_t)sym[MD2_INIT];
        for (unsigned n=0;m->cpu.pc!=sym[DRUM];++n) { CHECK(n<100); CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK); }
        Atari8MptWrite init;
        CHECK(atari8_mpt_md2_player_init_sampler(&native,(uint16_t)(sym[IDLE]+1u),NULL,&init)==ATARI8_MPT_OK);
        CHECK(trace.count==1 && trace.writes[0].address==init.address && trace.writes[0].value==init.value);
        CHECK(native.control.sampler.melody.address==word(m->ram+sym[PTR]) && native.control.sampler.melody.fraction==m->ram[sym[FRAC]]);
        CHECK(!native.control.sampler.melody.step && !m->ram[sym[LOW]+1] && !m->ram[sym[HIGH]+1] && native.control.sampler.melody.end_page==m->ram[sym[END]+1]);
        CHECK(word(m->ram+sym[VOLUME]+1)==pointer && !memcmp(native.control.volume,m->ram+pointer,16));
        CHECK(native.control.sampler.drum.address==word(m->ram+sym[DRUM_PTR]) && native.control.sampler.drum.pages==m->ram[sym[PAGES]]);
        CHECK(!native.control.sampler.drum.enabled && m->ram[sym[UPPER]]==0xad && m->ram[sym[LOWER]]==0xad);
        for (unsigned j=0;j<3;++j) {
            trace.count=0; trace.seen[0]=trace.seen[1]=false;
            m->ram[sym[MODE]]=0; m->cpu.y=0;
            CHECK(atari8_machine_call(m,(uint16_t)sym[DRUM],2000)==ATARI8_MACHINE_OK);
            Atari8MptMd2SamplerFrame result;
            CHECK(atari8_mpt_md2_control_pair(&native.control,trace.external,&result)==ATARI8_MPT_OK && trace.count==2 && result.write_count==2);
            CHECK(trace.seen[0] && trace.seen[1]);
            for (unsigned k=0;k<2;++k) CHECK(result.writes[k].address==trace.writes[k].address && result.writes[k].value==trace.writes[k].value && result.melody[k].external);
            CHECK(native.control.sampler.melody.address==word(m->ram+sym[PTR]) && native.control.sampler.melody.fraction==m->ram[sym[FRAC]]);
            CHECK(native.control.sampler.drum.address==word(m->ram+sym[DRUM_PTR]) && native.control.sampler.drum.pages==m->ram[sym[PAGES]]);
            ++pairs; writes+=result.write_count;
        }
        ++cases;
    }
    m->observe_pokey_write=NULL; m->observe_instruction=NULL; m->observer_context=NULL;
    printf("PASS: original MD2 INIC8/idle: cases=%u pairs=%u writes=%u; phase/end/DAC/drum retention, no timing claim\n",cases,pairs,writes);
}
typedef struct {
    Atari8Machine *machine;
    Atari8MptWrite writes[9]; unsigned count;uint64_t cycles[9];
    uint8_t random[4];
    uint64_t prefix_cycle,random_cycles[4];unsigned prefix_entries;bool prefix_stop;
} PlayTrace;
static void observe_play_write(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{
    PlayTrace *t=user; CHECK(t->count<9);t->cycles[t->count]=cycle;
    t->writes[t->count++]=(Atari8MptWrite){address,value};
}
static void observe_play_instruction(void *user,const Atari8Trace *instruction)
{
    PlayTrace *t=user;
    if(instruction->pc==sym[CONTROL_END]||instruction->pc==sym[STOP_ENTRY]){
        t->prefix_cycle=instruction->cycle;++t->prefix_entries;t->prefix_stop=instruction->pc==sym[STOP_ENTRY];}
    if (instruction->pc==sym[RANDOM_SITE]+3u) {
        CHECK(instruction->x<2);t->random_cycles[instruction->x]=instruction->cycle;
        CHECK(atari8_core_read(&t->machine->core,0xd20a,&t->random[instruction->x]));
    }
}
typedef struct {
    PairTrace trace;
    Atari8MptMd2PairTiming timing;
    Atari8MptMd2PairBoundary boundary;
    uint8_t a,x,y,p;
    unsigned writes;
    Atari8MptPcm audio;PcmTrace capture;
} HalfPlay;
static void compare_half(const Atari8MptMd2TimedHalf *out,const PairTrace *trace)
{
    CHECK(out->write_count==trace->count);
    for(unsigned i=0;i<out->write_count;i++)CHECK(out->writes[i].address==trace->writes[i].address &&
        out->writes[i].value==trace->writes[i].value && out->cycles[i]==trace->cycles[i]);
}
static void drain_native_play(Atari8MptPcm *audio,PcmTrace *trace,Atari8Machine *m);
/* This fixture's unloaded zero page 0 is known startup RAM. Resolve it from
 * the native cursor, never from a trace of the original sampler's read. */
static const uint8_t *known_guest(const Atari8MptMd2Control *native,const uint8_t *zero)
{
    const Atari8MptMd2Melody *s=&native->sampler.melody;
    unsigned carry=((unsigned)s->fraction+(s->step&255u))>>8;
    uint16_t address=(uint16_t)(s->address+(s->step>>8)+carry);
    return address==0?zero:NULL;
}
static void begin_before_play(Atari8Machine *m,Atari8MptMd2Player *player,
    const Atari8MptPcm *previous,HalfPlay *half)
{
    Atari8MptMd2Control *native=&player->control;
    memset(half,0,sizeof *half);half->trace.machine=m;half->audio=*previous;
    CHECK(half->audio.cycle==m->master_cycles);
    m->sink=capture_pcm;m->sink_context=&half->capture;
    half->timing=(Atari8MptMd2PairTiming){m->master_cycles,(uint16_t)sym[DRUM],(uint16_t)sym[CALL],
        (uint16_t)(sym[VOL_TABLE]+native->volume_level*16u),m->ntsc,true,pair_refresh};
    Atari8MptMd2PcmProfile profile={(uint16_t)sym[MUSIC_INIT],half->timing.volume_address,pair_refresh};
    const uint8_t zero=0;Atari8MptMd2TimedHalf result;
    CHECK(atari8_mpt_md2_pcm_begin(player,&half->audio,&profile,known_guest(native,&zero),&half->boundary,&result)==ATARI8_MPT_OK);
    m->observe_pokey_write=observe_pair_write;m->observe_instruction=observe_pair_return;m->observer_context=&half->trace;
    m->cpu.pc=(uint16_t)sym[DRUM];m->cpu.y=0;m->cpu.p&=(uint8_t)~8u;
    uint64_t stalls=m->refresh_stalls;
    unsigned instructions=0;
    do{CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);CHECK(++instructions<1000u);}
    while(m->cpu.pc!=sym[DRUM]+25u);
    CHECK(half->trace.seen[0]);
    CHECK(!pair_refresh||m->refresh_stalls>stalls);

    compare_half(&result,&half->trace);CHECK(result.next_cycle==m->master_cycles);
    drain_native_play(&half->audio,&half->capture,m);
    CHECK(native->sampler.drum.address==word(m->ram+sym[DRUM_PTR]) && native->sampler.drum.pages==m->ram[sym[PAGES]]);
    half->a=m->cpu.a;half->x=m->cpu.x;half->y=m->cpu.y;half->p=m->cpu.p;
    half->writes=result.write_count;
}
static void resume_after_play(Atari8Machine *m,Atari8MptMd2Player *player,HalfPlay *half)
{
    Atari8MptMd2Control *native=&player->control;
    /* Model a caller preserving CPU registers around its PLAY intervention.
     * Native PLAY determined the current time; no IRQ prologue is invented. */
    m->cpu.a=half->a;m->cpu.x=half->x;m->cpu.y=half->y;m->cpu.p=half->p;
    half->timing.entry_cycle=half->audio.cycle;CHECK(half->audio.cycle==m->master_cycles);
    half->timing.volume_address=(uint16_t)(sym[VOL_TABLE]+native->volume_level*16u);
    half->timing.repeat=native->sequence.playing;CHECK(half->timing.repeat==(m->ram[sym[MODE]]!=0));
    Atari8MptMd2PcmProfile profile={(uint16_t)sym[MUSIC_INIT],half->timing.volume_address,pair_refresh};
    const uint8_t zero=0;Atari8MptMd2TimedHalf result;
    CHECK(atari8_mpt_md2_pcm_resume(player,&half->audio,&profile,known_guest(native,&zero),half->timing.repeat,&half->boundary,&result)==ATARI8_MPT_OK);
    half->trace.count=0;half->trace.seen[0]=half->trace.seen[1]=false;
    uint64_t stalls=m->refresh_stalls;
    m->observe_pokey_write=observe_pair_write;m->observe_instruction=observe_pair_return;m->observer_context=&half->trace;
    if(!half->timing.repeat)CHECK(atari8_machine_call(m,(uint16_t)(sym[DRUM]+25u),2000)==ATARI8_MACHINE_OK);
    else{
        m->cpu.pc=(uint16_t)(sym[DRUM]+25u);unsigned instructions=0;
        do{CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);CHECK(++instructions<1000u);}
        while(m->cpu.pc!=sym[DRUM]);
    }
    CHECK(half->trace.seen[1]);
    CHECK(!pair_refresh||m->refresh_stalls>stalls);

    compare_half(&result,&half->trace);CHECK(result.next_cycle==m->master_cycles && !half->boundary.pending);
    drain_native_play(&half->audio,&half->capture,m);
    m->sink=NULL;m->sink_context=NULL;
    CHECK(native->sampler.melody.address==word(m->ram+sym[PTR]) && native->sampler.melody.fraction==m->ram[sym[FRAC]]);
    CHECK(native->sampler.melody.step==(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8));
    CHECK(native->sampler.drum.address==word(m->ram+sym[DRUM_PTR]) && native->sampler.drum.pages==m->ram[sym[PAGES]]);
    CHECK(native->sampler.drum.enabled==(m->ram[sym[LOWER]]==0x8d));
    half->writes+=result.write_count;
}
static void drain_native_play(Atari8MptPcm *audio,PcmTrace *trace,Atari8Machine *m)
{
    int16_t pcm[1024][2];size_t total=0,n;Atari8MptResult r;
    do{CHECK(total+17<=1024);r=atari8_mpt_pcm_read(audio,pcm+total,17,&n);total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF&&total==trace->count&&!memcmp(pcm,trace->samples,total*sizeof pcm[0]));
    CHECK(audio->cycle==m->master_cycles&&!memcmp(&audio->core,&m->core,sizeof m->core)&&!memcmp(&audio->pcm,&m->pcm,sizeof m->pcm));
    oracle_pcm_frames+=total;trace->count=0;
}
static void run_control(const uint8_t *player,size_t player_size,const uint8_t *music,size_t music_size,
    const uint8_t *bytes,size_t bank_size,unsigned calls)
{
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Player player_state;
    Atari8MptMd2Control *native=&player_state.control;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK && module.load_address>=0x2000);
    CHECK(atari8_mpt_bank_parse(bytes,bank_size,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_player_open(&player_state,&module,&bank,0,calls)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,half_play_ntsc,false,oracle_pcm_rate,true,NULL,NULL)); m->count_only=false;
    m->sap_host_scheduled=pair_refresh;
    if(half_play_ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,oracle_pcm_rate,1,true));
    atari8_pcm_set_band_limited(&m->pcm,true);
    load(m,player,player_size);
    CHECK(atari8_machine_load(m,module.load_address,module.data+6,module.size-6));
    unsigned header=0;
    unsigned low=0;const char *bank_low=getenv("MPT_MD2_BANK_LOW");
    if(bank_low){char *end;unsigned long value=strtoul(bank_low,&end,10);CHECK(*bank_low&&!*end&&value<=255);low=(unsigned)value;}
    for (unsigned a=0x2000;a+low+32u<=0xd000;a+=256)
        if (a+low+32u<=module.load_address || a+low>module.end_address) { header=a+low; break; }
    if(half_play_only)for(unsigned i=0;i<bank.count;i++){
        Atari8MptSpan span=bank.samples[i];
        CHECK(span.address>module.end_address || span.address+span.size<=module.load_address);
        CHECK(atari8_machine_load(m,span.address,span.data,span.size));
    }
    /* PLAY alone needs only the bank header. The interleaved mode above
     * also loads the real sample bytes used by both halves. */
    CHECK(header && atari8_machine_load(m,(uint16_t)header,bytes,32));
    m->cpu.a=0; m->cpu.x=(uint8_t)(module.load_address>>8); m->cpu.y=(uint8_t)module.load_address;
    CHECK(atari8_machine_call(m,(uint16_t)sym[MUSIC_INIT],200000)==ATARI8_MACHINE_OK);
    m->cpu.a=3; m->cpu.x=(uint8_t)(header>>8); m->cpu.y=(uint8_t)header;
    CHECK(atari8_machine_call(m,(uint16_t)sym[MUSIC_INIT],10000)==ATARI8_MACHINE_OK);
    m->cpu.a=2; m->cpu.x=m->cpu.y=0;
    CHECK(atari8_machine_call(m,(uint16_t)sym[MUSIC_INIT],200000)==ATARI8_MACHINE_OK);
    /* Full INIT-6 dispatch through the first K2, without running the loop. */
    m->cpu.a=6;m->cpu.x=m->cpu.y=0;m->cpu.pc=(uint16_t)sym[MUSIC_INIT];
    for (unsigned n=0;m->cpu.pc!=sym[DRUM];++n) { CHECK(n<100); CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK); }
    Atari8MptMd2Tables tables={m->ram+sym[PITCH_LOW],m->ram+sym[PITCH_HIGH],m->ram+sym[VOL_TABLE],256,256};
    Atari8MptWrite init_write;
    CHECK(atari8_mpt_md2_player_init_sampler(&player_state,(uint16_t)(sym[IDLE]+1u),&tables,&init_write)==ATARI8_MPT_OK);
    CHECK(init_write.address==0xd207 && init_write.value==0x18 && native->sampler.melody.address==word(m->ram+sym[PTR]));
    Atari8MptBassTable bass={m->ram+sym[BASS_LOW],m->ram+sym[BASS_HIGH],256};
    Atari8MptPcm play_audio;CHECK(atari8_mpt_pcm_open(&play_audio,oracle_pcm_rate,half_play_ntsc,true,false)==ATARI8_MPT_OK);
    const unsigned commands[]={0,3,2,6};
    for(unsigned i=0;i<4;++i){
        if(commands[i]==0||commands[i]==2){Atari8MptInitFrame f;
            CHECK((pair_refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&play_audio,commands[i],module.load_address,(uint16_t)sym[MUSIC_INIT],play_audio.cycle,&f)==ATARI8_MPT_OK);
        }else{Atari8MptSamplerInitFrame f;
            CHECK(atari8_mpt_sampler_init_queue(&play_audio,commands[i],commands[i]==3?(uint8_t)(header>>8):0,(uint16_t)sym[MUSIC_INIT],play_audio.cycle,pair_refresh,&f)==ATARI8_MPT_OK);}
        int16_t discard[256][2];size_t n;Atari8MptResult r;
        do{r=atari8_mpt_pcm_read(&play_audio,discard,256,&n);}while(r==ATARI8_MPT_OK);
        CHECK(r==ATARI8_MPT_EOF);
    }
    CHECK(play_audio.cycle==m->master_cycles&&!memcmp(&play_audio.core,&m->core,sizeof m->core)&&!memcmp(&play_audio.pcm,&m->pcm,sizeof m->pcm));
    PcmTrace play_capture={0};
    PlayTrace trace={0}; trace.machine=m;
    m->observe_pokey_write=observe_play_write; m->observe_instruction=observe_play_instruction; m->observer_context=&trace;
    unsigned steps=0,melody=0,drums=0,volume=0,total_writes=0,sample_writes=0,instrument_frames=0,random_reads=0;
    for (unsigned call=0;call<calls;++call) {
        HalfPlay half;
        if(half_play_only)begin_before_play(m,&player_state,&play_audio,&half);
        m->observe_pokey_write=observe_play_write;m->observe_instruction=observe_play_instruction;m->observer_context=&trace;
        trace.count=0;trace.prefix_entries=0;memset(trace.random,0,4);memset(trace.random_cycles,0,sizeof trace.random_cycles);
        Atari8MptSequence clock_sequence=native->sequence;Atari8MptMd2ControlTime predicted;
        Atari8MptMd2ControlProfile clock_profile={&bank,(uint16_t)header,(uint16_t)sym[PITCH_LOW],(uint16_t)sym[PITCH_HIGH]};
        CHECK(atari8_mpt_md2_control_clock_step(&clock_sequence,(uint16_t)sym[MUSIC_PLAY],&clock_profile,&predicted)==ATARI8_MPT_OK);
        Atari8MptInstrumentTime instrument_time={0};
        if(!predicted.prefix.control.stopped)CHECK(atari8_mpt_instrument_clock(&player_state.instrument,&predicted.prefix.control,(uint16_t)sym[MUSIC_PLAY],&instrument_time)==ATARI8_MPT_OK);
        Atari8MptMd2Player played=player_state;Atari8MptPcm planned=half_play_only?half.audio:play_audio;
        CHECK(planned.cycle==m->master_cycles);
        Atari8MptMd2PlaySchedule schedule={{planned.cycle,0,(uint16_t)sym[MUSIC_PLAY],(uint16_t)sym[BASS_LOW],(uint16_t)sym[BASS_HIGH],pair_refresh},clock_profile};
        Atari8MptMd2PlayFrame played_frame;
        CHECK(atari8_mpt_md2_play_pcm_step(&played,&planned,&tables,&bass,&schedule,&played_frame)==ATARI8_MPT_OK);
        if(!half_play_only){play_capture.count=0;m->sink=capture_pcm;m->sink_context=&play_capture;}
        uint64_t play_entry=m->master_cycles,play_stalls=m->refresh_stalls;
        CHECK(atari8_machine_call(m,(uint16_t)sym[MUSIC_PLAY],200000)==ATARI8_MACHINE_OK);
        CHECK(!pair_refresh||m->refresh_stalls>play_stalls);
        Atari8MptMd2PlayerFrame result;
        CHECK(atari8_mpt_md2_player_step(&player_state,&tables,trace.random,&bass,&result)==ATARI8_MPT_OK);
        CHECK(played_frame.return_cycle==m->master_cycles&&played_frame.frame.write_count==trace.count);
        CHECK(!memcmp(&played,&player_state,sizeof played));
        for(unsigned i=0;i<trace.count;++i)CHECK(played_frame.writes[i].cycle==trace.cycles[i]&&played_frame.writes[i].address==trace.writes[i].address&&played_frame.writes[i].value==trace.writes[i].value);
        for(unsigned ch=0;ch<4;++ch)CHECK(played_frame.random_cycle[ch]==trace.random_cycles[ch]&&played_frame.random[ch]==trace.random[ch]);
        CHECK(trace.prefix_entries==1&&trace.prefix_stop==predicted.prefix.stop_entry);
        uint64_t prefix=pair_refresh?sauti_atari8_cpu_clocks((uint32_t)(play_entry%114u),predicted.prefix.cycles):predicted.prefix.cycles;
        if(trace.prefix_cycle!=play_entry+prefix)fprintf(stderr,"MD2 prefix call=%u predicted=%llu CPU=%llu\n",call,(unsigned long long)prefix,(unsigned long long)(trace.prefix_cycle-play_entry));
        CHECK(trace.prefix_cycle==play_entry+prefix&&!memcmp(&clock_sequence,&native->sequence,sizeof clock_sequence));
        CHECK((predicted.drum_write_cycle!=0)==result.samples.drum_triggered);
        if(predicted.drum_write_cycle){uint64_t edge=pair_refresh?sauti_atari8_cpu_clocks((uint32_t)(play_entry%114u),predicted.drum_write_cycle):predicted.drum_write_cycle;
            CHECK(trace.count&&trace.writes[0].address==0xd207&&trace.cycles[0]==play_entry+edge);}
        if(!predicted.prefix.control.stopped){
            ++instrument_frames;
            unsigned skctl=predicted.drum_write_cycle?1u:0u;
            uint32_t cpu=predicted.prefix.cycles+instrument_time.first_write_cycle;
            uint64_t edge=pair_refresh?sauti_atari8_cpu_clocks((uint32_t)(play_entry%114u),cpu):cpu;
            CHECK(trace.count>skctl&&trace.writes[skctl].address==0xd20f&&trace.cycles[skctl]==play_entry+edge);
            for(unsigned ch=0;ch<4;++ch){
                uint64_t random=0;
                if(instrument_time.random_cycle[ch]){cpu=predicted.prefix.cycles+instrument_time.random_cycle[ch];
                    ++random_reads;
                    random=play_entry+(pair_refresh?sauti_atari8_cpu_clocks((uint32_t)(play_entry%114u),cpu):cpu);}
                CHECK(trace.random_cycles[ch]==random);
            }
        }
        if (result.write_count!=trace.count) {
            fprintf(stderr,"MD2 PLAY count call=%u stopped=%u native=%u original=%u mode=%u\n",call+1,result.samples.music.stopped,result.write_count,trace.count,m->ram[sym[MODE]]);
            for (unsigned j=0;j<trace.count;++j) fprintf(stderr," %04x:%02x",trace.writes[j].address,trace.writes[j].value);
            fprintf(stderr,"\n"); exit(1);
        }
        for (unsigned j=0;j<trace.count;++j) {
            if (result.writes[j].address!=trace.writes[j].address || result.writes[j].value!=trace.writes[j].value) {
                fprintf(stderr,"MD2 PLAY call=%u write=%u native=%04x:%02x original=%04x:%02x\n",call+1,j,
                    result.writes[j].address,result.writes[j].value,trace.writes[j].address,trace.writes[j].value); exit(1);
            }
        }
        total_writes+=result.write_count;
        Atari8MptMd2ControlFrame frame=result.samples;
        if (native->sampler.melody.triggered) {
            CHECK(native->sampler.melody.address==word(m->ram+sym[PTR]) && native->sampler.melody.fraction==m->ram[sym[FRAC]]);
            CHECK(native->sampler.melody.step==(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8) && native->sampler.melody.end_page==m->ram[sym[END]+1]);
        }
        CHECK(native->sampler.drum.address==word(m->ram+sym[DRUM_PTR]) && native->sampler.drum.pages==m->ram[sym[PAGES]]);
        CHECK(native->sampler.drum.enabled==(m->ram[sym[LOWER]]==0x8d));
        if (native->volume_ready) {
            unsigned pointer=word(m->ram+sym[VOLUME]+1);
            CHECK(pointer==sym[VOL_TABLE]+(unsigned)native->volume_level*16u && !memcmp(native->volume,m->ram+pointer,16));
        }
        ++steps; melody+=frame.melody_triggered; drums+=frame.drum_triggered; volume+=frame.volume_updated;
        if(half_play_only){
            half.audio=planned;drain_native_play(&half.audio,&half.capture,m);
            resume_after_play(m,&player_state,&half);play_audio=half.audio;sample_writes+=half.writes;
        }else{play_audio=planned;drain_native_play(&play_audio,&play_capture,m);}
        if (frame.music.stopped) { CHECK(!m->ram[sym[MODE]]); break; }
    }
    puts("PASS: native MD2 PLAY PCM: all writes/RTS and own timed RANDOM, no observed timing inputs");
    printf("PASS: native MD2 instrument clock: %u SKCTL edges, %u RANDOM reads, sample channels excluded\n",instrument_frames,random_reads);
    puts("PASS: native MD2 control clock: predicted R5/STOP and early drum write, no observed timing input");
    printf("PASS: original MD2 PLAY: calls=%u melody_notes=%u drum_notes=%u volume_rows=%u ordered_writes=%u; %s\n",steps,melody,drums,volume,total_writes,
        half_play_only ? "native timed PLAY between sampler halves, no full IRQ/song scheduler claim" : "native timed PLAY/PCM, sampler not run, no whole-song duration claim");
    if(half_play_only)puts("PASS: native MD2 continuous split/PLAY PCM: native INIT through all halves/PLAY/STOP, no CPU hardware seeds or observed sample bytes/timestamps");
    if(half_play_only)printf("PASS: original MD2 split/PLAY/resume: %u interventions, %u timed sampler writes; preserved registers, live note/drum/DAC and STOP\n",steps,sample_writes);
    free(m);
}
/* Relocate only the original K6 bytes in guest RAM, including its two
 * self-modifying operands. No reference player bytes live in this source. */
static void run_timing_pages(Atari8Machine *m,const Atari8Mpt *module,const Atari8MptBank *bank)
{
    uint8_t original[49];memcpy(original,m->ram+sym[CALL],sizeof original);
    uint8_t volume[16];for(unsigned i=0;i<16;i++)volume[i]=(uint8_t)(0x10u|i);
    unsigned cases=0;
    for(unsigned phase=0;phase<256;phase++)for(unsigned path=0;path<3;path++)
        for(unsigned half=0;half<2;half++)for(unsigned page=0;page<2;page++){
            uint16_t code=(uint16_t)(0x3200u+phase),lookup=page?0x30ffu:0x3000u;
            memcpy(m->ram+code,original,sizeof original);
            m->ram[code+24]=(uint8_t)(code+4);m->ram[code+25]=(uint8_t)((code+4)>>8);
            m->ram[code+27]=(uint8_t)(code+10);m->ram[code+28]=(uint8_t)((code+10)>>8);
            m->ram[code+44]=(uint8_t)lookup;m->ram[code+45]=(uint8_t)(lookup>>8);
            memcpy(m->ram+lookup,volume,16);
            Atari8MptMd2Melody native;
            CHECK(atari8_mpt_md2_melody_open(&native,module,bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_melody_trigger(&native,0,0x100)==ATARI8_MPT_OK);
            native.address=path?0x20ffu:0x2000u;native.fraction=(uint8_t)(half*128u);
            native.end_page=path==2?0x21u:0x30u;
            m->ram[sym[PTR]]=(uint8_t)native.address;m->ram[sym[PTR]+1]=(uint8_t)(native.address>>8);
            m->ram[sym[FRAC]]=native.fraction;m->ram[code+4]=0;m->ram[code+10]=1;m->ram[code+20]=native.end_page;
            m->ram[(uint16_t)(native.address+1u)]=0xab;
            m->cpu.y=0;m->cpu.p&=(uint8_t)~8u;
            uint64_t before=m->master_cycles;
            CHECK(atari8_machine_call(m,code,1000)==ATARI8_MACHINE_OK);
            uint64_t elapsed=m->master_cycles-before;
            uint8_t external=0xab;Atari8MptMd2MelodyFrame frame;uint16_t duration=0;
            CHECK(atari8_mpt_md2_melody_next_timed(&native,volume,&external,code,lookup,&frame,&duration)==ATARI8_MPT_OK);
            CHECK(duration==elapsed && frame.value==m->cpu.a && native.address==word(m->ram+sym[PTR]));
            ++cases;
        }
    printf("PASS: original K6 timing relocation: %u cases, all 256 code phases, carry/end/nibble and DAC lookup crossings\n",cases);
}
static void run_pair_pages(Atari8Machine *m,const Atari8Mpt *module,const Atari8MptBank *bank)
{
    uint8_t original[121];memcpy(original,m->ram+sym[DRUM],sizeof original);
    uint8_t volume[16];for(unsigned j=0;j<16;j++)volume[j]=(uint8_t)(0x10u|j);
    PairTrace trace={0};m->observer_context=&trace;m->observe_pokey_write=observe_pair_write;
    unsigned cases=0;
    for(unsigned ntsc=0;ntsc<2;ntsc++)for(unsigned phase=0;phase<256;phase++)
        for(unsigned path=0;path<4;path++)for(unsigned start=0;start<10;start++){
            uint16_t code=(uint16_t)(0x3200u+phase),k6=(uint16_t)(code+72u);
            uint16_t lookup=(phase&1u)?0x30ffu:0x3000u;
            memcpy(m->ram+code,original,sizeof original);
            const unsigned operands[]={15,56,43,46,96,99,116};
            const uint16_t targets[]={k6,k6,(uint16_t)(code+52u),(uint16_t)(code+11u),
                (uint16_t)(k6+4u),(uint16_t)(k6+10u),lookup};
            for(unsigned k=0;k<7;k++){
                m->ram[code+operands[k]]=(uint8_t)targets[k];m->ram[code+operands[k]+1]=(uint8_t)(targets[k]>>8);
            }
            memcpy(m->ram+lookup,volume,16);
            Atari8MptMd2Sampler native;CHECK(atari8_mpt_md2_sampler_open(&native,module,bank)==ATARI8_MPT_OK);
            CHECK(atari8_mpt_md2_melody_trigger(&native.melody,0,0x100)==ATARI8_MPT_OK);
            native.melody.address=path==2?0x20ffu:0x2000u;native.melody.end_page=path==2?0x21u:0x30u;
            native.melody.fraction=(phase&1u)?128u:0u;
            native.drum.address=(uint16_t)(bank->samples[0].address+(path?255u:1u));
            native.drum.pages=path==1?2u:1u;native.drum.enabled=path!=3;
            m->ram[sym[PTR]]=(uint8_t)native.melody.address;m->ram[sym[PTR]+1]=(uint8_t)(native.melody.address>>8);
            m->ram[sym[FRAC]]=native.melody.fraction;m->ram[k6+4]=0;m->ram[k6+10]=1;m->ram[k6+20]=native.melody.end_page;
            m->ram[0x2001]=0xab;m->ram[0x2002]=0xcd;m->ram[0x2100]=0xbc;
            m->ram[sym[DRUM_PTR]]=(uint8_t)native.drum.address;m->ram[sym[DRUM_PTR]+1]=(uint8_t)(native.drum.address>>8);
            m->ram[sym[PAGES]]=native.drum.pages;m->ram[code+11]=m->ram[code+52]=native.drum.enabled?0x8d:0xad;
            bool repeat=(start&1u)!=0;m->ram[sym[MODE]]=repeat?2:0;
            /* Isolate beam phase: CPU execution is counted normally after
             * this diagnostic timestamp seed; no analog/IRQ claim is made. */
            uint64_t frame=(ntsc?262u:312u)*114u;
            const uint64_t entries[]={0,113,221,222,223,227,frame-7u,frame-6u,frame-5u,frame-1u};
            m->ntsc=ntsc!=0;m->sap_host_scheduled=pair_refresh;m->master_cycles=entries[start];m->cpu.y=0;m->cpu.p&=(uint8_t)~8u;
            trace.count=0;uint64_t entry=m->master_cycles,stalls=m->refresh_stalls;
            if(!repeat)CHECK(atari8_machine_call(m,code,2000)==ATARI8_MACHINE_OK);
            else{
                m->cpu.pc=code;unsigned instructions=0;
                do{CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);CHECK(++instructions<1000u);}while(m->cpu.pc!=code);
            }
            const uint8_t external[]={path==2?0xbc:0xab,path==2?0xbc:0xcd};
            CHECK(!pair_refresh||m->refresh_stalls>stalls);
            Atari8MptMd2PairTiming timing={entry,code,k6,lookup,ntsc!=0,repeat,pair_refresh};Atari8MptMd2TimedPair f;
            CHECK(atari8_mpt_md2_sampler_next_timed(&native,volume,external,&timing,&f)==ATARI8_MPT_OK);
            CHECK(f.pair.write_count==trace.count && f.next_cycle==m->master_cycles);
            for(unsigned k=0;k<trace.count;k++)CHECK(f.pair.writes[k].address==trace.writes[k].address &&
                f.pair.writes[k].value==trace.writes[k].value && f.cycles[k]==trace.cycles[k]);
            CHECK(native.melody.address==word(m->ram+sym[PTR]) && native.melody.fraction==m->ram[sym[FRAC]]);
            CHECK(native.drum.address==word(m->ram+sym[DRUM_PTR]) && native.drum.pages==m->ram[sym[PAGES]]);
            ++cases;
        }
    m->observe_pokey_write=NULL;m->observer_context=NULL;
    printf("PASS: original MD2 pair timing matrix: %u relocated PAL/NTSC pairs, VCOUNT/frame edges, tail suppression, repeat/RTS and lookup crossings\n",cases);
}
static void run(const uint8_t *player,size_t player_size,const uint8_t *music,size_t music_size,
    const uint8_t *bytes,size_t bank_size,bool drum_only)
{
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Melody native;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bank_size,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_melody_open(&native,&module,&bank)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,false,false,oracle_pcm_rate,true,NULL,NULL)); m->count_only=true;
    load(m,player,player_size); m->ram[0]=0xbc;
    for (unsigned a=0x4000;a<0xd000;++a) m->ram[a]=(uint8_t)(a*19u+(a>>8));
    for (unsigned i=0;i<bank.count;++i) {
        Atari8MptSpan span=bank.samples[i]; CHECK(span.address>=0x4000 && span.address+span.size<=0xcf00);
        CHECK(atari8_machine_load(m,span.address,span.data,span.size));
    }
    if (half_play_only||control_clock_only) { free(m);return; }
    if (pair_timing_only) {
        run_pair(m,&module,&bank,bytes);m->ntsc=true;
        run_pair(m,&module,&bank,bytes);run_pair_pages(m,&module,&bank);free(m);return;
    }
    if (timing_pages_only) { run_timing_pages(m,&module,&bank); free(m); return; }
    if (drum_only) { run_drum(m,&module,&bank,bytes); run_pair(m,&module,&bank,bytes); run_entry(m,&module,&bank); free(m); return; }
    const uint16_t extra[]={0,1,127,128,255,256,384,65535};
    uint64_t calls=0,stops=0,external_reads=0; unsigned cases=0;
    for (unsigned row=0;row<3;++row) for (unsigned instrument=0;instrument<32;++instrument) for (unsigned note=0;note<68;++note) {
        uint16_t step=note<60 ? (uint16_t)(m->ram[sym[PITCH_LOW]+note]|(unsigned)m->ram[sym[PITCH_HIGH]+note]<<8) : extra[note-60];
        uint8_t volume[16]; for (unsigned j=0;j<16;++j) volume[j]=(uint8_t)(0x10u|((j*(row+1u)+7u)&15u));
        memcpy(m->ram+0x3000,volume,16); m->ram[sym[VOLUME]+1]=0; m->ram[sym[VOLUME]+2]=0x30;
        CHECK(atari8_mpt_md2_melody_trigger(&native,instrument,step)==ATARI8_MPT_OK);
        unsigned slot=instrument&15u; uint16_t start=(uint16_t)((unsigned)bytes[slot]<<8);
        uint8_t end=bytes[slot+16]; uint16_t initial_step=(start || end) ? step : 0;
        m->ram[sym[PTR]]=0; m->ram[sym[PTR]+1]=bytes[slot];
        m->ram[sym[FRAC]]=0; m->ram[sym[LOW]+1]=(uint8_t)initial_step;
        m->ram[sym[HIGH]+1]=(uint8_t)(initial_step>>8); m->ram[sym[END]+1]=end;
        CHECK(native.address==start && native.step==initial_step && native.end_page==end && native.fraction==0);
        size_t size=(instrument&15u)<bank.count ? bank.samples[instrument&15u].size : 0;
        uint64_t steps=size && step ? ((uint64_t)size*256u+step-1u)/step+4u : 32u;
        if (steps>8192) steps=8192;
        for (uint64_t j=0;j<steps;++j) {
            uint16_t old_step=(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8);
            m->cpu.y=0; m->cpu.p&=(uint8_t)~8u;
            uint64_t before=m->master_cycles;
            CHECK(atari8_machine_call(m,(uint16_t)sym[CALL],1000)==ATARI8_MACHINE_OK);
            uint64_t elapsed=m->master_cycles-before;
            uint16_t address=(uint16_t)word(m->ram+sym[PTR]); uint8_t external=m->ram[address];
            Atari8MptMd2MelodyFrame frame;
            uint16_t duration=0;
            CHECK(atari8_mpt_md2_melody_next_timed(&native,volume,&external,
                (uint16_t)sym[CALL],0x3000,&frame,&duration)==ATARI8_MPT_OK);
            if (duration!=elapsed) fprintf(stderr,"K6 duration native=%u ref=%llu carry/stop=%d\n",duration,(unsigned long long)elapsed,frame.stopped);
            CHECK(duration==elapsed);
            uint16_t increment=(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8);
            CHECK(frame.value==m->cpu.a && frame.sample_address==address && native.address==address);
            CHECK(native.fraction==m->ram[sym[FRAC]] && native.step==increment && m->cpu.y==0);
            CHECK(frame.stopped==(old_step && !increment) && frame.level==(m->cpu.a&15u));
            stops+=frame.stopped; external_reads+=frame.external; ++calls;
        }
        ++cases;
    }
    CHECK(stops && external_reads);
    run_timing_pages(m,&module,&bank);
    printf("PASS: original MD2 K6: cases=%u calls=%llu stops=%llu external_reads=%llu; bytes/cursors/fraction/increments and K6 execution cycles, no music timing or PCM claim\n",cases,(unsigned long long)calls,(unsigned long long)stops,(unsigned long long)external_reads);
    run_drum(m,&module,&bank,bytes); run_pair(m,&module,&bank,bytes); run_entry(m,&module,&bank); free(m);
}
int main(int argc,char **argv)
{
    CHECK(argc>=3 && argc<=6);
    const char *rate_text=getenv("MPT_MD2_PCM_RATE");
    if(rate_text){char *end;unsigned long rate=strtoul(rate_text,&end,10);CHECK(*rate_text && !*end && rate>=8000 && rate<=192000);oracle_pcm_rate=(uint32_t)rate;}
    timing_pages_only=argc==4 && !strcmp(argv[3],"--timing-pages-only");
    pair_refresh=getenv("MPT_MD2_REFRESH")!=NULL;
    pair_timing_only=argc==4 && !strcmp(argv[3],"--pair-timing-only");
    half_play_only=argc==4 && !strcmp(argv[3],"--half-play-only");
    control_clock_only=(argc==4||argc==6)&&!strcmp(argv[argc-1],"--control-clock-only");
    CHECK(!pair_refresh||pair_timing_only||half_play_only||control_clock_only);
    bool drum_only=(argc==4 && !timing_pages_only && !pair_timing_only && !half_play_only && !control_clock_only) || (argc==6&&!control_clock_only);
    if (drum_only) CHECK(!strcmp(argv[argc-1],"--drum-only"));
    size_t player_size; uint8_t *player=read_file(argv[1],&player_size); labels(argv[2]);
    if (argc>=5) {
        size_t music_size,bank_size; uint8_t *music=read_file(argv[3],&music_size),*bank=read_file(argv[4],&bank_size);
        run(player,player_size,music,music_size,bank,bank_size,drum_only);
        run_control(player,player_size,music,music_size,bank,bank_size,1000); free(music); free(bank);
    } else {
        uint8_t music[4096],bank[8224]; size_t music_size=mpt_md1_fixture_music(music);
        for (unsigned count=2;count<=16;count+=14) {
            size_t bank_size=mpt_md1_fixture_bank(bank,count); run(player,player_size,music,music_size,bank,bank_size,drum_only);
            for(unsigned clock=0;clock<((half_play_only||control_clock_only)?2u:1u);clock++){
                half_play_ntsc=clock!=0;
                uint8_t control_music[4096]; size_t control_size=mpt_md2_control_music(control_music);
                run_control(player,player_size,control_music,control_size,bank,bank_size,128);
                for (unsigned mode=0;mode<2;++mode) {
                    control_size=mpt_md2_player_music(control_music,mode!=0);
                    run_control(player,player_size,control_music,control_size,bank,bank_size,128);
                }
                if(control_clock_only&&getenv("MPT_MD2_INSTRUMENT_MATRIX")){
                    const unsigned amounts[]={0,7,15};
                    for(unsigned action=0;action<8;++action)for(unsigned mode=0;mode<8;++mode){
                        if(action&&mode)continue; /* Actions skip the modulation path. */
                        for(unsigned a=0;a<3;++a){
                            control_size=mpt_md2_player_music(control_music,false);
                            unsigned off=word(control_music+6)-0x4000u+6u;
                            for(unsigned step=0;step<16;++step)control_music[off+2u*step+1u]=(uint8_t)action;
                            control_music[off+32]=(uint8_t)(mode*16u+amounts[a]);
                            control_music[off+33]=0; /* Immediate modulation, bank 0. */
                            control_music[off+34]=3;
                            run_control(player,player_size,control_music,control_size,bank,bank_size,128);
                        }
                    }
                }
            }
        }
    }
    if(pair_refresh&&control_clock_only)puts("PASS: original MD2 refreshed control clock: real refresh stalls, predicted R5/STOP and drum edges");
    else if(pair_refresh)puts("PASS: original MD2 refreshed pair clock: physical VCOUNT reads, writes and repeat/RTS");
    if(oracle_pcm_frames)printf("PASS: native timed PCM vs original MD2 execution: %llu complete frames at %u Hz and identical POKEY/integrator states; no hardware PCM claim\n",(unsigned long long)oracle_pcm_frames,oracle_pcm_rate);
    free(player); return 0;
}
