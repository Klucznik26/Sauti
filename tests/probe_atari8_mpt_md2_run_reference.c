/* External original MPT 2.4 grid/PCM oracle. --golden executes only the
 * original CPU path; no native scheduler/timestamps/PCM produce its data. */
#include "mpt_md2_run_fixture.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_stream.h"
#include "../src/decoders/retro/atari8/atari8_mpt_load.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_resident.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_stack.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_memory.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_pcm.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include <stdio.h>
#include <stdlib.h>
#include "mpt_md2_order_boundary_oracle.h"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
#ifdef MD2_PUBLIC_ORACLE
#include "mpt_md2_public_oracle.h"
#endif
enum {INIT,PLAY,K2,K6,PTR,FRAC,DRUM,PAGES,STEP1,STEP2,END,UPPER,LOWER,MODE,VOLUME,DAC,LOW,HIGH,BL,BH,SYMS};
static const char *names[]={"INIT","PLAY","K2","K6","ADRS1","LSBMSB","ADRS2","LENSMP","SMPL1Z","SMPL2Z","SMPL3Z","DRUM1Z","DRUM2Z","TYPSMP","VOLSMP","VOLSTB","FRSMPL","FRSMPH","BSFRQL","BSFRQH"};
static bool check_stream;static unsigned stream_pitch_bias;
static const char *song_path,*bank_path;static uint64_t song_limit,song_prefix;
static bool last_song_budget;
static Atari8CpuRead reference_bus;
/* ASAP-style backing RAM for unused I/O. Use the existing reference tick,
 * POKEY and physical VCOUNT; no native state is read by this adapter. */
static uint8_t song_bus(void *context,uint16_t address)
{
 Atari8Machine *m=context;
 if(address<0xd000u||address>=0xd800u||(address&0xff00u)==0xd200u||(address&0xff0fu)==0xd40bu)return reference_bus(context,address);
 (void)reference_bus(context,0);
 switch(address&0xff1fu){case 0xd014:return m->ntsc?15:1;case 0xd01f:return (uint8_t)(15u&~m->console_latch);
 case 0xd40f:case 0xd41f:return (uint8_t)(m->antic_nmist|0x1fu);default:return m->ram[address];}
}
static size_t read_song(const char *path,uint8_t bytes[65536])
{FILE *f=fopen(path,"rb");CHECK(f);size_t n=fread(bytes,1,65536,f);CHECK(!ferror(f)&&!fclose(f)&&n<65536);return n;}
static bool stack_golden;static uint64_t last_stack_hash;
static unsigned sym[SYMS];static uint8_t image[65536];
static unsigned word(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static void load(const char *binary,const char *labels)
{
 FILE *f=fopen(labels,"r");CHECK(f);char line[256];
 while(fgets(line,sizeof line,f)){char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);
  for(unsigned i=0;i<SYMS;++i){if(n==2&&!strcmp(b,names[i]))sym[i]=(unsigned)strtoul(a,NULL,16);if(n==3&&!strcmp(c,names[i]))sym[i]=(unsigned)strtoul(b,NULL,16);}}
 CHECK(!ferror(f)&&!fclose(f));for(unsigned i=0;i<SYMS;++i)CHECK(sym[i]&&sym[i]<65280u);
 f=fopen(binary,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long size=ftell(f);CHECK(size>0&&size<=131072&&!fseek(f,0,SEEK_SET));
 uint8_t *p=malloc((size_t)size);CHECK(p&&fread(p,1,(size_t)size,f)==(size_t)size&&!fclose(f));
 for(size_t off=0;off<(size_t)size;){CHECK((size_t)size-off>=2);unsigned first=word(p+off);off+=2;if(first==65535)continue;
  CHECK((size_t)size-off>=2);unsigned last=word(p+off);off+=2;CHECK(last>=first&&last-first+1u<=(size_t)size-off);memcpy(image+first,p+off,last-first+1u);off+=last-first+1u;}free(p);
}
typedef struct {Md2RunStats stats;Atari8MptPcmEvent events[16];unsigned writes;int16_t pcm[4096][2];size_t frames;Atari8Machine *machine;Atari8MptMd2Resident resident;Atari8MptMd2ZeroPage zero_page;Atari8MptMd2Stack stack;const Atari8MptMd2Exec *sampler;const uint8_t *cold;uint64_t reads,own_reads;Atari8MptMd2Stream *stream;int16_t (*baseline)[2];size_t baseline_capacity;} Trace;
static void capture(void *context,const int16_t pcm[2])
{Trace *t=context;CHECK(t->frames<4096);memcpy(t->pcm[t->frames++],pcm,sizeof t->pcm[0]);if(t->baseline){if(t->stats.frames==t->baseline_capacity){CHECK(t->baseline_capacity<=SIZE_MAX/2u/sizeof *t->baseline);size_t capacity=t->baseline_capacity*2u;void *grown=realloc(t->baseline,capacity*sizeof *t->baseline);CHECK(grown);t->baseline=grown;t->baseline_capacity=capacity;}CHECK(t->stats.frames<t->baseline_capacity);memcpy(t->baseline[t->stats.frames],pcm,sizeof t->baseline[0]);}md2_run_pcm(&t->stats,pcm);}
static void observe(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{Trace *t=context;CHECK(t->writes<16);t->events[t->writes++]=(Atari8MptPcmEvent){cycle,address,value};md2_run_event(&t->stats,cycle,address,value);}
static bool guest(void *context,uint16_t address,uint64_t cycle,uint8_t *value)
{Trace *t=context;(void)cycle;++t->reads;if(atari8_mpt_md2_zero_page_read(&t->zero_page,t->sampler,address,value)||atari8_mpt_md2_stack_read(&t->stack,address,value)||atari8_mpt_md2_resident_read(&t->resident,t->sampler,address,value)){++t->own_reads;return true;}CHECK((address&0xff00u)!=0xd200u&&(address&0xff0fu)!=0xd40bu&&address!=sym[K2]-28u);
 if(!t->cold)return false;
 switch(address&0xff1fu){case 0xd014:*value=t->sampler->ntsc?15:1;break;case 0xd01f:*value=7;break;
 case 0xd40f:case 0xd41f:*value=(uint8_t)(0x1fu|((t->sampler->refresh&&cycle+1u>=248u*114u)?0x40u:0));break;
 default:*value=t->cold[address];CHECK(*value==t->machine->ram[address]);break;}
 ++t->own_reads;return true;}
static void discard(Atari8MptPcm *a)
{int16_t pcm[256][2];size_t n;Atari8MptResult r;do{r=atari8_mpt_pcm_read(a,pcm,256,&n);}while(r==ATARI8_MPT_OK);CHECK(r==ATARI8_MPT_EOF);}
static void window(Atari8MptPcm *a,Atari8Machine *m,Trace *t)
{
 if(t->stream){int16_t pcm[4096][2];size_t n=0;
  if(t->frames){Atari8MptResult r=atari8_mpt_md2_stream_read(t->stream,pcm,t->frames,&n);CHECK((r==ATARI8_MPT_OK||r==ATARI8_MPT_EOF)&&n==t->frames&&!memcmp(pcm,t->pcm,n*sizeof pcm[0]));}
  CHECK(atari8_mpt_md2_stream_tell(t->stream)==t->stats.frames);t->frames=t->writes=0;return;
 }
 int16_t pcm[4096][2];size_t count=0,n;Atari8MptResult r;
 do{CHECK(count<4096);r=atari8_mpt_pcm_read(a,pcm+count,4096-count,&n);count+=n;}while(r==ATARI8_MPT_OK);
 CHECK(r==ATARI8_MPT_EOF&&count==t->frames&&!memcmp(pcm,t->pcm,count*sizeof pcm[0]));
 CHECK(a->cycle==m->master_cycles&&a->core.stereo==m->core.stereo&&!memcmp(a->core.pokey,m->core.pokey,sizeof m->core.pokey));
 const Atari8Pcm *b=&m->pcm,*p=&a->pcm;
 CHECK(p->clock_hz==b->clock_hz&&p->rate==b->rate&&p->phase==b->phase&&p->clock_units==b->clock_units&&p->cycle_units==b->cycle_units&&p->channels==b->channels&&p->dc_block==b->dc_block&&p->alpha==b->alpha);
 for(unsigned i=0;i<2;++i)CHECK(p->area[i]==b->area[i]&&p->previous[i]==b->previous[i]&&p->dc_state[i]==b->dc_state[i]);
 t->frames=t->writes=0;
}
static void reference_state(Md2RunStats *s,const Atari8Machine *m,uint64_t deadline,bool stopped)
{
 const uint64_t words[]={m->master_cycles,m->cpu.pc,m->cpu.a,m->cpu.x,m->cpu.y,m->cpu.p,
  word(m->ram+sym[PTR]),m->ram[sym[FRAC]],m->ram[sym[STEP1]+1]|((unsigned)m->ram[sym[STEP2]+1]<<8),m->ram[sym[END]+1],
  word(m->ram+sym[DRUM]),m->ram[sym[PAGES]],m->ram[sym[UPPER]],m->ram[sym[LOWER]],m->ram[sym[MODE]],word(m->ram+sym[VOLUME]+1),deadline,stopped};
 for(unsigned i=0;i<sizeof words/sizeof words[0];++i)s->state=md2_run_hash(s->state,words[i]);
}
static void fresh_stack(Atari8MptMd2Stack *stack)
{
 CHECK(atari8_mpt_md2_stack_open(stack,NULL,0xfd)==ATARI8_MPT_OK);
 const unsigned commands[]={0,3,2};for(unsigned i=0;i<3;++i)CHECK(atari8_mpt_md2_stack_init_call(stack,commands[i],(uint16_t)sym[INIT],0xffff)==ATARI8_MPT_OK);
 stack->sp=0xff;CHECK(atari8_mpt_md2_stack_enter(stack,0xffff)==ATARI8_MPT_OK);
}
static void compare(const Atari8MptMd2Run *s,const Atari8MptMd2Player *p,const Trace *t,uint64_t deadline,bool stopped)
{
 Md2RunStats a=md2_run_stats(),b=md2_run_stats();md2_run_state(&a,s);reference_state(&b,t->machine,deadline,stopped);
 if(a.state!=b.state){const Atari8Machine *m=t->machine;fprintf(stderr,"STATE calls=%llu pc=%04x/%04x cycle=%llu/%llu AXYF=%02x/%02x/%02x/%02x vs %02x/%02x/%02x/%02x\n",(unsigned long long)p->control.sequence.calls,s->sampler.pc,m->cpu.pc,(unsigned long long)s->sampler.cycle,(unsigned long long)m->master_cycles,s->sampler.a,s->sampler.x,s->sampler.y,s->sampler.flags,m->cpu.a,m->cpu.x,m->cpu.y,m->cpu.p);}
 CHECK(a.state==b.state);
 uint8_t resident[ATARI8_MPT_MD2_RESIDENT_SIZE];memcpy(resident,t->resident.bytes,sizeof resident);
 const unsigned patches[]={0x838,0x861,0x879,0x87f,0x889,0x8a1,0x8a2,0x91b};
 for(unsigned i=0;i<sizeof patches/sizeof patches[0];++i)CHECK(atari8_mpt_md2_resident_read(&t->resident,&s->sampler,(uint16_t)(t->resident.address+patches[i]),&resident[patches[i]]));
 if(memcmp(resident,t->machine->ram+t->resident.address,sizeof resident))for(unsigned i=0;i<sizeof resident;++i)
  if(resident[i]!=t->machine->ram[t->resident.address+i])fprintf(stderr,"RES %04x=%02x original=%02x calls=%llu pc=%04x\n",t->resident.address+i,resident[i],t->machine->ram[t->resident.address+i],(unsigned long long)p->control.sequence.calls,s->sampler.pc);
 CHECK(!memcmp(resident,t->machine->ram+t->resident.address,sizeof resident));
 if(memcmp(t->stack.bytes,t->machine->ram+0x100u,256)||t->stack.sp!=t->machine->cpu.sp){
  for(unsigned i=0;i<256;++i)if(t->stack.bytes[i]!=t->machine->ram[0x100u+i])fprintf(stderr,"STACK %02x=%02x original=%02x calls=%llu pc=%04x\n",i,t->stack.bytes[i],t->machine->ram[0x100u+i],(unsigned long long)p->control.sequence.calls,s->sampler.pc);
 }
 CHECK(t->stack.sp==t->machine->cpu.sp&&!memcmp(t->stack.bytes,t->machine->ram+0x100u,256));
 CHECK(!memcmp(t->zero_page.bytes,t->machine->ram,0xecu));
 for(unsigned address=0xec;address<256;++address){uint8_t value;
  CHECK(atari8_mpt_md2_zero_page_read(&t->zero_page,&s->sampler,(uint16_t)address,&value));
  if(value!=t->machine->ram[address])fprintf(stderr,"ZP %02x=%02x original=%02x calls=%llu pc=%04x\n",address,value,t->machine->ram[address],(unsigned long long)p->control.sequence.calls,s->sampler.pc);
  CHECK(value==t->machine->ram[address]);}
 unsigned row=word(t->machine->ram+sym[VOLUME]+1);
 CHECK(p->control.volume_ready&&row==sym[DAC]+16u*p->control.volume_level&&!memcmp(p->control.volume,t->machine->ram+row,16));
 if(s->sampler.in_melody){unsigned sp=t->machine->cpu.sp;uint16_t ret=(uint16_t)(t->machine->ram[0x100u|((sp+1u)&255u)]|((unsigned)t->machine->ram[0x100u|((sp+2u)&255u)]<<8));CHECK(s->sampler.return_pc==(uint16_t)(ret+1u));}
}
/* Each physical zero-page byte is also fetched as sample data by both
 * indirect loads. FC/FD or FA/FB may name their own live pointer bytes. */
static void zero_page_bus(const Atari8MptMd2Run *base,const Atari8MptMd2Player *player,
 const Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,const Atari8MptBassTable *bass,
 const Atari8MptMd2PlaySchedule *profile,const Atari8Machine *original,const Atari8MptMd2Resident *resident)
{
 Atari8Machine *m=malloc(sizeof *m);CHECK(m);
 for(unsigned kind=0;kind<2;++kind)for(unsigned address=0;address<512;++address){
  /* Test-only snapshot: explicitly rebind the sole self-referencing bus. */
  *m=*original;m->cpu.bus=m;Atari8MptMd2Run s=*base;Atari8MptMd2Player p=*player;Atari8MptPcm a=*audio;
  Trace t={0};t.stats=md2_run_stats();t.machine=m;t.sampler=&s.sampler;t.resident=*resident;fresh_stack(&t.stack);
  CHECK(atari8_mpt_md2_zero_page_open(&t.zero_page,NULL,0x30ff)==ATARI8_MPT_OK);
  unsigned pointer=kind?sym[PTR]:sym[DRUM];
  m->ram[pointer]=(uint8_t)address;m->ram[pointer+1]=(uint8_t)(address>>8);
  if(kind){s.sampler.sampler.melody.address=(uint16_t)address;s.sampler.in_melody=true;
   s.sampler.return_pc=(uint16_t)(sym[K2]+17u);s.sampler.pc=(uint16_t)(sym[K6]+30u);}
  else{s.sampler.sampler.drum.address=(uint16_t)address;s.sampler.pc=(uint16_t)(sym[K2]+3u);}
  s.next_play=s.sampler.cycle+100000u;m->cpu.pc=s.sampler.pc;
  m->sink=capture;m->sink_context=&t;m->observe_pokey_write=observe;m->observer_context=&t;
  Atari8MptMd2RunFrame out;
  CHECK(atari8_mpt_md2_run_next(&s,&p,&a,tables,bass,profile,guest,&t,&out)==ATARI8_MPT_OK&&!out.is_music);
  CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK&&t.reads==1&&t.own_reads==1);
  CHECK(s.sampler.pc==m->cpu.pc&&s.sampler.a==m->cpu.a&&s.sampler.x==m->cpu.x&&s.sampler.y==m->cpu.y&&s.sampler.flags==m->cpu.p);
  CHECK(!out.instruction.has_write&&!t.writes);window(&a,m,&t);
  CHECK(t.stack.sp==m->cpu.sp&&!memcmp(t.stack.bytes,m->ram+0x100,256));
  for(unsigned i=0;i<256;++i){uint8_t value;CHECK(atari8_mpt_md2_zero_page_read(&t.zero_page,&s.sampler,(uint16_t)i,&value)&&value==m->ram[i]);}
 }
 free(m);puts("PASS: original MD2 zero-page/stack sample bus: 1024 indirect loads, every address via drum and melody, live pointer aliases, both pages and PCM; no oracle RAM reads");
}
/* Nonzero stack RAM and every initial SP, including wrap through $0100.
 * Start with one K6 call, then three preserving PLAY calls (including notes). */
static void stack_wrap(const Atari8MptMd2Run *base,const Atari8MptMd2Player *player,
 const Atari8MptPcm *audio,const Atari8MptMd2Tables *tables,const Atari8MptBassTable *bass,
 const Atari8MptMd2PlaySchedule *profile,const Atari8Machine *original,const Atari8MptMd2Resident *resident)
{
 Atari8Machine *m=malloc(sizeof *m);CHECK(m);uint8_t initial[256];
 for(unsigned i=0;i<256;++i)initial[i]=(uint8_t)(i^0x5a);
 const uint8_t wrapper[]={0x08,0x48,0x8a,0x48,0x98,0x48,0x20,(uint8_t)sym[PLAY],(uint8_t)(sym[PLAY]>>8),0x68,0xa8,0x68,0xaa,0x68,0x40};
 for(unsigned sp=0;sp<256;++sp){
  *m=*original;m->cpu.bus=m;memcpy(m->ram+0x100,initial,256);m->cpu.sp=(uint8_t)sp;
  CHECK(atari8_machine_load(m,0x200,wrapper,sizeof wrapper));
  Atari8MptMd2Run s=*base;Atari8MptMd2Player p=*player;Atari8MptPcm a=*audio;
  Trace t={0};t.stats=md2_run_stats();t.machine=m;t.sampler=&s.sampler;t.resident=*resident;
  CHECK(atari8_mpt_md2_zero_page_open(&t.zero_page,NULL,0x30ff)==ATARI8_MPT_OK);
  CHECK(atari8_mpt_md2_stack_open(&t.stack,initial,(uint8_t)sp)==ATARI8_MPT_OK);
  s.sampler.pc=(uint16_t)(sym[K2]+14u);m->cpu.pc=s.sampler.pc;s.next_play=s.sampler.cycle+100000u;
  m->sink=capture;m->sink_context=&t;m->observe_pokey_write=observe;m->observer_context=&t;
  do{Atari8MptMd2Exec entry=s.sampler;Atari8MptMd2RunFrame out;
   CHECK(atari8_mpt_md2_run_next(&s,&p,&a,tables,bass,profile,guest,&t,&out)==ATARI8_MPT_OK&&!out.is_music);
   CHECK(atari8_mpt_md2_stack_step(&t.stack,&entry,&out.instruction)==ATARI8_MPT_OK&&atari8_machine_step(m)==ATARI8_MACHINE_OK);
   compare(&s,&p,&t,s.next_play,false);window(&a,m,&t);
  }while(s.sampler.in_melody);
  CHECK(t.stack.sp==sp);
  for(unsigned call=0;call<3;++call){
   s.next_play=s.sampler.cycle;Atari8MptMd2Exec entry=s.sampler;Atari8MptMd2Player before=p;Atari8MptMd2RunFrame out;
   CHECK(atari8_mpt_md2_run_next(&s,&p,&a,tables,bass,profile,guest,&t,&out)==ATARI8_MPT_OK&&out.is_music);
   CHECK(atari8_mpt_md2_stack_play(&t.stack,&entry,&before,&out.music.frame,(uint16_t)sym[PLAY],0x200)==ATARI8_MPT_OK);
   CHECK(atari8_mpt_md2_zero_page_play(&t.zero_page,&p,&out.music.frame)==ATARI8_MPT_OK);
   CHECK(atari8_mpt_md2_resident_play(&t.resident,&before,&p,&out.music.frame)==ATARI8_MPT_OK);
   uint16_t pc=m->cpu.pc;m->ram[0x100u|m->cpu.sp--]=(uint8_t)(pc>>8);m->ram[0x100u|m->cpu.sp--]=(uint8_t)pc;m->cpu.pc=0x200;
   for(unsigned step=0;;++step){CHECK(step<10000&&atari8_machine_step(m)==ATARI8_MACHINE_OK);if(m->cpu.pc==pc&&m->cpu.sp==sp)break;}
   compare(&s,&p,&t,s.next_play,false);window(&a,m,&t);
  }
 }
 free(m);puts("PASS: original MD2 stack wrap: 256 SP positions, nonzero RAM, K6 JSR/RTS and 768 preserving PLAY calls including nested note setup; full stack/SP/context/PCM");
}
static uint64_t total_frames,total_calls,total_instructions,total_guest,total_own,late;
static unsigned configurations;static bool seen[121],wrapped;
static Md2RunStats run(const Md2RunCase *c,unsigned mode,bool golden)
{
 uint8_t music[65536],bytes[65536],cold_guest[65536],lo[60],hi[60],dac[256],bl[256],bh[256];
 size_t ms=song_path?read_song(song_path,music):md2_run_music(music,mode,c->partial),bs=bank_path?read_song(bank_path,bytes):mpt_md1_fixture_bank(bytes,2);
 uint16_t bank_header=0x30ff;
 if(mode>=2){unsigned setup=mode-2u,off=(music[6]|(unsigned)music[7]<<8)-0x4000u+6u;
  for(unsigned i=0;i<16;++i)music[off+2u*i+1u]=(uint8_t)(setup&7u);
  music[off+32u]=(uint8_t)(((setup>>3)&7u)*16u+3u);music[off+33u]=(setup&64u)?1:0;
  music[off+35u]=(setup&128u)?0x16:0;music[off+40u]=5;
 }
 if(check_stream&&!song_path&&stream_pitch_bias)music[0x1e1]=(uint8_t)stream_pitch_bias;
 Atari8Mpt module;Atari8MptBank bank;Atari8MptMd2Player p;Atari8MptPcm audio;
 CHECK(atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);
 unsigned start=0;
 const char *song=getenv("MD2_ORACLE_SUBSONG");
 if(song){
#ifdef MD2_PUBLIC_ORACLE
  CHECK(song_path && check_stream);
  char *end;unsigned long index=strtoul(song,&end,10);
  Atari8MptSongs songs;
  CHECK(*song && !*end && atari8_mpt_songs(&module,&songs)==ATARI8_MPT_OK && index<songs.count);
  start=songs.positions[index];
  printf("MD2 subsong %lu/%u start=%u\n",index,songs.count,start);
  fflush(stdout);
#else
  CHECK(!song);
#endif
 }
 if(song_path||check_stream){Atari8MptLoadPlan plan;CHECK(atari8_mpt_load_plan(&module,&bank,&plan)==ATARI8_MPT_OK);
  CHECK(atari8_mpt_module_image(&module,plan.module_address,music,sizeof music,&ms)==ATARI8_MPT_OK&&atari8_mpt_parse(music,ms,ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
  CHECK(atari8_mpt_bank_image(&bank,plan.bank_page,bytes,sizeof bytes,&bs)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bytes,bs,ATARI8_MPT_D8,&bank)==ATARI8_MPT_OK);bank_header=plan.bank_address;
 }
 if(song_path){memcpy(lo,image+sym[LOW],60);memcpy(hi,image+sym[HIGH],60);memcpy(dac,image+sym[DAC],256);
 }else md2_run_tables(lo,hi,dac);Atari8MptMd2Tables tables={lo,hi,dac,60,256};
 Trace trace={0};trace.stats=md2_run_stats();Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,c->ntsc!=0,false,c->rate,true,NULL,NULL));trace.machine=m;if(song_path||check_stream){reference_bus=m->cpu.read;m->cpu.read=song_bus;}
 if(c->ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,c->rate,1,true));
 atari8_pcm_set_band_limited(&m->pcm,true);
 m->sap_host_scheduled=c->refresh!=0;m->nonlinear_mix=c->nonlinear!=0;memcpy(m->ram,image,sizeof image);
 memcpy(m->ram+sym[LOW],lo,60);memcpy(m->ram+sym[HIGH],hi,60);memcpy(m->ram+sym[DAC],dac,256);
 memcpy(bl,m->ram+sym[BL],256);memcpy(bh,m->ram+sym[BH],256);Atari8MptBassTable bass={bl,bh,256};
 memcpy(cold_guest,image,sizeof cold_guest);memcpy(cold_guest+module.load_address,music+6,ms-6);
 CHECK(atari8_machine_load(m,module.load_address,music+6,ms-6)&&atari8_machine_load(m,bank_header,bytes,32));
 if(song_path||check_stream){CHECK(atari8_machine_load(m,bank_header,bytes,bs));memcpy(cold_guest+bank_header,bytes,bs);trace.cold=cold_guest;}
 for(unsigned i=0;i<bank.count;++i)CHECK(atari8_machine_load(m,bank.samples[i].address,bank.samples[i].data,bank.samples[i].size));
 if(!golden){CHECK(atari8_mpt_md2_player_open(&p,&module,&bank,start,song_path?song_limit:128)==ATARI8_MPT_OK);
 if(song_path)CHECK(atari8_mpt_sequence_set_end_policy(&p.control.sequence,ATARI8_MPT_END_TRACK0)==ATARI8_MPT_OK);
 uint8_t cold[ATARI8_MPT_MD2_RESIDENT_SIZE];unsigned org=sym[PLAY]-3u;memcpy(cold,image+org,sizeof cold);
 memcpy(cold+sym[LOW]-org,lo,60);memcpy(cold+sym[HIGH]-org,hi,60);memcpy(cold+sym[DAC]-org,dac,256);
 CHECK(atari8_mpt_md2_resident_open(&trace.resident,cold,sizeof cold,(uint16_t)sym[PLAY],&p)==ATARI8_MPT_OK);
 if(check_stream){Atari8MptMd2StreamConfig config={0};config.resident=cold;config.resident_size=sizeof cold;
  config.start_position=start;config.call_limit=song_path?song_limit:128;config.first_play_delay=c->delay;config.rate=c->rate;config.scanlines=c->lines;
  config.play_address=(uint16_t)sym[PLAY];config.wrapper_address=0x200;config.end_policy=song_path?ATARI8_MPT_END_TRACK0:ATARI8_MPT_END_STRICT;
  config.ntsc=c->ntsc!=0;config.dc_block=true;config.nonlinear=c->nonlinear!=0;config.refresh=c->refresh!=0;
  CHECK(!c->phase&&!c->partial&&atari8_mpt_md2_stream_open(&trace.stream,&module,&bank,&config,NULL)==ATARI8_MPT_OK);
  if(!song_path || song){trace.baseline_capacity=65536u;trace.baseline=malloc(trace.baseline_capacity*sizeof *trace.baseline);CHECK(trace.baseline);}
 }CHECK(atari8_mpt_pcm_open(&audio,c->rate,c->ntsc!=0,true,c->nonlinear!=0)==ATARI8_MPT_OK);CHECK(atari8_mpt_pcm_queue(&audio,NULL,0,c->phase)==ATARI8_MPT_OK);discard(&audio);}
 CHECK(atari8_machine_idle(m,c->phase)==ATARI8_MACHINE_OK);
 const unsigned commands[]={0,3,2};
 for(unsigned i=0;i<3;++i){unsigned cmd=commands[i];
  if(!golden){if(cmd==3){Atari8MptSamplerInitFrame out;CHECK(atari8_mpt_sampler_init_queue(&audio,3,(uint8_t)(bank_header>>8),(uint16_t)sym[INIT],audio.cycle,c->refresh!=0,&out)==ATARI8_MPT_OK);}else{Atari8MptInitFrame out;CHECK((c->refresh?atari8_mpt_init_queue_refresh:atari8_mpt_init_queue)(&audio,cmd,module.load_address,(uint16_t)sym[INIT],audio.cycle,&out)==ATARI8_MPT_OK);}}
  m->cpu.a=(uint8_t)cmd;m->cpu.x=cmd==3?(uint8_t)(bank_header>>8):cmd==0?(uint8_t)(module.load_address>>8):(uint8_t)start;m->cpu.y=cmd==3?(uint8_t)bank_header:(uint8_t)module.load_address;
  CHECK(atari8_machine_call(m,(uint16_t)sym[INIT],200000)==ATARI8_MACHINE_OK);
  if(!golden){discard(&audio);CHECK(audio.cycle==m->master_cycles);}
 }
 if(!golden){Atari8MptMd2PcmProfile profile={(uint16_t)sym[INIT],(uint16_t)sym[DAC],c->refresh!=0};Atari8MptSamplerInitFrame out;CHECK(atari8_mpt_md2_pcm_init(&p,&audio,&tables,&profile,audio.cycle,&out)==ATARI8_MPT_OK);}
 m->cpu.a=6;m->cpu.x=m->cpu.y=0;m->cpu.p=(uint8_t)(0x24u|(m->cpu.p&0x40u));m->cpu.pc=(uint16_t)sym[INIT];m->cpu.sp=0xfd;m->ram[0x1ff]=0xff;m->ram[0x1fe]=0xfe;
 for(unsigned step=0;m->cpu.pc!=sym[K2];++step)CHECK(step<100&&atari8_machine_step(m)==ATARI8_MACHINE_OK);
 Atari8MptMd2Run native;Atari8MptMd2PlaySchedule profile={{0,0,(uint16_t)sym[PLAY],(uint16_t)sym[BL],(uint16_t)sym[BH],c->refresh!=0},{&bank,bank_header,(uint16_t)sym[LOW],(uint16_t)sym[HIGH]}};
 if(!golden){discard(&audio);CHECK(audio.cycle==m->master_cycles);if(!check_stream)CHECK(atari8_core_write(&audio.core,0xd20b,0));
  Atari8MptMd2PairTiming t={audio.cycle,(uint16_t)sym[K2],(uint16_t)sym[K6],(uint16_t)sym[DAC],c->ntsc!=0,true,c->refresh!=0};Atari8MptMd2Exec e;
  CHECK(atari8_mpt_md2_exec_open(&e,&p.control.sampler,&t)==ATARI8_MPT_OK);e.a=0xad;e.flags=(uint8_t)(0x26u|atari8_mpt_init_overflow(module.load_address));
  CHECK(e.a==m->cpu.a&&e.x==m->cpu.x&&e.y==m->cpu.y&&e.flags==m->cpu.p);
  CHECK(atari8_mpt_md2_run_open(&native,&e,(uint16_t)sym[DAC],e.cycle+c->delay,c->lines)==ATARI8_MPT_OK);
 }
 if(!golden){CHECK(atari8_mpt_md2_zero_page_open(&trace.zero_page,NULL,bank_header)==ATARI8_MPT_OK);trace.sampler=&native.sampler;fresh_stack(&trace.stack);}
 if(!check_stream)CHECK(atari8_core_write(&m->core,0xd20b,0));
 if(c->partial){
  m->ram[sym[DRUM]]=0xff;m->ram[sym[DRUM]+1]=0x90;m->ram[sym[PAGES]]=1;m->ram[sym[UPPER]]=m->ram[sym[LOWER]]=0x8d;
  if(c->partial==2){m->ram[sym[PTR]]=0;m->ram[sym[PTR]+1]=0x91;m->ram[sym[FRAC]]=0;m->ram[sym[STEP1]+1]=193;m->ram[sym[STEP2]+1]=0;m->ram[sym[END]+1]=0x93;}
  if(!golden){CHECK(atari8_mpt_md2_exec_drum_trigger(&native.sampler,0)==ATARI8_MPT_OK);native.sampler.sampler.drum.address=0x90ff;native.sampler.sampler.drum.pages=1;
   if(c->partial==2)CHECK(atari8_mpt_md2_melody_trigger(&native.sampler.sampler.melody,1,193)==ATARI8_MPT_OK);
   native.next_play=native.sampler.cycle+100000u;
  }
  unsigned target=c->partial==1?sym[K2]+45u:sym[K6]+43u;
  for(unsigned n=0;m->cpu.pc!=target;++n){CHECK(n<1000);
   if(!golden){Atari8MptMd2Exec entry=native.sampler;Atari8MptMd2RunFrame out;CHECK(atari8_mpt_md2_run_next(&native,&p,&audio,&tables,&bass,&profile,guest,&trace,&out)==ATARI8_MPT_OK&&!out.is_music);CHECK(atari8_mpt_md2_stack_step(&trace.stack,&entry,&out.instruction)==ATARI8_MPT_OK);}
   CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
   if(!golden){discard(&audio);CHECK(audio.cycle==m->master_cycles);}
  }
  if(!golden)CHECK(atari8_mpt_md2_run_open(&native,&native.sampler,(uint16_t)sym[DAC],native.sampler.cycle+c->delay,c->lines)==ATARI8_MPT_OK);
 }
 if(!golden&&!check_stream&&mode==1&&!wrapped){stack_wrap(&native,&p,&audio,&tables,&bass,&profile,m,&trace.resident);wrapped=true;}
 if(!golden&&!check_stream&&c==&md2_run_cases[0])zero_page_bus(&native,&p,&audio,&tables,&bass,&profile,m,&trace.resident);
 m->sink=capture;m->sink_context=&trace;m->observe_pokey_write=observe;m->observer_context=&trace;
 const uint8_t wrapper[]={0x08,0x48,0x8a,0x48,0x98,0x48,0x20,(uint8_t)sym[PLAY],(uint8_t)(sym[PLAY]>>8),0x68,0xa8,0x68,0xaa,0x68,0x40};CHECK(atari8_machine_load(m,0x200,wrapper,sizeof wrapper));memcpy(cold_guest+0x200,wrapper,sizeof wrapper);
 uint64_t stack_hash=UINT64_C(14695981039346656037);
 uint64_t deadline=m->master_cycles+c->delay,period=(uint64_t)c->lines*114u;bool stopped=false,song_eof=false,order_seen=false,song_budget=false;
 /* Each sampler iteration advances at least one master clock. Bound real
  * songs by their admitted PLAY grid, retaining the fixture tail allowance,
  * instead of truncating every long input at 100 million instructions. */
 uint64_t step_limit=song_path?c->delay+(song_limit+1u)*period+100000u:100000u;
 for(uint64_t step=0;m->cpu.pc!=0xffffu;++step){
  CHECK(step<step_limit);bool due=!stopped&&m->master_cycles>=deadline;uint16_t pc=m->cpu.pc;uint8_t sp=m->cpu.sp;Atari8MptMd2RunFrame out;
  if(check_stream&&song_path&&due&&song_prefix&&trace.stats.calls==song_prefix){song_budget=true;break;}
  bool reference_end=song_path&&due&&order_seen&&m->ram[sym[PLAY]+0x914u]>=music[0x1ceu]&&m->ram[sym[PLAY]+0x912u]==1u&&
      (m->ram[sym[PLAY]+0x913u]==(uint8_t)module.track_length[0]||
       md2_reference_jump_cycle(music,ms,m->ram[sym[PLAY]+0x913u]));
  if(check_stream&&reference_end){song_eof=true;break;}
  if(!golden&&!check_stream){Atari8MptMd2Exec entry=native.sampler;Atari8MptMd2Player before=p;Atari8MptResult r=atari8_mpt_md2_run_next(&native,&p,&audio,&tables,&bass,&profile,guest,&trace,&out);if(r!=ATARI8_MPT_OK&&r!=ATARI8_MPT_EOF)fprintf(stderr,"RUN result=%u step=%llu pc=%04x calls=%llu\n",r,(unsigned long long)step,native.sampler.pc,(unsigned long long)p.control.sequence.calls);if(song_path&&r==ATARI8_MPT_EOF){CHECK(reference_end&&due&&!p.control.sequence.playing&&p.control.sequence.end_reason==ATARI8_MPT_ENDED_TRACK0);song_eof=true;compare(&native,&p,&trace,deadline,stopped);break;}CHECK(r==ATARI8_MPT_OK&&out.is_music==due);
   CHECK((out.is_music?atari8_mpt_md2_stack_play(&trace.stack,&entry,&before,&out.music.frame,(uint16_t)sym[PLAY],0x200):atari8_mpt_md2_stack_step(&trace.stack,&entry,&out.instruction))==ATARI8_MPT_OK);if(out.is_music){CHECK(atari8_mpt_md2_zero_page_play(&trace.zero_page,&p,&out.music.frame)==ATARI8_MPT_OK);CHECK(atari8_mpt_md2_resident_play(&trace.resident,&before,&p,&out.music.frame)==ATARI8_MPT_OK);}}
  if(due){late+=m->master_cycles>deadline;unsigned offset=pc>=sym[K6]?(pc-sym[K6])+72u:pc-sym[K2];if(offset<121u)seen[offset]=true;
   m->ram[0x100u|m->cpu.sp]=(uint8_t)(pc>>8);--m->cpu.sp;m->ram[0x100u|m->cpu.sp]=(uint8_t)pc;--m->cpu.sp;m->cpu.pc=0x200;
   uint64_t entry=0,ret=0;
   for(unsigned n=0;;++n){CHECK(n<10000&&atari8_machine_step(m)==ATARI8_MACHINE_OK);if(m->cpu.pc==sym[PLAY]+0x1eu)order_seen=true;if(m->cpu.pc==sym[PLAY]&&!entry)entry=m->master_cycles;if(m->cpu.pc==0x209&&!ret)ret=m->master_cycles;if(m->cpu.pc==pc&&m->cpu.sp==sp)break;}
   CHECK(entry&&ret);if(!golden&&!check_stream)CHECK(out.entry_cycle==entry&&out.music.return_cycle==ret&&out.end_cycle==m->master_cycles);
   ++trace.stats.calls;deadline+=period;stopped=m->ram[sym[MODE]]==0;
  }else{CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);++total_instructions;}
  for(unsigned i=0;i<256;++i)stack_hash=md2_run_hash(stack_hash,m->ram[0x100u+i]);
  stack_hash=md2_run_hash(stack_hash,m->cpu.sp);
  reference_state(&trace.stats,m,deadline,stopped);
  if(check_stream)window(&audio,m,&trace);
  else if(!golden){CHECK(p.control.sequence.calls==trace.stats.calls);compare(&native,&p,&trace,deadline,stopped);
   unsigned count=out.is_music?out.music.frame.write_count:(unsigned)out.instruction.has_write;CHECK(count==trace.writes);
   for(unsigned i=0;i<count;++i){Atari8MptPcmEvent e=out.is_music?out.music.writes[i]:(Atari8MptPcmEvent){out.end_cycle,out.instruction.address,out.instruction.value};CHECK(e.cycle==trace.events[i].cycle&&e.address==trace.events[i].address&&e.value==trace.events[i].value);}
   window(&audio,m,&trace);
  }else trace.frames=trace.writes=0;
 }
 CHECK((song_path?song_eof||stopped||song_budget:stopped)&&trace.stats.calls);trace.stats.end=m->master_cycles;
 last_song_budget=song_budget;
 if(check_stream){Atari8MptResult terminal=song_budget?ATARI8_MPT_LIMIT:ATARI8_MPT_EOF;
  int16_t end[37][2];size_t n;CHECK(atari8_mpt_md2_stream_read(trace.stream,end,1,&n)==terminal&&!n&&atari8_mpt_md2_stream_tell(trace.stream)==trace.stats.frames);
  if(trace.baseline){
   CHECK(atari8_mpt_md2_stream_reset(trace.stream)==ATARI8_MPT_OK&&atari8_mpt_md2_stream_read(trace.stream,end,37,&n)==ATARI8_MPT_OK&&n==37&&!memcmp(end,trace.baseline,n*sizeof end[0]));
   const uint64_t targets[]={0,1,37,trace.stats.frames/2u,trace.stats.frames-1u,trace.stats.frames};
   for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){uint64_t left=trace.stats.frames-targets[i];size_t wanted=left>37u?37u:(size_t)left;
    CHECK(atari8_mpt_md2_stream_seek(trace.stream,targets[i])==ATARI8_MPT_OK&&atari8_mpt_md2_stream_tell(trace.stream)==targets[i]);
    CHECK(atari8_mpt_md2_stream_read(trace.stream,end,37,&n)==(wanted<37u?terminal:ATARI8_MPT_OK)&&n==wanted&&!memcmp(end,trace.baseline+targets[i],n*sizeof end[0]));
   }
   uint64_t target=trace.stats.frames/2u;CHECK(atari8_mpt_md2_stream_seek(trace.stream,target)==ATARI8_MPT_OK);
   CHECK(atari8_mpt_md2_stream_seek(trace.stream,trace.stats.frames+1u)==(song_budget?ATARI8_MPT_LIMIT:ATARI8_MPT_OUT_OF_RANGE)&&atari8_mpt_md2_stream_tell(trace.stream)==target);
   /* Public host makes execution LIMIT sticky; successful seek clears it.
    * The failed attempt above must still preserve the visible position. */
   if(song_budget)CHECK(atari8_mpt_md2_stream_seek(trace.stream,target)==ATARI8_MPT_OK);
   CHECK(atari8_mpt_md2_stream_read(trace.stream,end,37,&n)==ATARI8_MPT_OK&&n==37&&!memcmp(end,trace.baseline+target,n*sizeof end[0]));
   if(song_path)printf("PASS: real MD2 public reset/seek: 6 targets, failed-seek rollback, %llu reference frames\n",(unsigned long long)trace.stats.frames);
   free(trace.baseline);
  }
  atari8_mpt_md2_stream_close(trace.stream);
 }
 else if(!golden){Atari8MptMd2RunFrame out;CHECK(atari8_mpt_md2_run_next(&native,&p,&audio,&tables,&bass,&profile,guest,&trace,&out)==ATARI8_MPT_EOF);}
 last_stack_hash=stack_hash;total_frames+=trace.stats.frames;total_calls+=trace.stats.calls;total_guest+=trace.reads;total_own+=trace.own_reads;++configurations;Md2RunStats result=trace.stats;free(m);return result;
}
int main(int argc,char **argv)
{
 CHECK(argc==3||argc==4||argc==7);load(argv[1],argv[2]);
#ifdef MD2_PUBLIC_ORACLE
 puts("Oracle target: public MD2 registry/decoder API; refreshed nonlinear profile");
#endif
 if(argc==7){CHECK(!strcmp(argv[3],"--song")||!strcmp(argv[3],"--song-stream"));check_stream=!strcmp(argv[3],"--song-stream");song_path=argv[4];bank_path=argv[5];char *end;song_limit=strtoull(argv[6],&end,10);CHECK(!*end&&song_limit&&song_limit<=1000000u);
  const char *prefix=getenv("MD2_ORACLE_CALL_LIMIT");
  if(prefix){CHECK(check_stream&&*prefix>='0'&&*prefix<='9');song_prefix=strtoull(prefix,&end,10);CHECK(!*end&&song_prefix&&song_prefix<=song_limit);song_limit=song_prefix;}
  for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh){
#ifdef MD2_PUBLIC_ORACLE
   if(!refresh)continue;
#endif
   Md2RunCase c={ntsc,refresh,ntsc?262:312,0,48000,1,0,0};uint64_t own=total_own;Md2RunStats stats=run(&c,0,false);
   if(check_stream)printf("PASS: original owning MD2 song %s: ntsc=%u refresh=%u, %llu calls, %llu frames; opaque owning stream, independent CPU boundary, exact PCM/tell\n",last_song_budget?"bounded PLAY prefix":"through STOP/finite EOF",ntsc,refresh,(unsigned long long)stats.calls,(unsigned long long)stats.frames);
   else printf("PASS: original MD2 song through STOP/finite EOF: ntsc=%u refresh=%u, %llu calls, %llu frames, %llu own memory reads; explicit profile/grid, full resident/stack/context/PCM, no oracle RAM\n",ntsc,refresh,(unsigned long long)stats.calls,(unsigned long long)stats.frames,(unsigned long long)(total_own-own));
   fflush(stdout);}
  CHECK(total_guest==total_own);return 0;
 }
 if(argc==4&&!strcmp(argv[3],"--stream")){check_stream=true;
  for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)for(unsigned mode=0;mode<2;++mode)
  for(unsigned rate=0;rate<2;++rate)for(unsigned grid=0;grid<2;++grid){
#ifdef MD2_PUBLIC_ORACLE
   if(!refresh||!mode)continue;
#endif
   Md2RunCase c={ntsc,refresh,grid?312:37,17,rate?192000:8000,mode,0,0};run(&c,mode,false);}
  const unsigned pitches[]={59,97,98,126,157,158,199,217,218,254,255};for(unsigned i=0;i<sizeof pitches/sizeof pitches[0];++i){stream_pitch_bias=pitches[i];Md2RunCase c={0,1,37,74,48000,1,0,0};run(&c,0,false);}
  printf("PASS: original owning MD2 stream: %u configurations, %llu exact frames; chunks per CPU window, reset/seek/failed seek vs original PCM, STOP, physical pitch spill, owned profile/canonical images, no direct native executor in oracle path\n",configurations,(unsigned long long)total_frames);return 0;
 }stack_golden=argc==4&&!strcmp(argv[3],"--stack-golden");bool golden=stack_golden||(argc==4&&!strcmp(argv[3],"--golden"));CHECK(argc==3||golden);
 if(golden){for(unsigned i=0;i<sizeof md2_run_cases/sizeof md2_run_cases[0];++i){Md2RunStats s=run(&md2_run_cases[i],0,true);if(stack_golden){printf("UINT64_C(0x%016llx),\n",(unsigned long long)last_stack_hash);continue;}printf("{UINT64_C(0x%016llx),UINT64_C(0x%016llx),UINT64_C(0x%016llx),%llu,%llu,%llu,%llu},\n",(unsigned long long)s.pcm,(unsigned long long)s.event,(unsigned long long)s.state,(unsigned long long)s.frames,(unsigned long long)s.writes,(unsigned long long)s.calls,(unsigned long long)s.end);}return 0;}
 for(unsigned i=0;i<sizeof md2_run_cases/sizeof md2_run_cases[0];++i)run(&md2_run_cases[i],0,false);
 const unsigned lines[]={1,37,156,312};
 for(unsigned mode=0;mode<2;++mode)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh)for(unsigned grid=0;grid<4;++grid)for(unsigned phase=0;phase<5;++phase){Md2RunCase c={ntsc,refresh,lines[grid],phase*37u,48000,mode,phase*23u,0};run(&c,mode,false);}
 for(unsigned action=0;action<8;++action)for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned refresh=0;refresh<2;++refresh){Md2RunCase c={ntsc,refresh,37,17,48000,1,0,0};run(&c,2u+action,false);}
 for(unsigned mode=0;mode<8;++mode)for(unsigned delay=0;delay<2;++delay)for(unsigned filter=0;filter<2;++filter)for(unsigned refresh=0;refresh<2;++refresh){Md2RunCase c={0,refresh,37,74,48000,1,0,0};run(&c,2u+mode*8u+delay*64u+filter*128u,false);}
 CHECK(total_guest==total_own);
 unsigned pcs=0;for(unsigned i=0;i<121;++i)pcs+=seen[i];
 printf("PASS: original automatic MD2 callbacks/PCM: %u configurations, %llu calls, %llu sampler instructions, %llu exact frames, %llu delayed entries, %u callback PCs, %llu own zero-page/stack reads (no oracle RAM); own RANDOM/I/O, full context, STOP tail, explicit grid (not pin IRQ/full ASAP/public decoder)\n",configurations,(unsigned long long)total_calls,(unsigned long long)total_instructions,(unsigned long long)total_frames,(unsigned long long)late,pcs,(unsigned long long)total_guest);return 0;
}
