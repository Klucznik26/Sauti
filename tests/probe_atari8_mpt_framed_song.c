/* External original MPT 2.4 instructions on Sauti CPU/POKEY versus the
 * opaque owning framed stream. Bounded real prefix, not natural EOF or
 * bitwise agreement with ASAP's separate renderer/event dispatcher. */
#include "../src/decoders/retro/atari8/atari8_mpt_md1_stream.h"
#include "../src/decoders/retro/atari8/atari8_mpt_md2_stream.h"
#include "../src/decoders/retro/atari8/atari8_machine.h"
#include "maktabasauti/maktabasauti_md1.h"
#include "maktabasauti/maktabasauti_md2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static bool public_target;
typedef struct {Atari8MptMd1Stream *md1;Atari8MptMd2Stream *md2;} Stream;
typedef struct {int16_t (*pcm)[2];size_t n,capacity;} Trace;
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static uint8_t *file(const char *path,size_t *size)
{
 FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<=65536&&!fseek(f,0,SEEK_SET));
 uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static unsigned label(const char *path,const char *name)
{
 FILE *f=fopen(path,"r");CHECK(f);char line[256];unsigned result=0;
 while(fgets(line,sizeof line,f)){char a[40],b[40],c[40];int n=sscanf(line,"%39s %39s %39s",a,b,c);
  if((n==2||n==3)&&!strcmp(n==2?b:c,name)){char *end;unsigned long v=strtoul(n==2?a:b,&end,16);CHECK(!*end&&v<65536);result=(unsigned)v;}}
 CHECK(!ferror(f)&&!fclose(f)&&result);return result;
}
static void load(Atari8Machine *m,const uint8_t *code,size_t n)
{
 size_t at=0;while(at<n){CHECK(n-at>=2);if(word(code+at)==65535){at+=2;continue;}
  CHECK(n-at>=4);unsigned first=word(code+at),last=word(code+at+2);at+=4;CHECK(last>=first&&last-first+1<=n-at);
  CHECK(atari8_machine_load(m,(uint16_t)first,code+at,last-first+1));at+=last-first+1;}
}
static void until(Atari8Machine *m,uint16_t pc,uint8_t sp)
{
 for(unsigned i=0;i<100000;++i){CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);if(m->cpu.pc==pc&&m->cpu.sp==sp)return;}CHECK(false);
}
static void sample(void *context,const int16_t pcm[2])
{Trace *t=context;CHECK(t->n<t->capacity);memcpy(t->pcm[t->n++],pcm,sizeof t->pcm[0]);}
static Atari8MptResult read_stream(Stream s,int16_t (*pcm)[2],size_t n,size_t *made)
{return s.md1?atari8_mpt_md1_stream_read(s.md1,pcm,n,made):atari8_mpt_md2_stream_read(s.md2,pcm,n,made);}
static Atari8MptResult seek_stream(Stream s,uint64_t n)
{return s.md1?atari8_mpt_md1_stream_seek(s.md1,n):atari8_mpt_md2_stream_seek(s.md2,n);}
static uint64_t tell_stream(Stream s)
{return s.md1?atari8_mpt_md1_stream_tell(s.md1):atari8_mpt_md2_stream_tell(s.md2);}
static void public_stream(const Atari8Mpt *module,const Atari8MptBank *bank,
 const Atari8MptLoadPlan *plan,const uint8_t *music,const uint8_t *samples,
 const uint8_t *cold,unsigned base,bool ntsc,unsigned rate,unsigned calls,const Trace *trace)
{
 maktabasauti_md1_resources_t r1={sizeof r1,cold,ATARI8_MPT_RESIDENT_SIZE,samples,plan->bank_file_size,NULL,0,(uint16_t)(base+3u),0xd200,ntsc?262:312,0,bank->variant==ATARI8_MPT_D15?15:8};
 maktabasauti_md2_resources_t r2={sizeof r2,cold,ATARI8_MPT_RESIDENT_SIZE,samples,plan->bank_file_size,NULL,0,(uint16_t)(base+3u),0xd200,ntsc?262:312,0};
 maktabasauti_codec_t codec;
 CHECK((module->variant==ATARI8_MPT_MD1?maktabasauti_md1_codec_init(&codec,&r1):maktabasauti_md2_codec_init(&codec,&r2))==MAKTABASAUTI_OK);
 maktabasauti_registry_t *registry=NULL;
 CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,&codec)==MAKTABASAUTI_OK);
 char rate_text[16],calls_text[16];snprintf(rate_text,sizeof rate_text,"%u",rate);snprintf(calls_text,sizeof calls_text,"%u",calls);
 maktabasauti_option_t options[]={{"mpt.clock",ntsc?"ntsc":"pal"},{"sample_rate",rate_text},{"mpt.call_limit",calls_text},{"mpt.startup","framed"}};
 maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;
 params.registry=registry;params.codec=module->variant==ATARI8_MPT_MD1?"md1-experimental":"md2-experimental";params.options=options;params.option_count=4;
 CHECK(maktabasauti_io_from_memory(music,plan->module_file_size,NULL,&params.io)==MAKTABASAUTI_OK);
 maktabasauti_decoder_t *decoder=NULL;CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
 memset(&r1,0,sizeof r1);memset(&r2,0,sizeof r2);
 int16_t pcm[37];size_t offset=0,n;maktabasauti_result_t result;
 do{
  result=maktabasauti_decoder_read(decoder,pcm,37,MAKTABASAUTI_FORMAT_S16,&n);CHECK(offset+n<=trace->n);
  for(size_t j=0;j<n;++j)CHECK(pcm[j]==trace->pcm[offset+j][0]);
  offset+=n;
 }while(result==MAKTABASAUTI_OK);
 CHECK(result==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&offset==trace->n);
 CHECK(maktabasauti_decoder_read(decoder,pcm,37,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!n);
 CHECK(strstr(maktabasauti_decoder_last_error(decoder),"limit"));
 CHECK(maktabasauti_decoder_reset(decoder)==MAKTABASAUTI_OK);
 const size_t targets[]={0,1,trace->n/2,trace->n-1,trace->n};
 for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){uint64_t actual=999;
  CHECK(maktabasauti_decoder_seek(decoder,targets[i],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[i]);
  result=maktabasauti_decoder_read(decoder,pcm,37,MAKTABASAUTI_FORMAT_S16,&n);size_t count=trace->n-targets[i];if(count>37)count=37;
  CHECK(n==count&&result==(count<37?MAKTABASAUTI_E_UNSUPPORTED_FEATURE:MAKTABASAUTI_OK));
  for(size_t j=0;j<n;++j)CHECK(pcm[j]==trace->pcm[targets[i]+j][0]);
 }
 uint64_t actual=999;CHECK(maktabasauti_decoder_seek(decoder,31,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==31);
 actual=999;CHECK(maktabasauti_decoder_seek(decoder,trace->n+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&actual==999);
 /* The SDK latches execution errors, unlike OUT_OF_RANGE. Preserve that
  * existing contract; a successful seek/reset clears the sticky error. */
 uint64_t position=999;CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK&&position==31);
 CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!n);
 CHECK(maktabasauti_decoder_seek(decoder,31,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==31);
 actual=999;CHECK(maktabasauti_decoder_seek(decoder,UINT64_MAX,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE&&actual==999);
 CHECK(maktabasauti_decoder_read(decoder,pcm,1,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==1&&pcm[0]==trace->pcm[31][0]);
 maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);
}
static void run(const uint8_t *code,size_t size,unsigned base,const Atari8Mpt *module,
 const Atari8MptBank *bank,const Atari8MptLoadPlan *plan,const uint8_t *music,const uint8_t *samples,
 bool ntsc,unsigned rate,unsigned calls)
{
 Atari8Machine *m=calloc(1,sizeof *m);CHECK(m&&atari8_machine_init(m,ntsc,false,rate,true,NULL,NULL));
 if(ntsc)CHECK(atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true));
 m->nonlinear_mix=public_target;m->sap_host_scheduled=true;m->sap_continuous=true;m->cpu.p=0x20;
 load(m,code,size);CHECK(atari8_machine_load(m,module->load_address,music+6,plan->module_file_size-6));
 CHECK(atari8_machine_load(m,plan->bank_address,samples,plan->bank_file_size));
 uint8_t cold[ATARI8_MPT_RESIDENT_SIZE];memcpy(cold,m->ram+base,sizeof cold);
 unsigned frame=(ntsc?262u:312u)*114u;const unsigned commands[]={0,3,2};
 for(unsigned i=0;i<3;++i){
  unsigned cmd=commands[i];m->ram[0x1fe]=0xff;m->ram[0x1ff]=0xd1;m->cpu.sp=0xfd;m->cpu.pc=(uint16_t)base;
  m->cpu.a=(uint8_t)cmd;m->cpu.x=cmd==0?(uint8_t)(module->load_address>>8):cmd==3?(uint8_t)(plan->bank_address>>8):0;
  m->cpu.y=cmd==0?(uint8_t)module->load_address:cmd==3?(uint8_t)plan->bank_address:0;
  until(m,0xd200,255);uint64_t end=(uint64_t)(i+1)*frame;CHECK(m->master_cycles<end);
  CHECK(atari8_machine_idle(m,(uint32_t)(end-m->master_cycles))==ATARI8_MACHINE_OK);
 }
 CHECK(m->master_cycles==3u*frame&&m->cpu.y==2);
 CHECK(ntsc?atari8_pcm_init_ntsc_exact(&m->pcm,rate,1,true):atari8_pcm_init(&m->pcm,m->core.pokey[0].clock_hz,rate,1,true));
 Trace trace={calloc((size_t)(calls+2u)*rate/40u+8192u,sizeof *trace.pcm),0,(size_t)(calls+2u)*rate/40u+8192u};CHECK(trace.pcm);
 m->sink=sample;m->sink_context=&trace;m->cpu.pc=(uint16_t)base;m->cpu.a=module->variant==ATARI8_MPT_MD1?5:6;m->cpu.x=bank->variant==ATARI8_MPT_D15;
 CHECK(atari8_machine_idle(m,9)==ATARI8_MACHINE_OK&&atari8_machine_sap_service(m,(uint16_t)(base+3u)));
 until(m,(uint16_t)base,255);
 until(m,(uint16_t)(base+(module->variant==ATARI8_MPT_MD1?0x780u:0x82du)),module->variant==ATARI8_MPT_MD1?253:255);
 unsigned admitted=1;uint64_t deadline=4u*frame,steps=0;
 while(true){
  CHECK(++steps<(uint64_t)calls*100000u);
  if(m->master_cycles>=deadline){
   if(admitted==calls)break;
   uint16_t pc=m->cpu.pc;uint8_t sp=m->cpu.sp;
   CHECK(atari8_machine_sap_service(m,(uint16_t)(base+3u)));until(m,pc,sp);
   ++admitted;deadline+=frame;CHECK(m->ram[base+0x91bu]!=0);
  }else CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
 }
 if(public_target){
  public_stream(module,bank,plan,music,samples,cold,base,ntsc,rate,calls,&trace);
  printf("PASS: public framed real MD%u: ntsc=%u rate=%u, %u PLAYs, %zu exact nonlinear PCM frames, %llu original sampler boundaries; registry/reset/seek/sticky LIMIT recovery; bounded prefix only\n",module->variant==ATARI8_MPT_MD1?1u:2u,ntsc,rate,calls,trace.n,(unsigned long long)steps);
  fflush(stdout);free(trace.pcm);free(m);return;
 }
 Stream s={0};
 if(module->variant==ATARI8_MPT_MD1){
  Atari8MptMd1StreamConfig c={0};c.resident=cold;c.resident_size=sizeof cold;c.bass=(Atari8MptBassTable){cold+0x4c6,cold+0x505,256};
  c.call_limit=calls;c.rate=rate;c.scanlines=frame/114u;c.play_address=(uint16_t)(base+3u);c.init_address=(uint16_t)(base+0x6cdu);
  c.bass_low_address=(uint16_t)(base+0x4c6u);c.bass_high_address=(uint16_t)(base+0x505u);c.wrapper_address=0xd200;
  c.ntsc=ntsc;c.dc_block=c.refresh=c.framed_startup=true;
  CHECK(atari8_mpt_md1_stream_open(&s.md1,module,bank,&c,NULL)==ATARI8_MPT_OK);
 }else{
  Atari8MptMd2StreamConfig c={0};c.resident=cold;c.resident_size=sizeof cold;c.call_limit=calls;c.rate=rate;c.scanlines=frame/114u;
  c.play_address=(uint16_t)(base+3u);c.wrapper_address=0xd200;c.ntsc=ntsc;c.dc_block=c.refresh=c.framed_startup=true;
  CHECK(atari8_mpt_md2_stream_open(&s.md2,module,bank,&c,NULL)==ATARI8_MPT_OK);
 }
 int16_t pcm[37][2];size_t offset=0,n;Atari8MptResult result;
 do{
  result=read_stream(s,pcm,37,&n);
  if(offset+n>trace.n||memcmp(pcm,trace.pcm+offset,n*sizeof pcm[0])){fprintf(stderr,"PCM mismatch variant=%u ntsc=%u rate=%u frame=%zu count=%zu result=%u\n",module->variant,ntsc,rate,offset,n,result);exit(1);}
  offset+=n;CHECK(tell_stream(s)==offset);
 }while(result==ATARI8_MPT_OK);
 if(result!=ATARI8_MPT_LIMIT||offset!=trace.n){fprintf(stderr,"stream result=%u frames=%zu expected=%zu variant=%u ntsc=%u\n",result,offset,trace.n,module->variant,ntsc);exit(1);}
 CHECK(read_stream(s,pcm,37,&n)==ATARI8_MPT_LIMIT&&!n);
 if(s.md1)CHECK(atari8_mpt_md1_stream_reset(s.md1)==ATARI8_MPT_OK);else CHECK(atari8_mpt_md2_stream_reset(s.md2)==ATARI8_MPT_OK);
 const size_t targets[]={0,1,trace.n/2,trace.n-1,trace.n};
 for(unsigned i=0;i<sizeof targets/sizeof targets[0];++i){
  size_t target=targets[i];CHECK(seek_stream(s,target)==ATARI8_MPT_OK&&tell_stream(s)==target);
  result=read_stream(s,pcm,37,&n);size_t expected=trace.n-target;if(expected>37)expected=37;
  CHECK(n==expected&&!memcmp(pcm,trace.pcm+target,n*sizeof pcm[0])&&result==(expected<37?ATARI8_MPT_LIMIT:ATARI8_MPT_OK));
 }
 CHECK(seek_stream(s,31)==ATARI8_MPT_OK);
 CHECK(seek_stream(s,UINT64_MAX)==ATARI8_MPT_LIMIT&&tell_stream(s)==31);
 CHECK(read_stream(s,pcm,1,&n)==ATARI8_MPT_OK&&n==1&&!memcmp(pcm,trace.pcm+31,sizeof pcm[0]));
 if(s.md1)atari8_mpt_md1_stream_close(s.md1);else atari8_mpt_md2_stream_close(s.md2);
 printf("PASS: framed real MD%u: ntsc=%u rate=%u, %u PLAYs, %zu exact PCM frames, %llu original sampler boundaries; opaque owned stream, reset/seek/LIMIT rollback; bounded prefix only\n",module->variant==ATARI8_MPT_MD1?1u:2u,ntsc,rate,calls,trace.n,(unsigned long long)steps);
 fflush(stdout);free(trace.pcm);free(m);
}
int main(int argc,char **argv)
{
 CHECK(argc==8||(argc==9&&!strcmp(argv[8],"--public")));public_target=argc==9;Atari8MptVariant variant;CHECK(atari8_mpt_variant(argv[5],&variant)==ATARI8_MPT_OK&&(variant==ATARI8_MPT_D8||variant==ATARI8_MPT_D15));
 char *end;unsigned long calls=strtoul(argv[7],&end,10);CHECK(!*end&&calls>=2&&calls<=10000);
 size_t cs,ms,bs;uint8_t *code=file(argv[1],&cs),*input=file(argv[4],&ms),*bank_input=file(argv[6],&bs);
 Atari8Mpt module;Atari8MptBank bank;Atari8MptVariant type=!strcmp(argv[3],"md1")?ATARI8_MPT_MD1:ATARI8_MPT_MD2;CHECK(!strcmp(argv[3],"md1")||!strcmp(argv[3],"md2"));
 CHECK(atari8_mpt_parse(input,ms,type,&module)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(bank_input,bs,variant,&bank)==ATARI8_MPT_OK);
 Atari8MptLoadPlan plan;CHECK(atari8_mpt_load_plan(&module,&bank,&plan)==ATARI8_MPT_OK);
 uint8_t *music=malloc(plan.module_file_size),*samples=malloc(plan.bank_file_size);CHECK(music&&samples);size_t n;
 CHECK(atari8_mpt_module_image(&module,plan.module_address,music,plan.module_file_size,&n)==ATARI8_MPT_OK);
 CHECK(atari8_mpt_parse(music,n,type,&module)==ATARI8_MPT_OK);
 CHECK(atari8_mpt_bank_image(&bank,plan.bank_page,samples,plan.bank_file_size,&n)==ATARI8_MPT_OK&&atari8_mpt_bank_parse(samples,n,variant,&bank)==ATARI8_MPT_OK);
 unsigned base=label(argv[2],"PLAY")-3u;
 for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned r=0;r<2;++r)run(code,cs,base,&module,&bank,&plan,music,samples,ntsc!=0,r?48000:8000,(unsigned)calls);
 free(samples);free(music);free(bank_input);free(input);free(code);return 0;
}
