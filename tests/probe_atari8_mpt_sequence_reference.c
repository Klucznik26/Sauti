/* Optional local oracle: externally supplied original MPT player + labels.
 * No player bytes are included. CPU execution uses Sauti's SAP machine.
 * Sampler disabled: this compares music control only, not sound or DAC. */
#include "../src/decoders/retro/atari8/atari8_mpt_sequence.h"
#include "../src/decoders/retro/atari8/atari8_mpt_envelope.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static const char *const names[]={"INIT","PLAY","TEMPO","ZEGAR","POZSNG","POZPTR","CZYGRC",
    "NUMPTR","PODDZW","PTRWSK","ILESPC","LICSPC","NUMSMP","ADCDZW","ADCVOL","ADRINL","ADRINH","CZEST","FRQWSK",
    "VOLUME","LICSLP","P3MAX","P3LIC","AUDZER","AKJMPZ","PRZECH"};
enum { INIT,PLAY,TEMPO,TIMER,ORDER,ROW,ACTIVE,PATTERN,TRANSPOSE,CURSOR,SPACING,SKIP,INSTRUMENT,PITCH,VOLUME,INSTR_LO,INSTR_HI,FREQUENCY_LOOKUP,FREQUENCY_BANK,
    ENV_VOLUME,ENV_POSITION,FADE_PERIOD,FADE_COUNTER,ENV_AUDCTL,ACTION_SITE,TEMP_CONTROL,SYMBOLS };
static unsigned symbols[SYMBOLS];
typedef struct {
    Atari8Machine *machine;
    bool seen[4]; uint8_t action[4],parameter[4];
} EffectTrace;
static void observe_effect(void *user,const Atari8Trace *t)
{
    if (t->pc!=symbols[ACTION_SITE]) return;
    EffectTrace *trace=user;
    CHECK(t->x<4 && !trace->seen[t->x]);
    trace->seen[t->x]=true;
    trace->action[t->x]=trace->machine->ram[symbols[TEMP_CONTROL]]&7u;
    trace->parameter[t->x]=t->a;
}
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
static void load_music(Atari8Machine *m,const Atari8Mpt *module)
{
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
int main(int argc,char **argv)
{
    bool finite=argc>1 && !strcmp(argv[argc-1],"--track-end");
    if (finite) --argc;
    CHECK(argc==6 || argc==7);
    char *end; unsigned long count=strtoul(argv[5],&end,10); CHECK(!*end && count>0 && count<=100000);
    unsigned start=0;
    if (argc==7) { unsigned long n=strtoul(argv[6],&end,10); CHECK(!*end && n<128); start=(unsigned)n; }
    Atari8MptVariant variant; CHECK(atari8_mpt_variant(argv[3],&variant)==ATARI8_MPT_OK);
    size_t size,player_size; uint8_t *data=read_file(argv[4],&size),*player=read_file(argv[1],&player_size);
    labels(argv[2]);
    Atari8Mpt module; CHECK(atari8_mpt_parse(data,size,variant,&module)==ATARI8_MPT_OK);
    Atari8MptSequence seq; CHECK(atari8_mpt_sequence_open(&seq,&module,start,count)==ATARI8_MPT_OK);
    if (finite) CHECK(atari8_mpt_sequence_set_end_policy(&seq,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,false,false,48000,true,NULL,NULL)); m->count_only=true;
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
    m->cpu.a=2; m->cpu.x=(uint8_t)start; m->cpu.y=0;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    Atari8MptEnvelope envelopes[4];
    for (unsigned ch=0;ch<4;++ch) CHECK(atari8_mpt_envelope_open(&envelopes[ch],&module)==ATARI8_MPT_OK);
    EffectTrace effects={0}; effects.machine=m;
    m->observe_instruction=observe_effect; m->observer_context=&effects;
    unsigned rows=0,orders=0;
    for (unsigned i=0;i<count;++i) {
        Atari8MptSequenceFrame frame; Atari8MptResult r=atari8_mpt_sequence_step(&seq,&frame);
        /* This is an explicit finite-container policy, not a reference CPU
         * stop. Do not execute/compare a call which would cross the boundary. */
        if (r==ATARI8_MPT_EOF && seq.end_reason==ATARI8_MPT_ENDED_TRACK0) break;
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
        Atari8MptEnvelopeFrame env_frame[4];
        for (unsigned ch=0;ch<4;++ch)
            CHECK(atari8_mpt_envelope_tick(&envelopes[ch],&frame.channels[ch],frame.flags[ch],frame.stopped,&env_frame[ch])==ATARI8_MPT_OK);
        memset(&effects,0,sizeof effects); effects.machine=m;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[PLAY],200000)==ATARI8_MACHINE_OK);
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
            const Atari8MptEnvelope *env=&envelopes[ch];
            compare(seq.calls,ch,"envelope-volume",env->volume,m->ram[symbols[ENV_VOLUME]+ch]);
            compare(seq.calls,ch,"envelope-cursor",env->offset,m->ram[symbols[ENV_POSITION]+ch]);
            compare(seq.calls,ch,"fade-period",env->fade_period,m->ram[symbols[FADE_PERIOD]+ch]);
            compare(seq.calls,ch,"fade-counter",env->fade_counter,m->ram[symbols[FADE_COUNTER]+ch]);
            compare(seq.calls,ch,"envelope-audctl",env->audctl,m->ram[symbols[ENV_AUDCTL]+ch]);
            compare(seq.calls,ch,"envelope-action",env_frame[ch].action,effects.action[ch]);
            if (effects.seen[ch]) compare(seq.calls,ch,"envelope-parameter",env_frame[ch].parameter,effects.parameter[ch]);
            if (frame.stopped) compare(seq.calls,ch,"stop-AUDC",env_frame[ch].volume,m->core.pokey[0].audc[ch]);
        }
        rows+=frame.row_decoded; orders+=frame.pattern_started;
        if (frame.stopped) break;
    }
    printf("PASS: original MPT control state, calls=%llu rows=%u orders=%u stopped=%u boundary=%u sampler=disabled padded=%u lookups=1024 envelope_frames=%llu\n",
        (unsigned long long)seq.calls,rows,orders,(unsigned)(seq.end_reason==ATARI8_MPT_ENDED_STOP),
        (unsigned)(seq.end_reason==ATARI8_MPT_ENDED_TRACK0),(unsigned)module.padded_tracks,(unsigned long long)seq.calls*4u);
    if (seq.end_reason==ATARI8_MPT_ENDED_TRACK0)
        puts("Finite track boundary: original code beyond the boundary was not executed; no driver-stop claim.");
    free(m); free(player); free(data); return 0;
}
