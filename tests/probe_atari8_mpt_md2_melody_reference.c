/* Optional K6 oracle. Original player/data remain outside the repository. */
#include "../src/decoders/retro/atari8/atari8_mpt_md2_melody.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { CALL,PTR,FRAC,LOW,HIGH,END,VOLUME,PITCH_LOW,PITCH_HIGH,COUNT };
static const char *const names[]={"K6","ADRS1","LSBMSB","SMPL1Z","SMPL2Z","SMPL3Z","VOLSMP","FRSMPL","FRSMPH"};
static unsigned sym[COUNT];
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
static void run(const uint8_t *player,size_t player_size,const uint8_t *music,size_t music_size,
    const uint8_t *bytes,size_t bank_size)
{
    Atari8Mpt module; Atari8MptBank bank; Atari8MptMd2Melody native;
    CHECK(atari8_mpt_parse(music,music_size,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bank_size,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_md2_melody_open(&native,&module,&bank)==ATARI8_MPT_OK);
    Atari8Machine *m=calloc(1,sizeof *m); CHECK(m);
    CHECK(atari8_machine_init(m,false,false,8000,true,NULL,NULL)); m->count_only=true;
    load(m,player,player_size); m->ram[0]=0xbc;
    for (unsigned a=0x4000;a<0xd000;++a) m->ram[a]=(uint8_t)(a*19u+(a>>8));
    for (unsigned i=0;i<bank.count;++i) {
        Atari8MptSpan span=bank.samples[i]; CHECK(span.address>=0x4000 && span.address+span.size<=0xcf00);
        CHECK(atari8_machine_load(m,span.address,span.data,span.size));
    }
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
            CHECK(atari8_machine_call(m,(uint16_t)sym[CALL],1000)==ATARI8_MACHINE_OK);
            uint16_t address=(uint16_t)word(m->ram+sym[PTR]); uint8_t external=m->ram[address];
            Atari8MptMd2MelodyFrame frame;
            CHECK(atari8_mpt_md2_melody_next(&native,volume,&external,&frame)==ATARI8_MPT_OK);
            uint16_t increment=(uint16_t)(m->ram[sym[LOW]+1]|(unsigned)m->ram[sym[HIGH]+1]<<8);
            CHECK(frame.value==m->cpu.a && frame.sample_address==address && native.address==address);
            CHECK(native.fraction==m->ram[sym[FRAC]] && native.step==increment && m->cpu.y==0);
            CHECK(frame.stopped==(old_step && !increment) && frame.level==(m->cpu.a&15u));
            stops+=frame.stopped; external_reads+=frame.external; ++calls;
        }
        ++cases;
    }
    CHECK(stops && external_reads);
    printf("PASS: original MD2 K6: cases=%u calls=%llu stops=%llu external_reads=%llu; bytes/cursors/fraction/increments, no music timing or PCM claim\n",cases,(unsigned long long)calls,(unsigned long long)stops,(unsigned long long)external_reads);
    free(m);
}
int main(int argc,char **argv)
{
    CHECK(argc==3 || argc==5); size_t player_size; uint8_t *player=read_file(argv[1],&player_size); labels(argv[2]);
    if (argc==5) {
        size_t music_size,bank_size; uint8_t *music=read_file(argv[3],&music_size),*bank=read_file(argv[4],&bank_size);
        run(player,player_size,music,music_size,bank,bank_size); free(music); free(bank);
    } else {
        uint8_t music[4096],bank[8224]; size_t music_size=mpt_md1_fixture_music(music);
        for (unsigned count=2;count<=16;count+=14) {
            size_t bank_size=mpt_md1_fixture_bank(bank,count); run(player,player_size,music,music_size,bank,bank_size);
        }
    }
    free(player); return 0;
}
