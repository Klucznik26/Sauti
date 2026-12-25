/* Optional local oracle: externally supplied original MPT player + labels.
 * No player bytes are included. CPU execution uses Sauti's SAP machine.
 * Sampler disabled. MPT/MPD compares native engine PCM with CPU execution;
 * native PLAY timestamps and RANDOM come from its own clock/POKEY. */
#include "../src/decoders/retro/atari8/atari8_mpt_sequence.h"
#include "../src/decoders/retro/atari8/atari8_mpt_play_pcm.h"
#include "../src/decoders/retro/atari8/atari8_mpt_init.h"
#include "../src/decoders/retro/atari8/atari8_mpt_player.h"
#include "../src/decoders/retro/atari8/atari8_cpu_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_control_clock.h"
#include "../src/decoders/retro/atari8/atari8_mpt_instrument_clock.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "maktabasauti/maktabasauti_mpt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static const char *const names[]={"INIT","PLAY","TEMPO","ZEGAR","POZSNG","POZPTR","CZYGRC",
    "NUMPTR","PODDZW","PTRWSK","ILESPC","LICSPC","NUMSMP","ADCDZW","ADCVOL","ADRINL","ADRINH","CZEST","FRQWSK",
    "VOLUME","LICSLP","P3MAX","P3LIC","AUDZER","AKJMPZ","PRZECH","FREQ","NUMDZW","P1LSB","P1LIC","P1POM","P2LIC","BRANCH","TRNLIC","LICZ","BSFRQL","BSFRQH","A8","R5","INIC2","KANSMP"};
enum { INIT,PLAY,TEMPO,TIMER,ORDER,ROW,ACTIVE,PATTERN,TRANSPOSE,CURSOR,SPACING,SKIP,INSTRUMENT,PITCH,VOLUME,INSTR_LO,INSTR_HI,FREQUENCY_LOOKUP,FREQUENCY_BANK,
    ENV_VOLUME,ENV_POSITION,FADE_PERIOD,FADE_COUNTER,ENV_AUDCTL,ACTION_SITE,TEMP_CONTROL,FREQ,NOTE_PITCH,AMOUNT,PHASE,OFFSET,DELAY,MODE,TRANSPOSE_PHASE,CALL_PHASE,BASS_LOW,BASS_HIGH,RANDOM_SITE,CONTROL_END,STOP_ENTRY,SAMPLE_OWNER,SYMBOLS };
typedef struct { int16_t samples[32768][2];size_t count; } PcmTrace;
static void capture_pcm(void *user,const int16_t frame[2])
{
    PcmTrace *t=user;CHECK(t->count<32768);
    t->samples[t->count][0]=frame[0];t->samples[t->count++][1]=frame[1];
}
static unsigned symbols[SYMBOLS];
static uint64_t elapsed(bool refresh,uint64_t entry,uint32_t cpu)
{return refresh?sauti_atari8_cpu_clocks((uint32_t)(entry%114u),cpu):cpu;}
typedef struct {
    Atari8Machine *machine;
    bool seen[4]; uint8_t action[4],parameter[4],random[4];
    Atari8MptWrite writes[16]; uint64_t cycles[16]; unsigned write_count;
    uint64_t control_cycle,random_cycles[4];unsigned control_entries;bool control_stop;
} EffectTrace;
static void observe_effect(void *user,const Atari8Trace *t)
{
    EffectTrace *trace=user;
    if(t->pc==symbols[CONTROL_END]||t->pc==symbols[STOP_ENTRY]){
        trace->control_cycle=t->cycle;trace->control_stop=t->pc==symbols[STOP_ENTRY];++trace->control_entries;
    }
    if (t->pc==symbols[RANDOM_SITE]+3u) {
        CHECK(t->x<4);trace->random_cycles[t->x]=t->cycle;
        /* Immediately after AND RANDOM: its final bus read just completed. */
        CHECK(atari8_core_read(&trace->machine->core,0xd20a,&trace->random[t->x]));
    }
    if (t->pc!=symbols[ACTION_SITE]) return;
    CHECK(t->x<4 && !trace->seen[t->x]);
    trace->seen[t->x]=true;
    trace->action[t->x]=trace->machine->ram[symbols[TEMP_CONTROL]]&7u;
    trace->parameter[t->x]=t->a;
}
static void observe_write(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{
    EffectTrace *trace=user;
    CHECK(trace->write_count<16);
    if (trace->write_count) CHECK(cycle>trace->cycles[trace->write_count-1]);
    trace->cycles[trace->write_count]=cycle;
    trace->writes[trace->write_count++]=(Atari8MptWrite){address,value};
}
/* Whole-struct assignment may leave Core's trailing padding unspecified
 * at -O2. Compare both declared members; retain the complete POKEY images. */
static bool same_core(const Atari8Core *a,const Atari8Core *b)
{ return a->stereo==b->stereo&&!memcmp(a->pokey,b->pokey,sizeof a->pokey); }
static unsigned word(const uint8_t *p) { return p[0]|(unsigned)p[1]<<8; }
static uint8_t *read_file(const char *path,size_t *size)
{
    FILE *f=fopen(path,"rb"); CHECK(f);
    CHECK(!fseek(f,0,SEEK_END)); long length=ftell(f);
    CHECK(length>0 && length<=131072 && !fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)length); CHECK(p);
    CHECK(fread(p,1,(size_t)length,f)==(size_t)length && !fclose(f));
    *size=(size_t)length; return p;
}
static void labels(const char *path)
{
    FILE *f=fopen(path,"r"); CHECK(f); char line[256];
    while (fgets(line,sizeof line,f)) {
        char a[40],b[40],c[40],*address,*name;
        int n=sscanf(line,"%39s %39s %39s",a,b,c);
        if (n==2) { address=a; name=b; }
        else if (n==3) { address=b; name=c; } else continue;
        for (unsigned i=0;i<SYMBOLS;++i) if (!strcmp(name,names[i])) {
            char *end; unsigned long value=strtoul(address,&end,16);
            CHECK(!*end && value>0 && value<65533); symbols[i]=(unsigned)value;
        }
    }
    CHECK(!ferror(f) && !fclose(f));
    for (unsigned i=0;i<SYMBOLS;++i) CHECK(symbols[i]);
}
static void compare(uint64_t call,unsigned ch,const char *field,unsigned actual,unsigned expected)
{
    if (actual!=expected) {
        fprintf(stderr,"call=%llu channel=%u %s native=%u original=%u\n",
            (unsigned long long)call,ch,field,actual,expected); exit(1);
    }
}
static void load_player(Atari8Machine *m,const uint8_t *p,size_t size)
{
    size_t off=0;
    while (off<size) {
        CHECK(size-off>=2);
        if (word(p+off)==65535) { off+=2; continue; }
        CHECK(size-off>=4); unsigned first=word(p+off),last=word(p+off+2); off+=4;
        CHECK(last>=first && last-first+1<=size-off);
        CHECK(atari8_machine_load(m,(uint16_t)first,p+off,last-first+1)); off+=last-first+1;
    }
}
/* CPU resource input comes directly from the CLI, independently of the
 * parsed native view; a wrong native data/address mapping must be detected. */
static Atari8MptInstrumentMemory reference_instruments;
static void load_music(Atari8Machine *m,const Atari8Mpt *module)
{
    if(reference_instruments.data)CHECK(atari8_machine_load(m,reference_instruments.address,
        reference_instruments.data,reference_instruments.size));
    if (!module->padded_tracks) {
        CHECK(atari8_machine_load(m,module->load_address,module->data+6,module->size-6)); return;
    }
    CHECK(atari8_machine_load(m,module->load_address,module->data+6,0x1ca));
    unsigned first=module->end_address+1u;
    for (unsigned ch=0;ch<4;++ch) {
        uint8_t normalized[508]; size_t size=module->track_length[ch],copy=module->tracks[ch].size;
        CHECK(size<=sizeof normalized);
        if (copy>size) copy=size;
        memset(normalized,255,size); memcpy(normalized,module->tracks[ch].data,copy);
        CHECK(atari8_machine_load(m,module->tracks[ch].address,normalized,size));
    }
    for (unsigned i=0;i<32;++i) if (module->instruments[i].data && module->instruments[i].address<first)
        first=module->instruments[i].address;
    for (unsigned i=0;i<64;++i) if (module->patterns[i].data && module->patterns[i].address<first)
        first=module->patterns[i].address;
    if (first<=module->end_address) {
        size_t off=6+first-module->load_address+module->data_bias;
        CHECK(atari8_machine_load(m,(uint16_t)first,module->data+off,module->end_address+1u-first));
    }
}
static void native_init_sound(Atari8Machine *m,Atari8MptPcm *audio,
    unsigned command,unsigned x,unsigned y,uint16_t module)
{
    EffectTrace trace={0};trace.machine=m;
    m->observe_pokey_write=observe_write;m->observer_context=&trace;
    Atari8MptInitFrame plan;
    CHECK((m->sap_host_scheduled?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(audio,command,module,(uint16_t)symbols[INIT],m->master_cycles,&plan)==ATARI8_MPT_OK);
    m->cpu.a=(uint8_t)command;m->cpu.x=(uint8_t)x;m->cpu.y=(uint8_t)y;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    CHECK(!m->sap_host_scheduled||m->refresh_stalls>0);
    CHECK(plan.end_cycle==m->master_cycles&&trace.write_count==9);
    for(unsigned i=0;i<9;++i)CHECK(plan.writes[i].cycle==trace.cycles[i]&&
        plan.writes[i].address==trace.writes[i].address&&!trace.writes[i].value);
    int16_t pcm[512][2];size_t produced;
    CHECK(atari8_mpt_pcm_read(audio,pcm,512,&produced)==ATARI8_MPT_EOF);
    CHECK(same_core(&audio->core,&m->core)&&!memcmp(&audio->pcm,&m->pcm,sizeof audio->pcm));
    m->observe_pokey_write=NULL;m->observer_context=NULL;
}
typedef struct {
    maktabasauti_mpt_resources_t resources;
    maktabasauti_codec_t codec;
    maktabasauti_registry_t *registry;
    maktabasauti_decoder_t *decoder;
    maktabasauti_option_t options[13];
    char text[7][32],bass[2][513];
} PublicMemory;
static void open_public_memory(PublicMemory *p,const Atari8Mpt *module,
    const Atari8MptInstrumentMemory *memory,const Atari8MptBassTable *bass,
    unsigned start,unsigned count,unsigned rate,unsigned lines,bool ntsc,bool finite)
{
    extern const maktabasauti_codec_t maktabasauti_mpt_desc;
    p->resources=(maktabasauti_mpt_resources_t){sizeof p->resources,memory->data,memory->size,memory->address};
    if(memory->data) CHECK(maktabasauti_mpt_codec_init(&p->codec,&p->resources)==MAKTABASAUTI_OK);
    else p->codec=maktabasauti_mpt_desc;
    CHECK(maktabasauti_registry_create(NULL,&p->registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(p->registry,&p->codec)==MAKTABASAUTI_OK);
    CHECK(bass->count==256);
    for(unsigned i=0;i<256;++i){snprintf(p->bass[0]+2*i,3,"%02x",bass->low[i]);snprintf(p->bass[1]+2*i,3,"%02x",bass->high[i]);}
    const maktabasauti_option_t options[]={{"mpt.profile","mpt24"},{"mpt.variant",module->variant==ATARI8_MPT_MPD?"mpd":"mpt"},
        {"mpt.clock",ntsc?"ntsc":"pal"},{"mpt.bass_low",p->bass[0]},{"mpt.bass_high",p->bass[1]},{"mpt.end",finite?"track0":"strict"}};
    memcpy(p->options,options,sizeof options);
    const char *names[]={"mpt.start_position","mpt.call_limit","sample_rate","mpt.fastplay","mpt.play_address","mpt.bass_low_address","mpt.bass_high_address"};
    const unsigned values[]={start,count,rate,lines,symbols[PLAY],symbols[BASS_LOW],symbols[BASS_HIGH]};
    for(unsigned i=0;i<7;++i){snprintf(p->text[i],sizeof p->text[i],"%u",values[i]);p->options[6+i]=(maktabasauti_option_t){names[i],p->text[i]};}
    const char *song=getenv("MPT_PUBLIC_SUBSONG");
    if(song){
        Atari8MptSongs map;
        CHECK(atari8_mpt_songs(module,&map)==ATARI8_MPT_OK);
        char *end;unsigned long index=strtoul(song,&end,10);
        CHECK(*song && !*end && index<map.count && map.positions[index]==start);
        printf("Native subsong %lu/%u start=%u\n",index,map.count,start);
        p->options[6]=(maktabasauti_option_t){"mpt.subsong",song};
    }
    maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
    params.registry=p->registry;params.codec="mpt-experimental";params.options=p->options;params.option_count=13;
    CHECK(maktabasauti_io_from_memory(module->data,module->size,NULL,&params.io)==MAKTABASAUTI_OK);
    CHECK(maktabasauti_decoder_open(&params,&p->decoder)==MAKTABASAUTI_OK);
}
static void read_public_memory(PublicMemory *p,size_t frames,const int16_t *expected)
{
    int16_t pcm[32768];size_t made;CHECK(frames<=32768);
    CHECK(maktabasauti_decoder_read(p->decoder,pcm,frames,MAKTABASAUTI_FORMAT_S16,&made)==MAKTABASAUTI_OK&&made==frames);
    for(size_t i=0;i<made;++i)CHECK(pcm[i]==expected[2*i]);
}
int main(int argc,char **argv)
{
    Atari8MptInstrumentMemory memory={0};uint8_t *instrument_data=NULL;
    if(argc>=4 && !strcmp(argv[argc-3],"--instrument-memory")){
        char *end;unsigned long address=strtoul(argv[argc-2],&end,0);
        CHECK(*argv[argc-2] && !*end && address<=65535u);
        instrument_data=read_file(argv[argc-1],&memory.size);
        memory.data=instrument_data;memory.address=(uint16_t)address;argc-=3;
        reference_instruments=memory;
    }
    bool finite=argc>1 && !strcmp(argv[argc-1],"--track-end");
    if (finite) --argc;
    CHECK(argc==6 || argc==7);
    char *end; unsigned long count=strtoul(argv[5],&end,10); CHECK(!*end && count>0 && count<=100000);
    unsigned start=0;
    if (argc==7) { unsigned long n=strtoul(argv[6],&end,10); CHECK(!*end && n<128); start=(unsigned)n; }
    Atari8MptVariant variant; CHECK(atari8_mpt_variant(argv[3],&variant)==ATARI8_MPT_OK);
    size_t size,player_size; uint8_t *data=read_file(argv[4],&size),*player=read_file(argv[1],&player_size);
    labels(argv[2]);
    Atari8Mpt module; CHECK(atari8_mpt_parse_instruments(data,size,variant,instrument_data?&memory:NULL,&module)==ATARI8_MPT_OK);
    bool refresh=getenv("MPT_ENGINE_PCM_REFRESH")!=NULL;
    bool mode0=getenv("MPT_MODE0_STARTUP")!=NULL;
    bool combined=mode0 || variant==ATARI8_MPT_MPT || variant==ATARI8_MPT_MPD;
    bool automatic=combined&&!mode0&&getenv("MPT_AUTOMATIC_PLAYER")!=NULL;
    unsigned scanlines=variant==ATARI8_MPT_MPD?156u:312u;
    const char *lines_text=getenv("MPT_AUTOMATIC_SCANLINES");
    if(automatic&&lines_text){char *tail;unsigned long value=strtoul(lines_text,&tail,10);
        CHECK(*lines_text&&!*tail&&value>0&&value<=65535);scanlines=(unsigned)value;}
    Atari8MptSequence seq; CHECK(atari8_mpt_sequence_open(&seq,&module,start,count)==ATARI8_MPT_OK);
    if (finite) CHECK(atari8_mpt_sequence_set_end_policy(&seq,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    const char *rate_text=getenv("MPT_ENGINE_PCM_RATE");unsigned rate=8000;
    if(rate_text){char *end_rate;unsigned long value=strtoul(rate_text,&end_rate,10);
        CHECK(*rate_text&&!*end_rate&&value>=8000&&value<=192000);rate=(unsigned)value;}
    bool ntsc=getenv("MPT_ENGINE_PCM_NTSC")!=NULL;
    CHECK(atari8_machine_init(m,ntsc,false,rate,true,NULL,NULL));
    if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
    m->count_only=!combined;
    load_player(m,player,player_size); load_music(m,&module);
    m->cpu.a=0; m->cpu.x=(uint8_t)(module.load_address>>8); m->cpu.y=(uint8_t)module.load_address;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    for (unsigned bank=0;bank<4;++bank) for (unsigned pitch=0;pitch<256;++pitch) {
        unsigned ch=pitch&3u; uint8_t expected;
        CHECK(atari8_mpt_frequency(&module,bank,(uint8_t)pitch,&expected)==ATARI8_MPT_OK);
        m->ram[symbols[FREQUENCY_BANK]+ch]=(uint8_t)(bank*64u);
        m->cpu.a=(uint8_t)pitch; m->cpu.x=(uint8_t)ch;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[FREQUENCY_LOOKUP],1000)==ATARI8_MACHINE_OK);
        compare(0,ch,"frequency-table",expected,m->cpu.a);
    }
    Atari8MptPcm audio={0};
    if(combined){
        /* Frequency-table diagnostics above must not seed playback phase.
         * Start both renderers clean, then predict INIT's sound natively. */
        CHECK(atari8_machine_init(m,ntsc,false,rate,true,NULL,NULL));
        if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
        atari8_pcm_set_band_limited(&m->pcm,true); /* as the player does */
        m->sap_host_scheduled=refresh;
        load_player(m,player,player_size);load_music(m,&module);
        CHECK(atari8_mpt_pcm_open(&audio,rate,ntsc,true,false)==ATARI8_MPT_OK);
        native_init_sound(m,&audio,0,module.load_address>>8,module.load_address&255u,module.load_address);
        native_init_sound(m,&audio,2,start,0,module.load_address);
    }else{
        m->cpu.a=2;m->cpu.x=(uint8_t)start;m->cpu.y=0;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    }
    Atari8MptInstrument instrument;
    CHECK(atari8_mpt_instrument_open(&instrument,&module)==ATARI8_MPT_OK);
    CHECK(symbols[BASS_LOW]+256<=65536 && symbols[BASS_HIGH]+256<=65536);
    Atari8MptBassTable bass={m->ram+symbols[BASS_LOW],m->ram+symbols[BASS_HIGH],256};
    Atari8MptPlayer player_state={0};
    if(automatic){
        Atari8MptPlayerConfig config={0};config.module=&module;config.bass=bass;
        config.rate=rate;config.call_limit=count;config.start_position=start;
        config.init_address=(uint16_t)symbols[INIT];config.play_address=(uint16_t)symbols[PLAY];
        config.bass_low_address=(uint16_t)symbols[BASS_LOW];config.bass_high_address=(uint16_t)symbols[BASS_HIGH];
        config.scanlines=(uint16_t)scanlines;config.ntsc=ntsc;config.dc_block=true;config.refresh=refresh;
        config.end_policy=finite?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;
        CHECK(atari8_mpt_player_open(&player_state,&config)==ATARI8_MPT_OK);
        CHECK(player_state.next_entry==m->master_cycles);
        CHECK(same_core(&player_state.audio.core,&m->core)&&
            !memcmp(&player_state.audio.pcm,&m->pcm,sizeof m->pcm));
    }
    Atari8MptEngine engine;
    if (combined) {
        CHECK(atari8_mpt_engine_open_mode0(&engine,&module,start,count)==ATARI8_MPT_OK);
        if (finite) CHECK(atari8_mpt_sequence_set_end_policy(&engine.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    }
    PublicMemory public_memory={0};int16_t public_tail[17][2],public_first[2];size_t tail_size=0;
    if(getenv("MPT_PUBLIC_INSTRUMENT_MEMORY") || getenv("MPT_PUBLIC_SUBSONG")){
        CHECK(automatic && (instrument_data || getenv("MPT_PUBLIC_SUBSONG")) && refresh);
        open_public_memory(&public_memory,&module,&memory,&bass,start,(unsigned)count,rate,scanlines,ntsc,finite);
    }
    PcmTrace pcm_trace={0};uint64_t pcm_frames=0;
    if(combined){m->sink=capture_pcm;m->sink_context=&pcm_trace;}
    uint64_t ordered_writes=0,engine_calls=0;
    uint64_t first_min=UINT64_MAX,first_max=0,span_min=UINT64_MAX,span_max=0;
    EffectTrace effects={0}; effects.machine=m;
    m->observe_instruction=observe_effect; m->observe_pokey_write=observe_write; m->observer_context=&effects;
    bool grid=automatic||getenv("MPT_ENGINE_PCM_GRID")!=NULL;
    uint64_t deadline=m->master_cycles;
    uint64_t missed=0;
    Atari8MptControlClock play_clock={0},control_clock={0};uint64_t control_cycles=0;
    unsigned rows=0,orders=0;
    for (unsigned i=0;i<count;++i) {
        Atari8MptSequenceFrame frame;Atari8MptControlTime measured={0};
        Atari8MptResult r=combined?atari8_mpt_mode0_control_clock_step(&seq,&control_clock,(uint16_t)symbols[PLAY],&measured)
            :atari8_mpt_sequence_step(&seq,&frame);
        if(combined&&r==ATARI8_MPT_OK)frame=measured.control;
        /* This is an explicit finite-container policy, not a reference CPU
         * stop. Do not execute/compare a call which would cross the boundary. */
        if (r==ATARI8_MPT_EOF && seq.end_reason==ATARI8_MPT_ENDED_TRACK0) {
            if (combined) {
                Atari8MptPlayFrame end_frame;
                Atari8MptPlaySchedule end_schedule={audio.cycle,0,(uint16_t)symbols[PLAY],0,0,refresh};
                CHECK(atari8_mpt_play_pcm_step(&engine,&play_clock,&audio,NULL,&end_schedule,&end_frame)==ATARI8_MPT_EOF);
                CHECK(!memcmp(&engine.sequence,&seq,sizeof seq));
                if(automatic){int16_t tail[1][2];size_t n;
                    CHECK(atari8_mpt_player_read(&player_state,tail,1,&n)==ATARI8_MPT_EOF&&!n);
                    CHECK(!memcmp(&player_state.engine.sequence,&seq,sizeof seq));}
            }
            break;
        }
        if (r!=ATARI8_MPT_OK) {
            fprintf(stderr,"native result=%u after %u calls next=%u row=%u timer=%u\n",
                (unsigned)r,i,seq.next_position,seq.row,seq.timer);
            for (unsigned ch=0;ch<4;++ch) {
                const Atari8MptChannel *v=&seq.channels[ch];
                fprintf(stderr,"ch=%u order=%u pattern=%u cursor=%u span=%zu skip=%u spacing=%u\n",
                    ch,v->order_position,v->pattern,v->offset,module.patterns[v->pattern].size,v->skip,v->spacing);
            }
            exit(1);
        }
        memset(&effects,0,sizeof effects); effects.machine=m;
        uint64_t start_cycle=m->master_cycles;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[PLAY],200000)==ATARI8_MACHINE_OK);
        CHECK(!combined||!refresh||m->refresh_stalls>0);
        if(combined){
            CHECK(effects.control_entries==1&&effects.control_stop==measured.stop_entry);
            uint64_t prefix=elapsed(refresh,start_cycle,measured.cycles);
            if(effects.control_cycle-start_cycle!=prefix)
                fprintf(stderr,"control call=%u native=%u CPU=%llu order=%u row=%u stop=%u\n",i,measured.cycles,
                    (unsigned long long)(effects.control_cycle-start_cycle),frame.pattern_started,frame.row_decoded,frame.stopped);
            CHECK(effects.control_cycle-start_cycle==prefix);
            CHECK(control_clock.sample_owner==m->ram[symbols[SAMPLE_OWNER]]);control_cycles+=prefix;
        }
        if (effects.write_count) {
            CHECK(effects.cycles[0]>start_cycle);
            uint64_t first=effects.cycles[0]-start_cycle;
            uint64_t span=effects.cycles[effects.write_count-1]-effects.cycles[0];
            if (first<first_min) first_min=first;
            if (first>first_max) first_max=first;
            if (span<span_min) span_min=span;
            if (span>span_max) span_max=span;
        }
        uint64_t original_return=m->master_cycles;
        if(combined&&grid&&!(automatic&&frame.stopped)){
            uint64_t interval=(uint64_t)scanlines*114u;
            CHECK(deadline<=UINT64_MAX-interval);deadline+=interval;
            if(automatic)while(deadline<m->master_cycles){CHECK(deadline<=UINT64_MAX-interval);deadline+=interval;++missed;}
            CHECK(m->master_cycles<=deadline);
            CHECK(atari8_machine_idle(m,(uint32_t)(deadline-m->master_cycles))==ATARI8_MACHINE_OK);
        }
        Atari8MptInstrumentFrame registers;
        if (combined) {
            if(!frame.stopped){
                Atari8MptInstrumentTime predicted;
                CHECK(atari8_mpt_mode0_instrument_clock(&engine.instrument,&frame,(uint16_t)symbols[PLAY],&predicted)==ATARI8_MPT_OK);
                compare(i,4,"instrument-first-write",(unsigned)elapsed(refresh,effects.control_cycle,predicted.first_write_cycle),(unsigned)(effects.cycles[0]-effects.control_cycle));
                for(unsigned ch=0;ch<4;++ch)compare(i,ch,"random-cycle",(unsigned)elapsed(refresh,effects.control_cycle,predicted.random_cycle[ch]),
                    effects.random_cycles[ch]?(unsigned)(effects.random_cycles[ch]-effects.control_cycle):0);
            }
            Atari8MptEngineFrame native;
            CHECK(effects.write_count>0);
            Atari8MptPlaySchedule schedule={start_cycle,grid&&!(automatic&&frame.stopped)?deadline:0,
                (uint16_t)symbols[PLAY],(uint16_t)symbols[BASS_LOW],(uint16_t)symbols[BASS_HIGH],refresh};
            Atari8MptPlayFrame played;
            CHECK(atari8_mpt_play_pcm_step(&engine,&play_clock,&audio,&bass,&schedule,&played)==ATARI8_MPT_OK);
            CHECK(played.first_write_cycle==effects.cycles[0]&&played.return_cycle==original_return);
            CHECK(play_clock.sample_owner==control_clock.sample_owner);
            for(unsigned ch=0;ch<4;++ch){
                CHECK(played.random_cycle[ch]==effects.random_cycles[ch]);
                CHECK(played.random[ch]==effects.random[ch]);
            }
            native=played.frame;
            int16_t actual[32768][2];size_t produced=0;
            CHECK(atari8_mpt_pcm_read(&audio,actual,32768,&produced)==ATARI8_MPT_EOF);
            CHECK(produced==pcm_trace.count&&!memcmp(actual,pcm_trace.samples,produced*sizeof actual[0]));
            CHECK(same_core(&audio.core,&m->core)&&!memcmp(&audio.pcm,&m->pcm,sizeof audio.pcm));
            if(automatic){
                int16_t whole[32768][2];size_t n;
                CHECK(produced>0);
                Atari8MptResult result=atari8_mpt_player_read(&player_state,whole,produced,&n);
                CHECK(result==(frame.stopped?ATARI8_MPT_EOF:ATARI8_MPT_OK));
                CHECK(n==produced&&!memcmp(whole,pcm_trace.samples,n*sizeof whole[0]));
                CHECK(player_state.position==pcm_frames+n&&player_state.missed_intervals==missed);
                CHECK(same_core(&player_state.audio.core,&m->core)&&
                    !memcmp(&player_state.audio.pcm,&m->pcm,sizeof m->pcm));
                CHECK(!memcmp(&player_state.engine,&engine,sizeof engine));
                CHECK(player_state.clock.sample_owner==play_clock.sample_owner);
                if(public_memory.decoder){
                    read_public_memory(&public_memory,produced,&pcm_trace.samples[0][0]);
                    if(!pcm_frames)memcpy(public_first,pcm_trace.samples[0],sizeof public_first);
                    tail_size=produced<17u?produced:17u;memcpy(public_tail,pcm_trace.samples+produced-tail_size,tail_size*sizeof public_tail[0]);
                }
                if(i==0||i==4){
                    Atari8MptPlayer replay=player_state;size_t offset=produced/2;
                    CHECK(atari8_mpt_player_seek(&replay,pcm_frames+offset)==ATARI8_MPT_OK);
                    result=atari8_mpt_player_read(&replay,whole,produced-offset,&n);
                    CHECK(result==(frame.stopped?ATARI8_MPT_EOF:ATARI8_MPT_OK));
                    CHECK(n==produced-offset&&!memcmp(whole,pcm_trace.samples+offset,n*sizeof whole[0]));
                    CHECK(same_core(&replay.audio.core,&m->core)&&
                        !memcmp(&replay.audio.pcm,&m->pcm,sizeof m->pcm));
                    if(public_memory.decoder){
                        uint64_t position=999;CHECK(maktabasauti_decoder_seek(public_memory.decoder,pcm_frames+offset,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==pcm_frames+offset);
                        read_public_memory(&public_memory,produced-offset,&pcm_trace.samples[offset][0]);
                    }
                    CHECK(atari8_mpt_player_reset(&replay)==ATARI8_MPT_OK&&!replay.position);
                    if(i==0){
                        result=atari8_mpt_player_read(&replay,whole,produced,&n);
                        CHECK(result==ATARI8_MPT_OK&&n==produced&&
                            !memcmp(whole,pcm_trace.samples,n*sizeof whole[0]));
                        if(public_memory.decoder){CHECK(maktabasauti_decoder_reset(public_memory.decoder)==MAKTABASAUTI_OK);read_public_memory(&public_memory,produced,&pcm_trace.samples[0][0]);}
                    }
                }
            }
            pcm_frames+=produced;pcm_trace.count=0;
            CHECK(!memcmp(&engine.sequence,&seq,sizeof seq));
            CHECK(!memcmp(&native.control,&frame,sizeof frame));
            compare(seq.calls,4,"write-count",native.write_count,effects.write_count);
            uint16_t relative_cycles[10];
            CHECK(atari8_mpt_engine_write_offsets(&native,(uint16_t)symbols[PLAY],(uint16_t)symbols[BASS_LOW],
                (uint16_t)symbols[BASS_HIGH],relative_cycles)==ATARI8_MPT_OK);
            for (unsigned j=0;j<native.write_count;++j) {
                compare(seq.calls,j,"write-address",native.writes[j].address,effects.writes[j].address);
                compare(seq.calls,j,"write-value",native.writes[j].value,effects.writes[j].value);
                CHECK(effects.cycles[j]>=effects.cycles[0]);
                compare(seq.calls,j,"relative-cycle",(unsigned)elapsed(refresh,effects.cycles[0],relative_cycles[j]),(unsigned)(effects.cycles[j]-effects.cycles[0]));
            }
            ordered_writes+=native.write_count; ++engine_calls;
            instrument=engine.instrument; registers=native.registers;
        } else {
            CHECK(atari8_mpt_instrument_tick(&instrument,&frame,effects.random,&bass,&registers)==ATARI8_MPT_OK);
        }
        const Atari8MptEnvelopeFrame *env_frame=registers.envelopes;
        compare(seq.calls,4,"tempo",seq.tempo,m->ram[symbols[TEMPO]]);
        compare(seq.calls,4,"timer",seq.timer,m->ram[symbols[TIMER]]);
        compare(seq.calls,4,"row",seq.row,m->ram[symbols[ROW]]);
        compare(seq.calls,4,"next-order",seq.next_position,m->ram[symbols[ORDER]]/2);
        compare(seq.calls,4,"active",seq.playing,m->ram[symbols[ACTIVE]]!=0);
        for (unsigned ch=0;ch<4;++ch) {
            const Atari8MptChannel *v=&seq.channels[ch];
            const unsigned fields[]={PATTERN,TRANSPOSE,CURSOR,SPACING,SKIP,INSTRUMENT,PITCH,VOLUME};
            const unsigned values[]={v->pattern,v->transpose,v->offset,v->spacing,v->skip,v->instrument,v->pitch,v->attenuation};
            for (unsigned j=0;j<8;++j) compare(seq.calls,ch,names[fields[j]],values[j],m->ram[symbols[fields[j]]+ch]);
            unsigned address=m->ram[symbols[INSTR_LO]+ch]|(unsigned)m->ram[symbols[INSTR_HI]+ch]<<8;
            unsigned expected=v->instrument_selected ? module.instruments[v->instrument].address : 0;
            compare(seq.calls,ch,"instrument-address",expected,address);
            const Atari8MptEnvelope *env=&instrument.envelopes[ch];
            compare(seq.calls,ch,"envelope-volume",env->volume,m->ram[symbols[ENV_VOLUME]+ch]);
            compare(seq.calls,ch,"envelope-cursor",env->offset,m->ram[symbols[ENV_POSITION]+ch]);
            compare(seq.calls,ch,"fade-period",env->fade_period,m->ram[symbols[FADE_PERIOD]+ch]);
            compare(seq.calls,ch,"fade-counter",env->fade_counter,m->ram[symbols[FADE_COUNTER]+ch]);
            compare(seq.calls,ch,"envelope-audctl",env->audctl,m->ram[symbols[ENV_AUDCTL]+ch]);
            compare(seq.calls,ch,"envelope-action",env_frame[ch].action,effects.action[ch]);
            if (effects.seen[ch]) compare(seq.calls,ch,"envelope-parameter",env_frame[ch].parameter,effects.parameter[ch]);
            if (frame.stopped) compare(seq.calls,ch,"stop-AUDC",env_frame[ch].volume,m->core.pokey[0].audc[ch]);
        }
        compare(seq.calls,4,"call-phase",instrument.call_phase,m->ram[symbols[CALL_PHASE]]);
        compare(seq.calls,4,"AUDCTL",registers.audctl,m->core.pokey[0].audctl);
        for (unsigned ch=0;ch<4;++ch) {
            const Atari8MptFrequency *f=&instrument.channels[ch];
            const unsigned fields[]={FREQ,NOTE_PITCH,AMOUNT,PHASE,OFFSET,DELAY,FREQUENCY_BANK,MODE,TRANSPOSE_PHASE};
            const unsigned values[]={f->frequency,f->pitch,f->amount,f->phase,f->offset,f->delay,f->bank,f->mode*4u,f->transpose_phase};
            for (unsigned j=0;j<9;++j) compare(seq.calls,ch,names[fields[j]],values[j],m->ram[symbols[fields[j]]+ch]);
            compare(seq.calls,ch,"AUDF",registers.audf[ch],m->core.pokey[0].audf[ch]);
            compare(seq.calls,ch,"AUDC",registers.audc[ch],m->core.pokey[0].audc[ch]);
        }
        rows+=frame.row_decoded; orders+=frame.pattern_started;
        if (frame.stopped) break;
    }
    /* The finite boundary is recognized on the next step, before the call
     * budget check. At an exact count boundary the loop has not observed it.
     * Inspect a copy without executing another CPU PLAY or inventing samples. */
    if(seq.calls==count && seq.end_reason==ATARI8_MPT_ENDED_NONE){
        Atari8MptSequence terminal=seq;
        Atari8MptSequenceFrame unused;
        Atari8MptResult r=atari8_mpt_sequence_step(&terminal,&unused);
        if(r==ATARI8_MPT_EOF && terminal.end_reason==ATARI8_MPT_ENDED_TRACK0){
            CHECK(terminal.calls==seq.calls);
            seq=terminal;
        }else CHECK(r==ATARI8_MPT_LIMIT);
    }
    if(public_memory.decoder){
        int16_t sample;size_t made=999;uint64_t position=999;
        bool ended=seq.end_reason==ATARI8_MPT_ENDED_STOP||seq.end_reason==ATARI8_MPT_ENDED_TRACK0;
        maktabasauti_stream_info_t length_info={0};length_info.struct_size=sizeof length_info;
        CHECK(maktabasauti_decoder_get_info(public_memory.decoder,&length_info)==MAKTABASAUTI_OK);
        CHECK(length_info.total_frames==(ended?pcm_frames:MAKTABASAUTI_UNKNOWN_LENGTH));
        if(ended)printf("PASS: public finite length frames=%llu\n",(unsigned long long)pcm_frames);
        CHECK(maktabasauti_decoder_read(public_memory.decoder,&sample,1,MAKTABASAUTI_FORMAT_S16,&made)==(ended?MAKTABASAUTI_EOF:MAKTABASAUTI_E_UNSUPPORTED_FEATURE)&&!made);
        CHECK(tail_size&&maktabasauti_decoder_seek(public_memory.decoder,pcm_frames-tail_size,MAKTABASAUTI_SEEK_EXACT,&position)==MAKTABASAUTI_OK&&position==pcm_frames-tail_size);
        read_public_memory(&public_memory,tail_size,&public_tail[0][0]);
        CHECK(maktabasauti_decoder_reset(public_memory.decoder)==MAKTABASAUTI_OK);
        CHECK(maktabasauti_decoder_read(public_memory.decoder,&sample,1,MAKTABASAUTI_FORMAT_S16,&made)==MAKTABASAUTI_OK&&made==1&&sample==public_first[0]);
        maktabasauti_decoder_close(public_memory.decoder);maktabasauti_registry_destroy(public_memory.registry);
        if(getenv("MPT_PUBLIC_SUBSONG"))printf("PASS: public subsong PCM frames=%llu\n",(unsigned long long)pcm_frames);
        else printf("PASS: public MPT instrument-memory oracle: %llu frames; original CPU PCM, registry, early/late seek, reset, natural EOF or sticky LIMIT recovery\n",(unsigned long long)pcm_frames);
    }
    printf("PASS: original MPT control state, calls=%llu rows=%u orders=%u stopped=%u boundary=%u sampler=disabled padded=%u lookups=1024 envelope_frames=%llu\n",
        (unsigned long long)seq.calls,rows,orders,(unsigned)(seq.end_reason==ATARI8_MPT_ENDED_STOP),
        (unsigned)(seq.end_reason==ATARI8_MPT_ENDED_TRACK0),(unsigned)module.padded_tracks,(unsigned long long)seq.calls*4u);
    printf("Ordered write comparison: engine_calls=%llu ordered_writes=%llu\n",
        (unsigned long long)engine_calls,(unsigned long long)ordered_writes);
    if (first_min!=UINT64_MAX)
        printf("Reference PLAY timing: first=%llu..%llu cycles, write span=%llu..%llu cycles (host call excludes JSR)\n",
            (unsigned long long)first_min,(unsigned long long)first_max,
            (unsigned long long)span_min,(unsigned long long)span_max);
    if (seq.end_reason==ATARI8_MPT_ENDED_TRACK0)
        puts("Finite track boundary: original code beyond the boundary was not executed; no driver-stop claim.");
    if(automatic)printf("PASS: native whole-song MPT/MPD oracle: %llu frames, %u-line grid, %llu skipped entries, original CPU writes/PCM/state, seek/reset\n",
        (unsigned long long)pcm_frames,scanlines,(unsigned long long)missed);
    if(combined&&refresh)puts("PASS: native MPT/MPD refresh clock: INIT/PLAY/STOP, writes, own RANDOM and return on refreshed machine");
    if(combined)puts("PASS: native MPT/MPD PLAY PCM: predicted writes/RTS, own timed RANDOM, no observed timing inputs");
    if(combined)puts("PASS: native MPT/MPD instrument clock: first SKCTL and RANDOM read times");
    if(combined)printf("PASS: native MPT/MPD control prefix: %llu calls / %llu cycles, R5/STOP and retained sample-owner branch\n",
        (unsigned long long)engine_calls,(unsigned long long)control_cycles);
    if(combined)puts("PASS: native MPT/MPD INIT sound: clean start, predicted writes/cycles, no CPU hardware-state import");
    if(combined)printf("PASS: original MPT/MPD engine PCM: %llu frames at %u Hz %s, exact final core/integrator; first-write time supplied by CPU observer\n",
        (unsigned long long)pcm_frames,rate,ntsc?"NTSC":"PAL");
    if(mode0)printf("PASS: explicit pre-sampler mode-0 %s: %llu calls, %llu exact PCM frames; no sampler INIT or dispatcher claim\n",
        argv[3],(unsigned long long)engine_calls,(unsigned long long)pcm_frames);
    free(instrument_data); free(m); free(player); free(data); return 0;
}
