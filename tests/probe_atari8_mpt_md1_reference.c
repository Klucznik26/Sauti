/* Optional original-code oracle for MD1 trigger and sample bytes, not timing. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_player.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { INIT,TRIGGER,STREAM,NOPY,POINTER,END,ACTIVE,WRITE_OFFSET,OWNER,INSTR_LO,INSTR_HI,PLAY,MODE,BASS_LOW,BASS_HIGH,RANDOM_SITE,SYMBOLS };
static const char *const names[]={"INIT","N6","J7","NOPY","ADRS2","LENSMP","CZYSMP","WSKSMP","KANSMP","ADRINL","ADRINH","PLAY","TYPSMP","BSFRQL","BSFRQH","A8"};
static unsigned symbols[SYMBOLS];
static uint64_t writes,triggers,music_calls,music_writes,music_dac;
typedef struct {
    Atari8MptMd1 *native; unsigned last;
    bool collecting,music;
    Atari8Machine *machine;
    Atari8MptWrite writes[16]; unsigned write_count;
    uint8_t random[4];
} Comparison;
static void observe_instruction(void *user,const Atari8Trace *t)
{
    Comparison *comparison=user;
    if (t->pc==symbols[RANDOM_SITE]+3u) {
        CHECK(t->x<4);
        CHECK(atari8_core_read(&comparison->machine->core,0xd20a,&comparison->random[t->x]));
    }
}
static void observe(void *user,uint64_t cycle,uint16_t address,uint8_t value)
{
    Comparison *comparison=user; Atari8MptMd1Frame frame; (void)cycle;
    if (comparison->collecting) {
        CHECK(comparison->write_count<16);
        comparison->writes[comparison->write_count++]=(Atari8MptWrite){address,value}; return;
    }
    CHECK(atari8_mpt_md1_next(comparison->native,&frame)==ATARI8_MPT_OK);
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
    size_t size,Atari8MptVariant variant,unsigned notes)
{
    uint8_t music[4096]; size_t music_size=mpt_md1_fixture_music(music);
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd1 native;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD1,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,size,variant,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md1_open(&native,&module,&bank)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,false,false,48000,true,NULL,NULL)); m->count_only=true;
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
    Comparison comparison={0}; comparison.native=&native; comparison.machine=m; m->observe_pokey_write=observe; m->observer_context=&comparison;
    for (unsigned note=0;note<notes;++note) for (unsigned channel=0;channel<4;++channel) {
        CHECK(atari8_mpt_md1_trigger(&native,(uint8_t)note,channel)==ATARI8_MPT_OK);
        m->ram[symbols[INSTR_LO]+channel]=0x55; m->ram[symbols[INSTR_HI]+channel]=0x66;
        m->cpu.a=(uint8_t)(note-1u); m->cpu.x=(uint8_t)channel;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[TRIGGER],10000)==ATARI8_MACHINE_OK); ++triggers;
        CHECK(m->ram[symbols[OWNER]]==native.channel && m->ram[symbols[WRITE_OFFSET]]==channel*2);
        CHECK(!m->ram[symbols[INSTR_LO]+channel] && !m->ram[symbols[INSTR_HI]+channel]);
        CHECK((m->ram[symbols[ACTIVE]]!=0)==native.active && !m->ram[symbols[POINTER]]);
        unsigned sample=native.sample;
        if (sample>=bank.count) {
            CHECK(!m->ram[symbols[POINTER]+1] && !m->ram[symbols[END]]); continue;
        }
        Atari8MptSpan span=bank.samples[sample];
        CHECK(m->ram[symbols[POINTER]+1]==span.address/256u && m->ram[symbols[END]]==(span.address+span.size)/256u);
        comparison.last=0; uint64_t before=writes; m->cpu.y=0;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[STREAM],span.size*1024u+10000u)==ATARI8_MACHINE_OK);
        CHECK(writes-before==span.size*2u && comparison.last==1 && !native.active && native.position==span.size);
        CHECK(!m->ram[symbols[ACTIVE]] && m->ram[symbols[POINTER]+1]==(span.address+span.size)/256u);
        CHECK(m->ram[symbols[OWNER]]==channel); /* EOF does not release ownership. */
        Atari8MptMd1Frame out,saved; memset(&out,0xa5,sizeof out); saved=out;
        CHECK(atari8_mpt_md1_next(&native,&out)==ATARI8_MPT_EOF && !memcmp(&out,&saved,sizeof out));
    }
    free(m);
}
static void run_music(const uint8_t *player,size_t player_size,const uint8_t *music,size_t music_size,
    const uint8_t *bytes,size_t size,Atari8MptVariant variant,unsigned calls)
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
    CHECK(atari8_machine_load(m,0x3000,header,32));
    m->cpu.a=0; m->cpu.x=(uint8_t)(module.load_address>>8); m->cpu.y=(uint8_t)module.load_address;
    CHECK(atari8_machine_call(m,(uint16_t)symbols[INIT],200000)==ATARI8_MACHINE_OK);
    m->cpu.a=3; m->cpu.x=0x30; m->cpu.y=0;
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
    for (unsigned call=0;call<calls;++call) {
        comparison.collecting=true; comparison.write_count=0; memset(comparison.random,0,4);
        CHECK(atari8_machine_call(m,(uint16_t)symbols[PLAY],200000)==ATARI8_MACHINE_OK);
        Atari8MptMd1PlayerFrame frame;
        CHECK(atari8_mpt_md1_player_step(&native,comparison.random,&bass,&frame)==ATARI8_MPT_OK);
        CHECK(frame.music.write_count==comparison.write_count);
        for (unsigned i=0;i<frame.music.write_count;++i) {
            if (frame.music.writes[i].address!=comparison.writes[i].address || frame.music.writes[i].value!=comparison.writes[i].value) {
                fprintf(stderr,"MD1 PLAY call=%u write=%u native=%04x:%02x original=%04x:%02x\n",call+1,i,
                    frame.music.writes[i].address,frame.music.writes[i].value,comparison.writes[i].address,comparison.writes[i].value);
                exit(1);
            }
        }
        CHECK(native.sampler.channel==m->ram[symbols[OWNER]]);
        CHECK(native.sampler.active==(m->ram[symbols[ACTIVE]]!=0));
        for (unsigned ch=0;ch<4;++ch) {
            unsigned pointer=m->ram[symbols[INSTR_LO]+ch]|(unsigned)m->ram[symbols[INSTR_HI]+ch]<<8;
            unsigned expected=native.instrument_live[ch] ? module.instruments[native.sequence.channels[ch].instrument].address : 0;
            CHECK(pointer==expected);
        }
        ++music_calls; music_writes+=frame.music.write_count;
        /* Drain at a callback boundary: this checks event/control semantics,
         * not interrupt placement or a sample clock. Unit tests cover music
         * steps interleaved with a half-consumed sample and rollback. */
        comparison.collecting=false; comparison.last=0; uint64_t before=music_dac;
        size_t length=native.sampler.active ? bank.samples[native.sampler.sample].size : 0;
        m->cpu.y=0;
        CHECK(atari8_machine_call(m,(uint16_t)symbols[STREAM],length*1024u+10000u)==ATARI8_MACHINE_OK);
        CHECK(music_dac-before==length*2u && comparison.last==(length ? 1u : 0u));
        CHECK(!native.sampler.active && !m->ram[symbols[ACTIVE]]);
        if (frame.music.control.stopped) break;
    }
    free(m);
}
int main(int argc,char **argv)
{
    CHECK(argc==3 || argc==5 || argc==7); size_t player_size; uint8_t *player=read_file(argv[1],&player_size);
    read_labels(argv[2]);
    if (argc==7) {
        CHECK(!strcmp(argv[3],"md1"));
        Atari8MptVariant variant; CHECK(atari8_mpt_variant(argv[5],&variant)==ATARI8_MPT_OK);
        size_t music_size,bank_size; uint8_t *music=read_file(argv[4],&music_size),*bytes=read_file(argv[6],&bank_size);
        run_music(player,player_size,music,music_size,bytes,bank_size,variant,1000);
        free(bytes); free(music);
    } else if (argc==5) {
        Atari8MptVariant variant; CHECK(atari8_mpt_variant(argv[3],&variant)==ATARI8_MPT_OK);
        size_t size; uint8_t *bytes=read_file(argv[4],&size);
        run(player,player_size,bytes,size,variant,16); free(bytes);
    } else {
        uint8_t bytes[8224];
        for (unsigned count=2;count<=16;count+=14) for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
            size_t size=mpt_md1_fixture_bank(bytes,count);
            run(player,player_size,bytes,size,(Atari8MptVariant)variant,64);
        }
        uint8_t music[4096]; size_t bank_size=mpt_md1_fixture_bank(bytes,2);
        for (unsigned random=0;random<2;++random) for (unsigned variant=ATARI8_MPT_D8;variant<=ATARI8_MPT_D15;++variant) {
            size_t music_size=mpt_md1_control_music(music,random!=0);
            run_music(player,player_size,music,music_size,bytes,bank_size,(Atari8MptVariant)variant,128);
        }
    }
    printf("PASS: original MD1 sampler: triggers=%llu DAC_writes=%llu, D8/D15 byte order/end state; no native timing/PCM claim\n",
        (unsigned long long)triggers,(unsigned long long)writes);
    printf("PASS: original MD1 music+sampler: calls=%llu ordered_writes=%llu DAC_writes=%llu; boundary-drained, no native timing/PCM claim\n",
        (unsigned long long)music_calls,(unsigned long long)music_writes,(unsigned long long)music_dac);
    free(player); return 0;
}
