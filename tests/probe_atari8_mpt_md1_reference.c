/* Optional original-code oracle for MD1 controller, sampler checkpoints,
 * PCM and R5-relative instrument timing; not automatic whole-song IRQs. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_player.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_instrument_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_control_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md1_stream_pcm.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { INIT,TRIGGER,STREAM,NOPY,POINTER,END,ACTIVE,WRITE_OFFSET,OWNER,INSTR_LO,INSTR_HI,PLAY,MODE,BASS_LOW,BASS_HIGH,RANDOM_SITE,HIGH_SYNC,INSTRUMENT_ENTRY,STOP_ENTRY,SYMBOLS };
static const char *const names[]={"INIT","N6","J7","NOPY","ADRS2","LENSMP","CZYSMP","WSKSMP","KANSMP","ADRINL","ADRINH","PLAY","TYPSMP","BSFRQL","BSFRQH","A8","K15H1Z","R5","INIC2"};
static unsigned symbols[SYMBOLS];
static uint64_t writes,triggers,music_calls,music_writes,music_dac,timed_writes,timed_calls;
static bool phases[2][114],fresh_edges[2];
static uint64_t play_pcm_frames;
typedef struct {int16_t frames[8192][2];size_t count;} PlayPcm;
static void capture_play_pcm(void *user,const int16_t frame[2])
{PlayPcm *p=user;CHECK(p->count<8192);memcpy(p->frames[p->count++],frame,sizeof p->frames[0]);}

static uint64_t instrument_calls,instrument_random_reads,prefix_calls,prefix_cycles,play_stalls,play_stall_cycles,tail_calls,tail_writes;
static uint64_t half_points,half_resumes,half_tails,loaded_points,loaded_resumes,prepared_points,prepared_resumes,sync_points[2],sync_resumes[2],byte_points,byte_resumes;
static uint64_t interrupted_calls,resumed_boundaries,resumed_timed_writes;
static uint64_t pcm_cases,pcm_frames;
typedef struct {
    Atari8MptMd1 *native; unsigned last;
    Atari8MptMd1Clock *clock;
    bool collecting,music;
    Atari8Machine *machine;
    Atari8MptWrite writes[16]; unsigned write_count;
    uint8_t random[4],random_seen;
    Atari8MptInstrumentTime instrument_time;
    uint64_t instrument_entry;
    bool instrument_seen,skctl_seen,prefix_seen,prefix_stop;
    uint64_t prefix_cycle,first_write_cycle,return_cycle;
    Atari8MptMd1WriteTime write_time;
} Comparison;
static void observe_instruction(void *user,const Atari8Trace *t)
{
    Comparison *comparison=user;
    if(comparison->collecting&&(t->pc==symbols[INSTRUMENT_ENTRY]||t->pc==symbols[STOP_ENTRY])){
        CHECK(!comparison->prefix_seen&&t->pc==symbols[comparison->prefix_stop?STOP_ENTRY:INSTRUMENT_ENTRY]);
        if(t->cycle!=comparison->prefix_cycle){
            fprintf(stderr,"MD1 prefix: predicted=%llu CPU=%llu PC=%04x\n",(unsigned long long)comparison->prefix_cycle,(unsigned long long)t->cycle,t->pc);exit(1);
        }
        comparison->prefix_seen=true;
    }
    if(comparison->collecting&&t->pc==symbols[INSTRUMENT_ENTRY]){
        CHECK(!comparison->instrument_seen&&t->cycle==comparison->instrument_entry);comparison->instrument_seen=true;
    }
    if (t->pc==symbols[RANDOM_SITE]+3u) {
        CHECK(t->x<4);
        if(comparison->collecting){
            CHECK(comparison->instrument_seen&&comparison->instrument_time.random_cycle[t->x]&&
                t->cycle-comparison->instrument_entry==comparison->instrument_time.random_cycle[t->x]);
            CHECK(!(comparison->random_seen&(1u<<t->x)));comparison->random_seen|=(uint8_t)(1u<<t->x);
            ++instrument_random_reads;
        }
        CHECK(atari8_core_read(&comparison->machine->core,0xd20a,&comparison->random[t->x]));
    }
}
static void observe(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{
    Comparison *comparison=user; Atari8MptMd1Frame frame; (void)cycle;
    if (comparison->collecting) {
        CHECK(comparison->write_count<10&&cycle==comparison->first_write_cycle+comparison->write_time.offsets[comparison->write_count]);
        ++tail_writes;
        if(address==0xd20f){
            CHECK(comparison->instrument_seen&&!comparison->skctl_seen&&
                cycle-comparison->instrument_entry==comparison->instrument_time.first_write_cycle);
            comparison->skctl_seen=true;
        }
        CHECK(comparison->write_count<16);
        comparison->writes[comparison->write_count++]=(Atari8MptWrite){address,value}; return;
    }
    if (comparison->clock) {
        bool transient=comparison->clock->tail_pending;
        Atari8MptMd1TimedFrame timed;
        CHECK(atari8_mpt_md1_clock_next(comparison->clock,comparison->native,&timed)==ATARI8_MPT_OK);
        if (timed.cycle!=cycle) {
            fprintf(stderr,"MD1 timing mismatch: native=%llu original=%llu variant=%u refresh=%u position=%lu low=%u remaining=%llu pc=%04x\n",
                (unsigned long long)timed.cycle,(unsigned long long)cycle,
                (unsigned)comparison->native->bank->variant,comparison->clock->refresh,
                (unsigned long)comparison->native->position,comparison->native->low,
                (unsigned long long)comparison->clock->remaining,comparison->machine->cpu.pc); exit(1);
        }
        frame=timed.write; if (transient) ++half_tails;
        if (comparison->music) ++resumed_timed_writes; else ++timed_writes;
    } else CHECK(atari8_mpt_md1_next(comparison->native,&frame)==ATARI8_MPT_OK);
    if (frame.address!=address || frame.value!=value) {
        fprintf(stderr,"MD1 mismatch after %llu writes: native=%04x:%02x original=%04x:%02x\n",
            (unsigned long long)writes,frame.address,frame.value,address,value); exit(1);
    }
    CHECK(frame.level==(value&15u)); comparison->last+=frame.last;
    if (comparison->music) ++music_dac; else ++writes;
}
static uint8_t *read_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb"); CHECK(f && !fseek(f,0,SEEK_END)); long length=ftell(f);
    CHECK(length>0 && length<=131072 && !fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)length); CHECK(p && fread(p,1,(size_t)length,f)==(size_t)length && !fclose(f));
    *size=(size_t)length; return p;
}
static unsigned word(const uint8_t *p) { return p[0]|(unsigned)p[1]<<8; }
static void load_player(Atari8Machine *m,const uint8_t *p,size_t size)
{
    for (size_t off=0;off<size;) {
        CHECK(size-off>=2); if (word(p+off)==65535) { off+=2; continue; }
        CHECK(size-off>=4); unsigned first=word(p+off),last=word(p+off+2); off+=4;
        CHECK(last>=first && last-first+1<=size-off);
        CHECK(atari8_machine_load(m,(uint16_t)first,p+off,last-first+1)); off+=last-first+1;
    }
}
static void read_labels(const char *path)
{
    FILE *f=fopen(path,"r"); CHECK(f); char line[256];
    while (fgets(line,sizeof line,f)) {
        char a[40],b[40],c[40],*address,*name;
        int n=sscanf(line,"%39s %39s %39s",a,b,c);
        if (n==2) { address=a; name=b; }
        else if (n==3) { address=b; name=c; } else continue;
        for (unsigned i=0;i<SYMBOLS;++i) if (!strcmp(name,names[i])) {
            char *end; unsigned long value=strtoul(address,&end,16);
            CHECK(!*end && value>0 && value<65532); symbols[i]=(unsigned)value;
        }
    }
    CHECK(!ferror(f) && !fclose(f));
    for (unsigned i=0;i<SYMBOLS;++i) if (!symbols[i]) {
        fprintf(stderr,"Missing original player symbol: %s\n",names[i]); exit(1);
    }
}
static void run(const uint8_t *player,size_t player_size,const uint8_t *bytes,
    size_t size,Atari8MptVariant variant,unsigned notes,bool refresh)
{
    uint8_t music[4096]; size_t music_size=mpt_md1_fixture_music(music);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd1 native;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,size,variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_open(&native,&module,&bank)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,false,false,48000,true,NULL,NULL)); m->count_only=true;
    m->sap_host_scheduled=refresh;
    load_player(m,player,player_size);
    CHECK(atari8_machine_load(m,0x3000,bytes,32));
    for (unsigned i=0;i<bank.count;++i) {
        Atari8MptSpan span=bank.samples[i];
        CHECK(span.address>=0x4000 && atari8_machine_load(m,span.address,span.data,span.size));
    }
    m->cpu.a=3; m->cpu.x=0x30; m->cpu.y=0;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],10000)==ATARI8_MACHINE_OK);
    m->cpu.p=(uint8_t)((m->cpu.p&~1u)|(variant==ATARI8_MPT_D15));
    CHECK(atari8_machine_call(m,(uint16_t)symbols[NOPY],10000)==ATARI8_MACHINE_OK);
    Atari8MptMd1Clock clock;
    Comparison comparison={0}; comparison.clock=&clock; comparison.native=&native; comparison.machine=m; m->observe_pokey_write=observe; m->observer_context=&comparison;
    for (unsigned note=0;note<notes;++note) for (unsigned channel=0;channel<4;++channel) {
        CHECK(atari8_mpt_md1_trigger(&native,(uint8_t)note,channel)==ATARI8_MPT_OK);
        m->ram[symbols[INSTR_LO]+channel]=0x55; m->ram[symbols[INSTR_HI]+channel]=0x66;
        m->cpu.a=(uint8_t)(note-1u); m->cpu.x=(uint8_t)channel;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[TRIGGER],10000)==ATARI8_MACHINE_OK); ++triggers;
        CHECK(m->ram[symbols[OWNER]]==native.channel && m->ram[symbols[WRITE_OFFSET]]==channel*2);
        CHECK(!m->ram[symbols[INSTR_LO]+channel] && !m->ram[symbols[INSTR_HI]+channel]);
        CHECK((m->ram[symbols[ACTIVE]]!=0)==native.active && !m->ram[symbols[POINTER]]);
        unsigned phase=(note*4u+channel)%114u;
        unsigned wait=(phase+114u-(unsigned)(m->master_cycles%114u))%114u;
        if (wait) CHECK(atari8_machine_idle(m,wait)==ATARI8_MACHINE_OK);
        CHECK(atari8_mpt_md1_clock_open_timed(&clock,&native,m->master_cycles,refresh)==ATARI8_MPT_OK);
        phases[variant==ATARI8_MPT_D15][phase]=true; ++timed_calls;
        unsigned sample=native.sample;
        if (sample>=bank.count) {
            CHECK(!m->ram[symbols[POINTER]+1] && !m->ram[symbols[END]]);
            uint64_t before=writes;
            CHECK(atari8_machine_call(m,(uint16_t)symbols[STREAM],10000)==ATARI8_MACHINE_OK);
            CHECK(writes==before && m->master_cycles==clock.finish_cycle); continue;
        }
        Atari8MptSpan span=bank.samples[sample];
        CHECK(m->ram[symbols[POINTER]+1]==span.address/256u && m->ram[symbols[END]]==(span.address+span.size)/256u);
        comparison.last=0; uint64_t before=writes; m->cpu.y=0;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[STREAM],span.size*1024u+10000u)==ATARI8_MACHINE_OK);
        CHECK(writes-before==span.size*2u && comparison.last==1 && !native.active && native.position==span.size);
        CHECK(m->master_cycles==clock.finish_cycle);
        CHECK(!m->ram[symbols[ACTIVE]] && m->ram[symbols[POINTER]+1]==(span.address+span.size)/256u);
        CHECK(m->ram[symbols[OWNER]]==channel); /* EOF does not release ownership. */
        Atari8MptMd1Frame out,saved; memset(&out,0xa5,sizeof out); saved=out;
        CHECK(atari8_mpt_md1_next(&native,&out)==ATARI8_MPT_EOF && !memcmp(&out,&saved,sizeof out));
    }
    free(m);
}
/* Host-managed subroutine frame, like machine_call, but allow stepping to
 * a J7 checkpoint before returning. This is not hardware IRQ entry timing. */
static uint8_t start_stream(Atari8Machine *m)
{
    uint8_t sp=m->cpu.sp;
    m->ram[0x100u|m->cpu.sp]=0xff; --m->cpu.sp;
    m->ram[0x100u|m->cpu.sp]=0xfe; --m->cpu.sp;
    m->cpu.pc=(uint16_t)symbols[STREAM]; return sp;
}
static bool stream_checkpoint(Atari8Machine *m,Comparison *comparison,uint8_t sp,unsigned target,unsigned half)
{
    uint64_t before=music_dac,start=m->master_cycles;
    for (;;) {
        if (m->cpu.pc==0xffffu && m->cpu.sp==sp) return false;
        unsigned checkpoint=half ? symbols[HIGH_SYNC]+(half==6 ? 22u : half==5 ? 19u : half==4 ? 16u
            : half==3 ? 13u : (half==2 ? 11u : 9u)) : symbols[STREAM];
        if (m->cpu.pc==checkpoint && music_dac-before>=target) {
            uint64_t boundary;
            Atari8MptResult r=half==6 ? atari8_mpt_md1_clock_byte_boundary(comparison->clock,comparison->native,&boundary)
                : half>=4 ? atari8_mpt_md1_clock_sync_boundary(comparison->clock,comparison->native,
                    half==4 ? ATARI8_MD1_SYNC_AFTER_PATCH : ATARI8_MD1_SYNC_BEFORE_DAC,&boundary)
                : half==3 ? atari8_mpt_md1_clock_prepared_boundary(comparison->clock,comparison->native,&boundary)
                : half==2 ? atari8_mpt_md1_clock_loaded_boundary(comparison->clock,comparison->native,&boundary)
                : half ? atari8_mpt_md1_clock_half_boundary(comparison->clock,comparison->native,&boundary)
                : atari8_mpt_md1_clock_boundary(comparison->clock,comparison->native,&boundary);
            if (r==ATARI8_MPT_OK) {
                CHECK(boundary==m->master_cycles);
                if (half==6) ++byte_points;
                else if (half>=4) ++sync_points[half-4];
                else if (half==3) ++prepared_points;
                else if (half==2) ++loaded_points;
                else if (half) ++half_points; else ++resumed_boundaries;
                return true;
            }
            CHECK(r==ATARI8_MPT_EOF || r==ATARI8_MPT_UNSUPPORTED);
        }
        CHECK(m->master_cycles-start<UINT64_C(100000000));
        CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
    }
}
static void run_music(const uint8_t *player,size_t player_size,const uint8_t *music,size_t music_size,
    const uint8_t *bytes,size_t size,Atari8MptVariant variant,unsigned calls,unsigned interrupted)
{
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd1Player native;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK && !module.padded_tracks);
    CHECK(atari8_mpt_bank_parse(bytes,size,variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_player_open(&native,&module,&bank,0,calls)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,false,false,48000,true,NULL,NULL)); m->count_only=true;
    load_player(m,player,player_size);
    CHECK(atari8_machine_load(m,module.load_address,music+6,music_size-6));
    /* The native reader borrows bytes, while the guest needs non-overlapping
     * RAM. Relocate only the guest bank header/data, preserving native input. */
    unsigned first=bank.first_page;
    Atari8MptSpan last=bank.samples[bank.count-1];
    unsigned pages=(unsigned)((last.address+last.size)/256u)-first,target=0;
    for (unsigned page=0x40;page+pages<=255;++page) {
        unsigned begin=page*256u,end=(page+pages)*256u;
        if (!(end<=module.load_address || begin>module.end_address)) continue;
        if (!(end<=0xd000u || begin>=0xd800u)) continue;
        target=page; break;
    }
    CHECK(target);
    uint8_t header[32]; memcpy(header,bytes,32);
    for (unsigned i=0;i<bank.count;++i) {
        header[i]=(uint8_t)(header[i]-first+target);
        header[i+16]=(uint8_t)(header[i+16]-first+target);
        Atari8MptSpan span=bank.samples[i];
        CHECK(atari8_machine_load(m,(uint16_t)((span.address/256u-first+target)*256u),span.data,span.size));
    }
    unsigned header_address=0x3000;const char *low=getenv("MPT_MD1_BANK_LOW");
    if(low){char *end;unsigned long value=strtoul(low,&end,10);CHECK(*low&&!*end&&value<=255);header_address+=(unsigned)value;}
    CHECK(atari8_machine_load(m,(uint16_t)header_address,header,32));
    m->cpu.a=0; m->cpu.x=(uint8_t)(module.load_address>>8); m->cpu.y=(uint8_t)module.load_address;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    m->cpu.a=3; m->cpu.x=(uint8_t)(header_address>>8); m->cpu.y=(uint8_t)header_address;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],10000)==ATARI8_MACHINE_OK);
    m->cpu.a=2; m->cpu.x=m->cpu.y=0;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    m->ram[symbols[MODE]]=1; /* Paused MD1 loop; explicit PLAY callbacks below. */
    m->cpu.p=(uint8_t)((m->cpu.p&~1u)|(variant==ATARI8_MPT_D15));
    CHECK(atari8_machine_call(m,(uint16_t)symbols[NOPY],10000)==ATARI8_MACHINE_OK);
    CHECK(symbols[BASS_LOW]+256<=65536 && symbols[BASS_HIGH]+256<=65536);
    Atari8MptBassTable bass={m->ram+symbols[BASS_LOW],m->ram+symbols[BASS_HIGH],256};
    Comparison comparison={0}; comparison.native=&native.sampler; comparison.machine=m; comparison.music=true;
    m->observe_pokey_write=observe; m->observe_instruction=observe_instruction; m->observer_context=&comparison;
    Atari8MptSequence timed_sequence=native.sequence;Atari8MptMd1ControlClock control_clock={0};
    Atari8MptMd1ControlProfile profile={&bank,(uint16_t)header_address};
    Atari8MptMd1Clock clock; bool running=false,page_pause=false; unsigned paused_half=0; uint8_t stream_sp=0;
    for (unsigned call=0;call<calls;++call) {
        Atari8Cpu preserved=m->cpu;
        comparison.collecting=true; comparison.write_count=0; memset(comparison.random,0,4);
        comparison.instrument_seen=comparison.skctl_seen=false;comparison.random_seen=0;
        Atari8MptMd1Player staged=native;Atari8MptMd1PlayerFrame staged_frame;const uint8_t dummy_random[4]={0};
        CHECK(atari8_mpt_md1_player_step(&staged,dummy_random,&bass,&staged_frame)==ATARI8_MPT_OK);
        Atari8MptControlTime prefix;
        CHECK(atari8_mpt_md1_control_clock_step(&timed_sequence,&control_clock,(uint16_t)symbols[PLAY],&profile,&prefix)==ATARI8_MPT_OK);
        CHECK(!memcmp(&prefix.control,&staged_frame.music.control,sizeof prefix.control)&&!memcmp(&timed_sequence,&staged.sequence,sizeof timed_sequence));
        CHECK(control_clock.sample_owner==staged.sampler.channel&&control_clock.live_instruments==staged_frame.live_instruments);
        uint32_t stall=0;
        if(running&&(paused_half==4||paused_half==5))CHECK(atari8_mpt_md1_clock_play_stall(&clock,&native.sampler,
            paused_half==4?ATARI8_MD1_SYNC_AFTER_PATCH:ATARI8_MD1_SYNC_BEFORE_DAC,m->master_cycles,&stall)==ATARI8_MPT_OK);
        if(stall){++play_stalls;play_stall_cycles+=stall;}
        comparison.prefix_seen=false;comparison.prefix_stop=prefix.stop_entry;comparison.prefix_cycle=m->master_cycles+stall+prefix.cycles;comparison.instrument_entry=comparison.prefix_cycle;
        ++prefix_calls;prefix_cycles+=prefix.cycles;
        if(!staged_frame.music.control.stopped)CHECK(atari8_mpt_md1_instrument_clock(&native.instrument,
            &staged_frame.music.control,staged_frame.live_instruments,(uint16_t)symbols[PLAY],&comparison.instrument_time)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md1_player_write_time(&staged_frame,(uint16_t)symbols[PLAY],
            (uint16_t)symbols[BASS_LOW],(uint16_t)symbols[BASS_HIGH],&comparison.write_time)==ATARI8_MPT_OK);
        comparison.first_write_cycle=comparison.prefix_cycle+(prefix.stop_entry?
            comparison.write_time.stop_first_cycle:comparison.instrument_time.first_write_cycle);
        comparison.return_cycle=comparison.first_write_cycle+comparison.write_time.return_offset;
        Atari8MptPcm planned;CHECK(atari8_mpt_pcm_seed(&planned,&m->core,&m->pcm,m->master_cycles,m->nonlinear_mix)==ATARI8_MPT_OK);
        Atari8MptMd1Player played=native;Atari8MptMd1PlayFrame play_frame;
        Atari8MptMd1PlaySchedule schedule={{m->master_cycles,0,(uint16_t)symbols[PLAY],(uint16_t)symbols[BASS_LOW],(uint16_t)symbols[BASS_HIGH],false},profile,stall};
        CHECK(atari8_mpt_md1_play_pcm_step(&played,&planned,&bass,&schedule,&play_frame)==ATARI8_MPT_OK);
        CHECK(play_frame.first_write_cycle==comparison.first_write_cycle&&play_frame.return_cycle==comparison.return_cycle);
        PlayPcm capture={0};m->sink=capture_play_pcm;m->sink_context=&capture;m->count_only=false;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[PLAY],200000)==ATARI8_MACHINE_OK);
        m->sink=NULL;m->sink_context=NULL;m->count_only=true;
        CHECK(m->master_cycles==comparison.return_cycle);++tail_calls;
        size_t total=0,n;int16_t pcm[37][2];Atari8MptResult audio_result;
        do{audio_result=atari8_mpt_pcm_read(&planned,pcm,37,&n);CHECK(total+n<=capture.count);
            CHECK(!memcmp(pcm,capture.frames+total,n*sizeof pcm[0]));total+=n;}while(audio_result==ATARI8_MPT_OK);
        CHECK(audio_result==ATARI8_MPT_EOF&&total==capture.count&&planned.cycle==m->master_cycles);
        CHECK(!memcmp(&planned.core,&m->core,sizeof m->core)&&!memcmp(&planned.pcm,&m->pcm,sizeof m->pcm));play_pcm_frames+=total;
        for(unsigned ch=0;ch<4;++ch){
            CHECK(play_frame.random[ch]==comparison.random[ch]);
            CHECK(play_frame.random_cycle[ch]==(comparison.instrument_time.random_cycle[ch]&&!prefix.stop_entry?
                comparison.instrument_entry+comparison.instrument_time.random_cycle[ch]:0));
        }
        Atari8MptMd1PlayerFrame frame;
        CHECK(atari8_mpt_md1_player_step(&native,comparison.random,&bass,&frame)==ATARI8_MPT_OK);
        CHECK(comparison.prefix_seen&&!memcmp(&played,&native,sizeof native)&&!memcmp(&play_frame.frame,&frame,sizeof frame));
        CHECK(frame.music.write_count==comparison.write_count);
        for (unsigned i=0;i<frame.music.write_count;++i) {
            if (frame.music.writes[i].address!=comparison.writes[i].address || frame.music.writes[i].value!=comparison.writes[i].value) {
                fprintf(stderr,"MD1 PLAY call=%u write=%u native=%04x:%02x original=%04x:%02x\n",call+1,i,
                    frame.music.writes[i].address,frame.music.writes[i].value,comparison.writes[i].address,comparison.writes[i].value);
                exit(1);
            }
        }
        if(!frame.music.control.stopped){
            CHECK(comparison.instrument_seen&&comparison.skctl_seen);unsigned expected=0;
            for(unsigned ch=0;ch<4;++ch)if(comparison.instrument_time.random_cycle[ch])expected|=1u<<ch;
            CHECK(comparison.random_seen==expected);++instrument_calls;
        }else CHECK(!comparison.instrument_seen&&!comparison.skctl_seen&&!comparison.random_seen);
        CHECK(native.sampler.channel==m->ram[symbols[OWNER]]);
        if (running && paused_half==6 && !clock.expected.active && !frame.triggered &&
            !frame.cancelled && !frame.music.control.stopped) {
            /* Logical EOF consumed the final DAC byte; CZYSMP clears after INY. */
            CHECK(!native.sampler.active && m->ram[symbols[ACTIVE]]==2);
        } else CHECK(native.sampler.active==(m->ram[symbols[ACTIVE]]!=0));
        for (unsigned ch=0;ch<4;++ch) {
            unsigned pointer=m->ram[symbols[INSTR_LO]+ch]|(unsigned)m->ram[symbols[INSTR_HI]+ch]<<8;
            unsigned expected=native.instrument_live[ch] ? module.instruments[native.sequence.channels[ch].instrument].address : 0;
            CHECK(pointer==expected);
        }
        ++music_calls; music_writes+=frame.music.write_count;
        comparison.collecting=false; comparison.last=0;
        if (interrupted) {
            ++interrupted_calls;
            if (running) {
                CHECK(m->cpu.sp==preserved.sp);
                m->cpu.pc=preserved.pc; m->cpu.a=preserved.a; m->cpu.x=preserved.x;
                m->cpu.y=preserved.y; m->cpu.p=preserved.p;
                if (!paused_half && clock.fresh_entry && native.sampler.active && native.sampler.position) {
                    CHECK(m->ram[symbols[ACTIVE]]==1); /* Retrigger still awaits J7 initialization. */
                    unsigned sensitive=variant==ATARI8_MPT_D8 ? 74u : 68u;
                    unsigned wait=(sensitive+114u-(unsigned)(m->master_cycles%114u))%114u+114u;
                    CHECK(atari8_machine_idle(m,wait)==ATARI8_MACHINE_OK);
                    fresh_edges[variant==ATARI8_MPT_D15]=true;
                }
                if (paused_half) {
                    Atari8MptMd1HalfChange change=frame.triggered ? ATARI8_MD1_HALF_TRIGGER
                        : ((frame.cancelled || frame.music.control.stopped) ? ATARI8_MD1_HALF_CANCEL : ATARI8_MD1_HALF_KEEP);
                    uint8_t unmapped=m->ram[(uint8_t)clock.expected.position];
                    CHECK((paused_half==6 ? atari8_mpt_md1_clock_resume_byte(&clock,&native.sampler,m->master_cycles,change)
                        : paused_half>=4 ? atari8_mpt_md1_clock_resume_sync(&clock,&native.sampler,m->master_cycles,change,
                            paused_half==4 ? ATARI8_MD1_SYNC_AFTER_PATCH : ATARI8_MD1_SYNC_BEFORE_DAC)
                        : paused_half==3 ? atari8_mpt_md1_clock_resume_prepared(&clock,&native.sampler,m->master_cycles,change)
                        : paused_half==2 ? atari8_mpt_md1_clock_resume_loaded(&clock,&native.sampler,m->master_cycles,change)
                        : atari8_mpt_md1_clock_resume_half(&clock,&native.sampler,m->master_cycles,change,&unmapped))==ATARI8_MPT_OK);
                    if (paused_half==6) ++byte_resumes;
                    else if (paused_half>=4) ++sync_resumes[paused_half-4];
                    else if (paused_half==3) ++prepared_resumes;
                    else if (paused_half==2) ++loaded_resumes; else ++half_resumes;
                } else CHECK(atari8_mpt_md1_clock_resume(&clock,&native.sampler,m->master_cycles)==ATARI8_MPT_OK);
            } else {
                CHECK(atari8_mpt_md1_clock_open(&clock,&native.sampler,m->master_cycles)==ATARI8_MPT_OK);
                stream_sp=start_stream(m); running=true;
            }
            comparison.clock=&clock;
            unsigned next_half=interrupted>=6 ? interrupted-2u : interrupted==5 ? 3u : interrupted==4 ? 2u : (interrupted==2 || (interrupted==3 && !paused_half));
            unsigned target_writes=next_half==6 ? 2u : next_half ? 1u : (interrupted==3 && paused_half ? 1u : 2u);
            if (!page_pause && native.sampler.active && (bank.samples[native.sampler.sample].size>256 || next_half) && !native.sampler.position) {
                target_writes=next_half && next_half!=6 ? 511u : 512u; page_pause=true;
            }
            running=stream_checkpoint(m,&comparison,stream_sp,target_writes,next_half);
            paused_half=running ? next_half : 0;
            if (!running) CHECK(m->master_cycles==clock.finish_cycle && !native.sampler.active);
        } else {
            /* Continuous drain is the older non-interrupt comparison. */
            uint64_t before=music_dac;
            size_t length=native.sampler.active ? bank.samples[native.sampler.sample].size : 0;
            m->cpu.y=0;
            CHECK(atari8_machine_call(m,(uint16_t)symbols[STREAM],length*1024u+10000u)==ATARI8_MACHINE_OK);
            CHECK(music_dac-before==length*2u && comparison.last==(length ? 1u : 0u));
            CHECK(!native.sampler.active && !m->ram[symbols[ACTIVE]]);
        }
        if (frame.music.control.stopped) break;
    }
    if (running) {
        CHECK(!stream_checkpoint(m,&comparison,stream_sp,UINT32_MAX,false));
        CHECK(m->master_cycles==clock.finish_cycle && !native.sampler.active);
    }
    free(m);
}
typedef struct { Atari8MptMd1Pcm *native; uint64_t frames; } PcmComparison;
static void compare_pcm(void *user,const int16_t expected[2])
{
    PcmComparison *comparison=user; int16_t actual[2];
    CHECK(atari8_mpt_md1_pcm_next(comparison->native,actual)==ATARI8_MPT_OK);
    if (actual[0]!=expected[0] || actual[1]!=expected[1]) {
        fprintf(stderr,"MD1 PCM mismatch frame=%llu native=%d:%d original=%d:%d\n",
            (unsigned long long)comparison->frames,actual[0],actual[1],expected[0],expected[1]); exit(1);
    }
    ++comparison->frames;
}
static void run_pcm(const uint8_t *player,size_t player_size,const uint8_t *bytes,size_t size,
    Atari8MptVariant variant,uint8_t note,unsigned channel,uint32_t rate,bool ntsc,bool dc,bool refresh)
{
    uint8_t music[4096]; size_t music_size=mpt_md1_fixture_music(music);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd1Pcm native;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,size,variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_pcm_open_timed(&native,&module,&bank,note,channel,rate,ntsc,dc,refresh)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,ntsc,false,rate,dc,NULL,NULL)); m->count_only=true;
    load_player(m,player,player_size); CHECK(atari8_machine_load(m,0x3000,bytes,32));
    for (unsigned i=0;i<bank.count;++i) {
        Atari8MptSpan span=bank.samples[i]; CHECK(span.address>=0x4000);
        CHECK(atari8_machine_load(m,span.address,span.data,span.size));
    }
    m->cpu.a=3; m->cpu.x=0x30; m->cpu.y=0;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],10000)==ATARI8_MACHINE_OK);
    m->cpu.p=(uint8_t)((m->cpu.p&~1u)|(variant==ATARI8_MPT_D15));
    CHECK(atari8_machine_call(m,(uint16_t)symbols[NOPY],10000)==ATARI8_MACHINE_OK);
    m->cpu.a=(uint8_t)(note-1u); m->cpu.x=(uint8_t)channel;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[TRIGGER],10000)==ATARI8_MACHINE_OK);
    /* Establish the exact same clean sound/integrator state at J7 entry.
     * Init/trigger host calls are setup, not part of this sample audition. */
    atari8_core_reset(&m->core,ntsc,false);
    CHECK(ntsc ? atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,dc)
        : atari8_pcm_init(&m->pcm,1773447,rate,1,dc));
    atari8_pcm_set_band_limited(&m->pcm,dc);
    m->master_cycles=m->frames=0; m->count_only=false; m->sap_host_scheduled=refresh;
    PcmComparison comparison={&native,0}; m->sink=compare_pcm; m->sink_context=&comparison;
    m->cpu.y=0;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[STREAM],native.end_cycle+1000u)==ATARI8_MACHINE_OK);
    CHECK(comparison.frames==native.length && m->frames==native.length && native.position==native.length);
    CHECK(m->master_cycles==native.end_cycle && native.cycle==native.end_cycle);
    CHECK(!memcmp(&m->core,&native.core,sizeof native.core) && !memcmp(&m->pcm,&native.pcm,sizeof native.pcm));
    int16_t out[2]={1234,-2345};
    CHECK(atari8_mpt_md1_pcm_next(&native,out)==ATARI8_MPT_EOF && out[0]==1234 && out[1]==-2345);
    pcm_frames+=comparison.frames; ++pcm_cases; free(m);
}
static uint64_t continuous_frames,continuous_calls,continuous_writes;
static unsigned continuous_cases;
static void stream_window(Atari8MptPcm *audio,Atari8Machine *m,PlayPcm *capture)
{
    size_t total=0,n;int16_t frames[37][2];Atari8MptResult r;
    do{r=atari8_mpt_pcm_read(audio,frames,37,&n);CHECK(total+n<=capture->count);
        CHECK(!memcmp(frames,capture->frames+total,n*sizeof frames[0]));total+=n;}while(r==ATARI8_MPT_OK);
    CHECK(r==ATARI8_MPT_EOF&&total==capture->count&&audio->cycle==m->master_cycles);
    if(memcmp(&audio->core,&m->core,sizeof m->core)||memcmp(&audio->pcm,&m->pcm,sizeof m->pcm)){
        fprintf(stderr,"continuous state cycle=%llu pc=%04x core=%d pcm=%d\n",(unsigned long long)m->master_cycles,m->cpu.pc,
            memcmp(&audio->core,&m->core,sizeof m->core),memcmp(&audio->pcm,&m->pcm,sizeof m->pcm));
        const unsigned char *a=(const unsigned char *)&audio->core,*b=(const unsigned char *)&m->core;
        for(size_t i=0;i<sizeof m->core;++i)if(a[i]!=b[i]){fprintf(stderr,"core byte %zu native=%u original=%u\n",i,a[i],b[i]);break;}
        CHECK(false);
    }
    continuous_frames+=total;capture->count=0;
}
static void stream_until(Atari8Machine *m,uint64_t cycle)
{
    while(m->master_cycles<cycle)CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
    CHECK(m->master_cycles==cycle);
}
/* Continuous hardware/integrator from cold reset and native INIT plans.
 * CPU registers are preserved by the test host around explicit callbacks;
 * this deliberately does not pretend to be an automatic hardware IRQ grid. */
static void run_stream_pcm(const uint8_t *code,size_t code_size,Atari8MptVariant variant,
    Atari8MptMd1PcmPoint point,uint32_t rate,bool ntsc,bool random,bool refresh)
{
    uint8_t music[4096],bytes[8224];size_t ms=mpt_md1_control_music(music,random),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;Atari8MptMd1Player player;Atari8MptPcm audio;Atari8MptMd1PcmStream stream;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_player_open(&player,&module,&bank,0,64)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_pcm_open(&audio,rate,ntsc,true,random)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m);CHECK(m);PlayPcm capture={0};
    CHECK(atari8_machine_init(m,ntsc,false,rate,true,capture_play_pcm,&capture));m->nonlinear_mix=random;
    m->sap_host_scheduled=refresh;
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
    atari8_pcm_set_band_limited(&m->pcm,true);
    load_player(m,code,code_size);CHECK(atari8_machine_load(m,module.load_address,music+6,ms-6));
    CHECK(atari8_machine_load(m,0x3000,bytes,32));
    for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
    const unsigned commands[]={0,3,2};
    for(unsigned i=0;i<3;++i){
        unsigned cmd=commands[i];m->cpu.a=(uint8_t)cmd;
        m->cpu.x=cmd==3?0x30:(cmd==0?(uint8_t)(module.load_address>>8):0);
        m->cpu.y=cmd==0?(uint8_t)module.load_address:0;
        if(cmd==3){Atari8MptSamplerInitFrame frame;CHECK(atari8_mpt_sampler_init_queue(&audio,3,m->cpu.x,
            (uint16_t)symbols[INIT],audio.cycle,refresh,&frame)==ATARI8_MPT_OK);}
        else{Atari8MptInitFrame frame;CHECK((refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,cmd,module.load_address,
            (uint16_t)symbols[INIT],audio.cycle,&frame)==ATARI8_MPT_OK);}
        CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);stream_window(&audio,m,&capture);
    }
    Atari8MptSamplerInitFrame init;
    CHECK(atari8_mpt_md1_stream_pcm_init_timed(&stream,&player,&audio,(uint16_t)symbols[INIT],audio.cycle,refresh,&init)==ATARI8_MPT_OK);
    (void)start_stream(m);m->cpu.pc=(uint16_t)symbols[INIT];m->cpu.a=5;m->cpu.x=variant==ATARI8_MPT_D15?1:0;m->cpu.y=0;
    stream_until(m,init.end_cycle);CHECK(m->cpu.pc==symbols[STREAM]);stream_window(&audio,m,&capture);
    Atari8MptBassTable bass={m->ram+symbols[BASS_LOW],m->ram+symbols[BASS_HIGH],256};
    bool stopped=false,page_tested=false;
    for(unsigned call=0;!stopped;++call){
        CHECK(call<64);Atari8Cpu saved=m->cpu;Atari8MptMd1PlayFrame frame;
        Atari8MptMd1PlaySchedule schedule={{audio.cycle,0,(uint16_t)symbols[PLAY],(uint16_t)symbols[BASS_LOW],
            (uint16_t)symbols[BASS_HIGH],refresh},{&bank,0x3000},0};
        uint8_t unmapped=m->ram[(uint8_t)stream.clock.expected.position];
        CHECK(atari8_mpt_md1_stream_pcm_play(&stream,&player,&audio,&bass,&schedule,&unmapped,&frame)==ATARI8_MPT_OK);
        CHECK(atari8_machine_call(m,(uint16_t)symbols[PLAY],200000)==ATARI8_MACHINE_OK);
        CHECK(m->cpu.sp==saved.sp);m->cpu.pc=saved.pc;m->cpu.a=saved.a;m->cpu.x=saved.x;m->cpu.y=saved.y;m->cpu.p=saved.p;
        stream_window(&audio,m,&capture);++continuous_calls;stopped=frame.frame.music.control.stopped;
        unsigned minimum=!page_tested&&player.sampler.active?511u:1u;page_tested|=player.sampler.active;
        for(unsigned step=0;;++step){
            CHECK(step<2048);Atari8MptMd1PcmSlice slice;
            Atari8MptResult r=atari8_mpt_md1_stream_pcm_next(&stream,&player,&audio,&slice);
            if(r==ATARI8_MPT_EOF){
                CHECK(!stream.clock.remaining&&m->master_cycles==stream.clock.finish_cycle);
                if(stopped)break;
                uint64_t cycle;CHECK(atari8_mpt_md1_stream_pcm_loop(&stream,&player,&audio,(uint16_t)symbols[INIT],&cycle)==ATARI8_MPT_OK);
                stream_until(m,cycle);CHECK(m->cpu.pc==symbols[STREAM]);stream_window(&audio,m,&capture);break;
            }
            CHECK(r==ATARI8_MPT_OK);continuous_writes+=slice.has_write;stream_until(m,slice.end_cycle);stream_window(&audio,m,&capture);
            if(!stopped&&slice.has_write&&step+1u>=minimum){
                uint64_t cycle;r=atari8_mpt_md1_stream_pcm_park(&stream,&player,&audio,point,&cycle);
                if(r==ATARI8_MPT_OK){stream_until(m,cycle);stream_window(&audio,m,&capture);break;}
                CHECK(r==ATARI8_MPT_UNSUPPORTED||r==ATARI8_MPT_EOF);
            }
        }
    }
    ++continuous_cases;free(m);
}
/* Fast row fixtures restore a positive timer before their final note so
 * the explicit stop is reached, instead of testing a 256-call timer wrap. */
static size_t finish_fast_fixture(uint8_t music[4096],size_t size)
{
    CHECK(size<4096);
    music[size]=music[size-1]; music[size-1]=0xd2; ++size;
    mpt_put16(music+4,word(music+2)+(unsigned)size-7u); return size;
}
int main(int argc,char **argv)
{
    const char *only=getenv("MPT_MD1_INSTRUMENT_CLOCK_ONLY");
    bool instrument_only=only&&!strcmp(only,"1");
    CHECK(!instrument_only||argc==3||argc==7);
    CHECK(argc==3 || argc==5 || argc==7); size_t player_size; uint8_t *player=read_file(argv[1],&player_size);
    read_labels(argv[2]);
    if (argc==7) {
        CHECK(!strcmp(argv[3],"md1"));
        Atari8MptVariant variant; CHECK(atari8_mpt_variant(argv[5],&variant)==ATARI8_MPT_OK);
        size_t music_size,bank_size; uint8_t *music=read_file(argv[4],&music_size),*bytes=read_file(argv[6],&bank_size);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,false);
        if(!instrument_only){
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,1);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,2);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,3);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,4);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,5);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,6);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,7);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000,8);
        }
        free(bytes); free(music);
    } else if (argc==5) {
        Atari8MptVariant variant; CHECK(atari8_mpt_variant(argv[3],&variant)==ATARI8_MPT_OK);
        size_t size; uint8_t *bytes=read_file(argv[4],&size);
        for(unsigned refresh=0;refresh<2;++refresh)
            run(player,player_size,bytes,size,variant,16,refresh!=0);
        for(unsigned refresh=0;refresh<2;++refresh)
            run_pcm(player,player_size,bytes,size,variant,1,0,48000,false,true,refresh!=0);
        free(bytes);
    } else if(instrument_only){
        uint8_t bytes[8224],music[4096];
        for(unsigned count=2;count<=16;count+=14)for(unsigned random=0;random<2;++random)
        for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant){
            size_t bank_size=mpt_md1_fixture_bank(bytes,count),music_size=mpt_md1_control_music(music,random!=0);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,0);
        }
    } else {
        const uint32_t stream_rates[]={8000,44100,192000};
        for(unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
        for(unsigned point=ATARI8_MD1_PCM_J7;point<=ATARI8_MD1_PCM_BYTE;++point)
        for(unsigned rate=0;rate<3;++rate)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned random=0;random<2;++random)
        for(unsigned refresh=0;refresh<2;++refresh)
            run_stream_pcm(player,player_size,(Atari8MptVariant)variant,(Atari8MptMd1PcmPoint)point,stream_rates[rate],ntsc!=0,random!=0,refresh!=0);
        uint8_t bytes[8224];
        for (unsigned count=2;count<=16;count+=14) for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
            size_t size=mpt_md1_fixture_bank(bytes,count);
            for(unsigned refresh=0;refresh<2;++refresh)
                run(player,player_size,bytes,size,(Atari8MptVariant)variant,64,refresh!=0);
        }
        uint8_t music[4096]; size_t bank_size=mpt_md1_fixture_bank(bytes,2);
        for (unsigned random=0;random<2;++random) for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
            size_t music_size=mpt_md1_control_music(music,random!=0);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,false);
            unsigned pattern=word(music+0x46)-0x4000+6;
            music[pattern+1]=2; /* Two-page first sample reaches a page checkpoint. */
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,1);
            music[0x1cf]=1; /* A note, not a timer wait, at the Y=255 checkpoint. */
            if (!random) {
                unsigned c1=word(music+0x48)-0x4000+6;
                music[c1+2]=0x7f; music[c1+3]=1; /* One-page retrigger at old Y=255. */
            }
            music_size=finish_fast_fixture(music,music_size);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,2);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,3);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,4);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,5);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,6);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,7);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,8);
        }
        /* Explicit empty/cancel cases at Y=255, including the final byte. */
        for (unsigned scenario=0;scenario<3;++scenario) for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
            size_t music_size=mpt_md1_control_music(music,false);
            unsigned c0=word(music+0x46)-0x4000+6,c1=word(music+0x48)-0x4000+6;
            music[0x1cf]=1; music[c0+1]=scenario==2 ? 1 : 2;
            if (!scenario) { music[c1+2]=0x7f; music[c1+3]=3; } /* Empty slot. */
            else music[c0+3]=5; /* Replace FE with an ordinary owner note. */
            music_size=finish_fast_fixture(music,music_size);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,2);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,3);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,4);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,5);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,6);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,7);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128,8);
        }
        const uint32_t rates[]={8000,44100,48000,192000};
        for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant)
            for (unsigned r=0;r<4;++r) for (unsigned ntsc=0;ntsc<2;++ntsc) for (unsigned dc=0;dc<2;++dc)
                for (unsigned note=0;note<=2;++note) for(unsigned refresh=0;refresh<2;++refresh)
                    run_pcm(player,player_size,bytes,bank_size,(Atari8MptVariant)variant,(uint8_t)note,
                        (r+ntsc+dc+note)&3u,rates[r],ntsc!=0,dc!=0,refresh!=0);
    }
    printf("PASS: original MD1 sampler: triggers=%llu DAC_writes=%llu, D8/D15 byte order/end state; no native timing/PCM claim\n",
        (unsigned long long)triggers,(unsigned long long)writes);
    printf("PASS: original MD1 music+sampler: calls=%llu ordered_writes=%llu DAC_writes=%llu; drains/J7 interventions, no full IRQ timing/PCM claim\n",
        (unsigned long long)music_calls,(unsigned long long)music_writes,(unsigned long long)music_dac);
    if (argc==3&&!instrument_only) for (unsigned variant=0;variant<2;++variant) for (unsigned phase=0;phase<114;++phase)
        CHECK(phases[variant][phase]);
    if (argc==3&&!instrument_only) CHECK(fresh_edges[0] && fresh_edges[1]);
    printf("PASS: original MD1 continuous clock: bursts=%llu timed_DAC_writes=%llu; J7 entry through RTS, raw/headless refresh, no music interrupts\n",
        (unsigned long long)timed_calls,(unsigned long long)timed_writes);
    printf("PASS: original MD1 sample PCM: cases=%llu frames=%llu, exact samples and final sound state, raw/headless refresh; no song/analog claim\n",
        (unsigned long long)pcm_cases,(unsigned long long)pcm_frames);
    printf("PASS: original MD1 checkpoint interventions: music_calls=%llu J7_checkpoints=%llu timed_DAC_writes=%llu; supplied callback duration, not arbitrary IRQs\n",
        (unsigned long long)interrupted_calls,(unsigned long long)resumed_boundaries,(unsigned long long)resumed_timed_writes);
    printf("PASS: original MD1 half-byte interventions: checkpoints=%llu resumes=%llu transient_writes_all_checkpoints=%llu; latched X/Y and explicit zero-page reads\n",
        (unsigned long long)half_points,(unsigned long long)half_resumes,(unsigned long long)half_tails);
    printf("PASS: original MD1 post-LDA interventions: checkpoints=%llu resumes=%llu; latched A/X/Y, old byte after retrigger or cancellation\n",
        (unsigned long long)loaded_points,(unsigned long long)loaded_resumes);
    printf("PASS: original MD1 post-ORA interventions: checkpoints=%llu resumes=%llu; prepared DAC byte, exact remaining WSYNC phase\n",
        (unsigned long long)prepared_points,(unsigned long long)prepared_resumes);
    printf("PASS: original MD1 WSYNC interventions: after_patch=%llu/%llu before_DAC=%llu/%llu checkpoints/resumes; pending write and following J7 rephase\n",
        (unsigned long long)sync_points[0],(unsigned long long)sync_resumes[0],
        (unsigned long long)sync_points[1],(unsigned long long)sync_resumes[1]);
    printf("PASS: original MD1 post-lower-STA interventions: checkpoints=%llu resumes=%llu; pending INY/page and final-byte logical EOF\n",
        (unsigned long long)byte_points,(unsigned long long)byte_resumes);
    printf("PASS: original MD1 instrument clock: %llu SKCTL edges, %llu RANDOM reads; predicted R5-relative timing with native physical-pointer mask\n",
        (unsigned long long)instrument_calls,(unsigned long long)instrument_random_reads);
    printf("PASS: original MD1 control prefix: %llu calls, %llu cycles; predicted PLAY-to-R5/STOP and native owner/live-pointer state\n",(unsigned long long)prefix_calls,(unsigned long long)prefix_cycles);
    printf("PASS: original MD1 native PLAY entry RDY: %llu pending windows, %llu stall cycles; derived from native sampler checkpoints\n",(unsigned long long)play_stalls,(unsigned long long)play_stall_cycles);
    printf("PASS: original MD1 write tail: %llu calls, %llu timed writes; all POKEY edges and RTS predicted before CPU, owner suppression and STOP\n",(unsigned long long)tail_calls,(unsigned long long)tail_writes);
    printf("PASS: original MD1 native PLAY PCM: %llu calls, %llu exact frames; own timed RANDOM/write/RTS, diagnostic hardware seed per call, no whole-song claim\n",(unsigned long long)tail_calls,(unsigned long long)play_pcm_frames);
    if(continuous_cases)printf("PASS: original MD1 continuous INIT/sampler/PLAY PCM: %u configurations, %llu calls, %llu DAC writes, %llu exact frames; cold native INIT, raw/headless refresh, all seven checkpoints, own RANDOM/RDY, no CPU hardware seeds or automatic IRQ claim\n",continuous_cases,(unsigned long long)continuous_calls,(unsigned long long)continuous_writes,(unsigned long long)continuous_frames);
    free(player); return 0;
}
