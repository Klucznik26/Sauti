/* Optional original MPT 2.4 instruction oracle. External code stays outside
 * the product. Explicit K2 entry and pause/trigger interventions, not a
 * whole-song IRQ dispatcher. Native sampler never imports CPU timestamps. */
#include "../src/decoders/retro/atari8/atari8_mpt_md2_exec.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "../src/decoders/retro/atari8/atari8_mpt_pcm.h"
#include "mpt_md1_fixture.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum {K2,K6,PTR,FRAC,DRUM,PAGES,STEP1,STEP2,END,UPPER,LOWER,MODE,VOLUME,SYMS};
static const char *names[]={"K2","K6","ADRS1","LSBMSB","ADRS2","LENSMP","SMPL1Z","SMPL2Z","SMPL3Z","DRUM1Z","DRUM2Z","TYPSMP","VOLSMP"};
static unsigned sym[SYMS];static uint8_t image[65536];
static unsigned word(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static void load(const char *binary,const char *labels)
{
    FILE *f=fopen(labels,"r");CHECK(f);char line[256];
    while(fgets(line,sizeof line,f)){char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);
        for(unsigned i=0;i<SYMS;++i){
            if(n==2&&!strcmp(b,names[i]))sym[i]=(unsigned)strtoul(a,NULL,16);
            if(n==3&&!strcmp(c,names[i]))sym[i]=(unsigned)strtoul(b,NULL,16);}}
    CHECK(!ferror(f)&&!fclose(f));for(unsigned i=0;i<SYMS;++i)CHECK(sym[i]&&sym[i]<65533u);
    f=fopen(binary,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long size=ftell(f);CHECK(size>0&&size<=131072&&!fseek(f,0,SEEK_SET));
    uint8_t *p=malloc((size_t)size);CHECK(p&&fread(p,1,(size_t)size,f)==(size_t)size&&!fclose(f));
    for(size_t off=0;off<(size_t)size;){CHECK((size_t)size-off>=2);unsigned first=word(p+off);off+=2;if(first==65535)continue;
        CHECK((size_t)size-off>=2);unsigned last=word(p+off);off+=2;CHECK(last>=first&&last-first+1u<=(size_t)size-off);
        memcpy(image+first,p+off,last-first+1u);off+=last-first+1u;}free(p);
}
typedef struct {unsigned count;uint16_t address;uint8_t value;uint64_t cycle;int16_t pcm[4096][2];size_t frames;} Trace;
static uint64_t pcm_frames;
static void write_trace(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{Trace *t=context;++t->count;t->cycle=cycle;t->address=address;t->value=value;}
static void capture_pcm(void *context,const int16_t pcm[2])
{Trace *t=context;CHECK(t->frames<4096);memcpy(t->pcm[t->frames++],pcm,sizeof t->pcm[0]);}
static void audio_window(Atari8MptPcm *audio,Atari8Machine *m,Trace *t,const Atari8MptMd2ExecFrame *frame)
{
    Atari8MptPcmEvent event={frame?frame->end_cycle:0,frame?frame->address:0,frame?frame->value:0};
    CHECK(atari8_mpt_pcm_queue(audio,&event,frame&&frame->has_write?1u:0u,m->master_cycles)==ATARI8_MPT_OK);
    int16_t pcm[4096][2];size_t count=0,n;Atari8MptResult result;
    do{CHECK(count<4096);result=atari8_mpt_pcm_read(audio,pcm+count,4096-count,&n);count+=n;}while(result==ATARI8_MPT_OK);
    CHECK(result==ATARI8_MPT_EOF&&count==t->frames&&!memcmp(pcm,t->pcm,count*sizeof pcm[0]));
    /* Atari8Core has tail padding after stereo; compare actual state,
     * not indeterminate padding copied from a stack-local initializer. */
    CHECK(audio->cycle==m->master_cycles&&audio->core.stereo==m->core.stereo);
    CHECK(!memcmp(audio->core.pokey,m->core.pokey,sizeof m->core.pokey));
    const Atari8Pcm *a=&audio->pcm,*b=&m->pcm;
    CHECK(a->clock_hz==b->clock_hz&&a->rate==b->rate&&a->phase==b->phase&&
        a->clock_units==b->clock_units&&a->cycle_units==b->cycle_units&&
        a->channels==b->channels&&a->dc_block==b->dc_block&&a->alpha==b->alpha);
    for(unsigned ch=0;ch<2;++ch)CHECK(a->area[ch]==b->area[ch]&&
        a->previous[ch]==b->previous[ch]&&a->dc_state[ch]==b->dc_state[ch]);
    pcm_frames+=count;t->frames=0;
}
static bool read_guest(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{
    Atari8Machine *m=context;(void)cycle;
    if(address==0xd207)return atari8_core_read(&m->core,address,value);
    *value=m->ram[address];return true;
}
static void setup_memory(Atari8Machine *m,const Atari8MptMd2Exec *s,const uint8_t volume[16])
{
    const Atari8MptMd2Melody *a=&s->sampler.melody;const Atari8MptMd2Drum *d=&s->sampler.drum;
    m->ram[sym[PTR]]=(uint8_t)a->address;m->ram[sym[PTR]+1]=(uint8_t)(a->address>>8);
    m->ram[sym[FRAC]]=a->fraction;m->ram[sym[STEP1]+1]=(uint8_t)a->step;
    m->ram[sym[STEP2]+1]=(uint8_t)(a->step>>8);m->ram[sym[END]+1]=a->end_page;
    m->ram[sym[DRUM]]=(uint8_t)d->address;m->ram[sym[DRUM]+1]=(uint8_t)(d->address>>8);
    m->ram[sym[PAGES]]=d->pages;m->ram[sym[UPPER]]=s->upper_write?0x8d:0xad;
    m->ram[sym[LOWER]]=s->lower_write?0x8d:0xad;m->ram[sym[MODE]]=s->mode;
    m->ram[sym[VOLUME]+1]=(uint8_t)s->volume_address;m->ram[sym[VOLUME]+2]=(uint8_t)(s->volume_address>>8);
    memcpy(m->ram+s->volume_address,volume,16);
}
static void compare(const Atari8Machine *m,const Atari8MptMd2Exec *s,unsigned step)
{
    const Atari8MptMd2Melody *a=&s->sampler.melody;const Atari8MptMd2Drum *d=&s->sampler.drum;
    if(m->cpu.pc!=s->pc||m->master_cycles!=s->cycle||m->cpu.a!=s->a||m->cpu.x!=s->x||m->cpu.y!=s->y||
       m->cpu.p!=s->flags||word(m->ram+sym[PTR])!=a->address||m->ram[sym[FRAC]]!=a->fraction||
       m->ram[sym[STEP1]+1]!=(uint8_t)a->step||m->ram[sym[STEP2]+1]!=(uint8_t)(a->step>>8)||
       m->ram[sym[END]+1]!=a->end_page||word(m->ram+sym[DRUM])!=d->address||m->ram[sym[PAGES]]!=d->pages||
       m->ram[sym[UPPER]]!=(s->upper_write?0x8d:0xad)||m->ram[sym[LOWER]]!=(s->lower_write?0x8d:0xad)||m->ram[sym[MODE]]!=s->mode){
        fprintf(stderr,"step %u original pc=%04x cycle=%llu AXYF=%02x/%02x/%02x/%02x, native pc=%04x cycle=%llu AXYF=%02x/%02x/%02x/%02x\n",step,
            m->cpu.pc,(unsigned long long)m->master_cycles,m->cpu.a,m->cpu.x,m->cpu.y,m->cpu.p,
            s->pc,(unsigned long long)s->cycle,s->a,s->x,s->y,s->flags);
        fprintf(stderr,"melody %04x/%04x fraction %02x/%02x drum %04x/%04x pages %02x/%02x patches %02x/%02x vs %02x/%02x\n",
            word(m->ram+sym[PTR]),a->address,m->ram[sym[FRAC]],a->fraction,
            word(m->ram+sym[DRUM]),d->address,m->ram[sym[PAGES]],d->pages,
            m->ram[sym[UPPER]],m->ram[sym[LOWER]],s->upper_write?0x8d:0xad,s->lower_write?0x8d:0xad);exit(1);}
}
int main(int argc,char **argv)
{
    CHECK(argc==3);load(argv[1],argv[2]);CHECK(sym[K6]==sym[K2]+72u);
    uint8_t music[4096],bytes[8224];size_t ms=mpt_md1_fixture_music(music),bs=mpt_md1_fixture_bank(bytes,2);
    Atari8Mpt module;Atari8MptBank bank;
    CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
    CHECK(atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
    unsigned cases=0;uint64_t instructions=0,writes=0,pauses=0;bool seen_pair[72]={0},seen_melody[49]={0};
    bool branch_seen[3][2]={{false}},cross_seen[3]={false};
    const unsigned branch_offset[]={13,21,34},branch_target[]={30,30,40};
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)
    for(unsigned edge=0;edge<2;++edge)for(unsigned phase=0;phase<114;++phase)for(unsigned variant=0;variant<7;++variant){
        Atari8MptMd2Sampler sample;CHECK(atari8_mpt_md2_sampler_open(&sample,&module,&bank)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_melody_trigger(&sample.melody,variant==3?31u:0u,variant==1?449:128)==ATARI8_MPT_OK);
        CHECK(atari8_mpt_md2_drum_trigger(&sample.drum,variant==3?31u:0u)==ATARI8_MPT_OK);
        if(variant==2){sample.melody.address=0x91ff;sample.melody.end_page=0x93;sample.drum.address=(uint16_t)(bank.samples[0].address+bank.samples[0].size-1u);sample.drum.pages=1;}
        if(variant==6u){sample.melody.address=0xffff;sample.melody.end_page=0;sample.melody.step=256;
            sample.drum.address=0xffff;sample.drum.pages=0;sample.drum.enabled=false;}
        Atari8MptMd2PairTiming timing={phase+(edge?((ntsc?262u:312u)-1u)*114u:0u),(uint16_t)sym[K2],(uint16_t)sym[K6],0x30ff,ntsc!=0,(phase&1u)!=0,refresh!=0};
        Atari8MptMd2Exec s;CHECK(atari8_mpt_md2_exec_open(&s,&sample,&timing)==ATARI8_MPT_OK);
        s.flags|=(uint8_t)((phase&1u?4u:0u)|(variant&1u?64u:0u));
        uint8_t volume[16];for(unsigned i=0;i<16;++i)volume[i]=(uint8_t)(0x10|i);
        bool check_pcm=phase==0u||phase==113u;unsigned rate=variant==5u?192000u:(variant&1u)?8000u:48000u;
        Trace trace={0};Atari8MptPcm audio;
        CHECK(atari8_mpt_pcm_open(&audio,rate,ntsc!=0,true,(variant&1u)!=0)==ATARI8_MPT_OK);
        Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,ntsc!=0,false,rate,true,check_pcm?capture_pcm:NULL,&trace));
        if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
        atari8_pcm_set_band_limited(&m->pcm,true);
        memcpy(m->ram,image,sizeof image);m->sap_host_scheduled=refresh!=0;m->nonlinear_mix=(variant&1u)!=0;
        for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
        setup_memory(m,&s,volume);m->cpu.pc=s.pc;m->cpu.a=s.a;m->cpu.x=s.x;m->cpu.y=s.y;m->cpu.p=(uint8_t)(32u|s.flags);
        m->cpu.sp=0xfd;m->ram[0x1ff]=0xff;m->ram[0x1fe]=0xfe;
        CHECK(atari8_machine_idle(m,timing.entry_cycle)==ATARI8_MACHINE_OK);
        if(check_pcm)audio_window(&audio,m,&trace,NULL);
        m->observe_pokey_write=write_trace;m->observer_context=&trace;
        unsigned loops=0;
        for(unsigned step=0;!s.returned;++step){
            CHECK(step<10000);
            if(step&&s.pc==s.pair_address&&!s.in_melody&&++loops==2u){
                s.mode=0;m->ram[sym[MODE]]=0;
            }unsigned offset=(uint16_t)(s.pc-(s.in_melody?s.melody_address:s.pair_address));
            if(s.in_melody){CHECK(offset<49u);seen_melody[offset]=true;}else{CHECK(offset<72u);seen_pair[offset]=true;}
            if(variant==4u||variant==5u){
                uint64_t delay=(step*17u+phase)%23u;
                CHECK(atari8_mpt_md2_exec_pause(&s,s.cycle+delay)==ATARI8_MPT_OK);
                CHECK(atari8_machine_idle(m,delay)==ATARI8_MACHINE_OK);++pauses;
                if(check_pcm)audio_window(&audio,m,&trace,NULL);
                if(variant==5&&step%11u==0){
                    CHECK(atari8_mpt_md2_melody_trigger(&s.sampler.melody,step%22u?1u:0u,384)==ATARI8_MPT_OK);
                    CHECK(atari8_mpt_md2_exec_drum_trigger(&s,step%22u?31u:1u)==ATARI8_MPT_OK);
                    for(unsigned i=0;i<16;++i)volume[i]=(uint8_t)(0x10u|((15u-i+step)&15u));
                    setup_memory(m,&s,volume);
                }
            }
            if(s.in_melody)for(unsigned b=0;b<3;++b)if(offset==branch_offset[b]){
                bool taken=b==0?!(m->cpu.p&1u):b==1?!(m->cpu.p&2u):(m->cpu.p&128u)!=0;
                branch_seen[b][taken]=true;
                if(taken&&((s.pc+2u)>>8)!=((s.melody_address+branch_target[b])>>8))cross_seen[b]=true;
            }
            Atari8MptMd2ExecFrame out;trace.count=0;
            CHECK(atari8_mpt_md2_exec_step(&s,volume,read_guest,m,&out)==ATARI8_MPT_OK);
            CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);compare(m,&s,step);++instructions;
            CHECK(trace.count==(unsigned)out.has_write);
            if(out.has_write){CHECK(trace.cycle==out.end_cycle&&trace.address==out.address&&trace.value==out.value);++writes;}
            if(check_pcm)audio_window(&audio,m,&trace,&out);
        }
        free(m);++cases;
    }
    unsigned pair_pcs=0,melody_pcs=0;for(unsigned i=0;i<72;++i)pair_pcs+=seen_pair[i];for(unsigned i=0;i<49;++i)melody_pcs+=seen_melody[i];
    CHECK(pair_pcs==32u&&melody_pcs==27u);
    for(unsigned b=0;b<3;++b){
        CHECK(branch_seen[b][0]&&branch_seen[b][1]);
        if(((sym[K6]+branch_offset[b]+2u)>>8)!=((sym[K6]+branch_target[b])>>8))CHECK(cross_seen[b]);
    }
    printf("PASS: original MD2 instruction sampler: %u configurations, %llu instructions, %llu DAC writes, %llu pauses, %u pair/%u melody PCs; exact registers/full P/cursors/patches/cycles, PAL/NTSC, raw/refresh, physical guest reads and mid-instruction-sequence triggers\n",cases,(unsigned long long)instructions,(unsigned long long)writes,(unsigned long long)pauses,pair_pcs,melody_pcs);
    printf("PASS: original MD2 instruction PCM: %llu exact frames, 8/48/192 kHz, linear/nonlinear, PAL/exact NTSC, raw/refresh, frame rollover and paused/retargeted execution; shared POKEY, no analog oracle claim\n",(unsigned long long)pcm_frames);
    return 0;
}
