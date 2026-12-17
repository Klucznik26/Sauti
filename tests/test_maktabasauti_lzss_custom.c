/* Reuse independent SAP-R fixtures and transport fault injection. */
#define main included_buffered_suite
#include "test_maktabasauti_lzss_pokey.c"
#undef main
#include "atari8_lzss_test_input.h"
#include "../src/decoders/retro/atari8/atari8_sapr.h"
extern const maktabasauti_codec_t maktabasauti_lzss_custom_desc;
static uint8_t *read_file(const char *path,size_t *size)
{
 FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<=8*1024*1024&&!fseek(f,0,SEEK_SET));
 uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;
}
static int16_t *reference(const uint8_t *raw,size_t rows,bool ntsc,size_t *length)
{
 uint8_t *sap=malloc(rows*9+128);CHECK(sap);size_t header=(size_t)sprintf((char *)sap,"SAP\r\nTYPE R\r\n%sFASTPLAY 1\r\n\r\n",ntsc?"NTSC\r\n":"");memcpy(sap+header,raw,rows*9);
 Atari8Sapr s;CHECK(atari8_sapr_open(&s,sap,header+rows*9,8000)==ATARI8_SAPR_OK);*length=(size_t)s.total_frames;
 int16_t *pcm=malloc((*length?*length:1)*sizeof *pcm);CHECK(pcm);size_t at=0;
 for(;;){int16_t frame[2];Atari8SaprResult r=atari8_sapr_next(&s,frame);if(r==ATARI8_SAPR_EOF)break;CHECK(r==ATARI8_SAPR_OK&&at<*length);pcm[at++]=frame[0];}
 CHECK(at==*length);free(sap);return pcm;
}
static void compare_remainder(const maktabasauti_codec_t *codec,void *state,const int16_t *expected,size_t at,size_t length)
{
 for(;;){int16_t out[37];size_t n; maktabasauti_result_t r=codec->read(state,out,37,&n);CHECK(at+n<=length&&!memcmp(out,expected+at,n*sizeof *out));at+=n;
  if(r==MAKTABASAUTI_EOF){CHECK(!n);break;}CHECK(r==MAKTABASAUTI_OK&&n);}
 CHECK(at==length);
}
static void external_pcm(const uint8_t *packed,size_t bytes,const uint8_t *raw,size_t rows,unsigned off,unsigned len,unsigned minimum,bool legacy)
{
 const maktabasauti_codec_t *codec=&maktabasauti_lzss_custom_desc;uint64_t total_pcm=0;
 char offsets[16],lengths[16],minima[16],frames[32];snprintf(offsets,sizeof offsets,"%u",off);snprintf(lengths,sizeof lengths,"%u",len);snprintf(minima,sizeof minima,"%u",minimum);snprintf(frames,sizeof frames,"%zu",rows);
 for(unsigned ntsc=0;ntsc<2;++ntsc){
  size_t total;int16_t *expected=reference(raw,rows,ntsc!=0,&total);total_pcm+=total;
  maktabasauti_option_t opts[]={{"lzss.clock",ntsc?"ntsc":"pal"},{"lzss.version",legacy?"legacy":"current"},{"sample_rate","8000"},{"lzss.fastplay","1"},{"lzss.frames",frames},
   {"lzss.offset_bits",offsets},{"lzss.length_bits",lengths},{"lzss.min_match",minima},{"loop","off"}};
  Input input={0};input.base.data=packed;input.base.size=bytes;input.base.options=opts;input.base.count=9;input.available=bytes;input.chunk=1;input.eof=input.seekable=true;
  maktabasauti_host_t host=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;
  CHECK(codec->probe(codec,packed,bytes,"music.lzss")==0&&codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==total);
  CHECK(input.base.attempts==1&&!input.maps);atari8_codec_bad_reads(codec,state);compare_remainder(codec,state,expected,0,total);
  const size_t targets[]={0,total/2,total?total-1:0,total};
  for(unsigned j=0;j<4;++j){uint64_t actual=999;size_t n;int16_t out[5];CHECK(codec->seek(state,targets[j],MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==targets[j]);
   size_t wanted=total-targets[j];if(wanted>5)wanted=5;maktabasauti_result_t r=codec->read(state,out,5,&n);CHECK(n==wanted&&!memcmp(out,expected+targets[j],n*sizeof *out)&&r==(wanted?MAKTABASAUTI_OK:MAKTABASAUTI_EOF));}
  uint64_t actual=999;size_t point=total/3;CHECK(codec->seek(state,point,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);size_t saved=input.position;
  input.available=saved;input.eof=false;actual=999;
  CHECK(codec->seek(state,total,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_WOULD_BLOCK&&actual==999&&input.position==saved);
  input.available=bytes;input.eof=true;
  CHECK(codec->seek(state,total+1,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_OUT_OF_RANGE&&input.position==saved);
  compare_remainder(codec,state,expected,point,total);
  CHECK(codec->seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK);point=0;
  input.available=input.position;input.eof=false;unsigned blocks=0;
  for(;;){int16_t out[37];size_t n;maktabasauti_result_t r=codec->read(state,out,37,&n);CHECK(point+n<=total&&!memcmp(out,expected+point,n*sizeof *out));point+=n;
   if(r==MAKTABASAUTI_EOF){CHECK(!n);break;}
   if(r==MAKTABASAUTI_E_WOULD_BLOCK){++blocks;input.available+=3;if(input.available>=bytes){input.available=bytes;input.eof=true;}}
   else CHECK(r==MAKTABASAUTI_OK&&n);
  }
  CHECK(point==total&&blocks);input.available=bytes;input.eof=true;
  CHECK(codec->reset(state)==MAKTABASAUTI_OK);compare_remainder(codec,state,expected,0,total);
  if(total){opts[8].value="on";input.position=0;codec->close(state);CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
   int16_t out[37];size_t n;CHECK(codec->seek(state,2u*total,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==2u*total);
   CHECK(codec->read(state,out,5,&n)==MAKTABASAUTI_OK&&n==5);for(size_t j=0;j<n;++j)CHECK(out[j]==expected[j%total]);}
  codec->close(state);CHECK(input.base.allocs==input.base.frees&&!input.maps);free(expected);
 }
 printf("PASS: custom SDK offset=%u length=%u minimum=%u legacy=%u rows=%zu clocks=2 pcm=%llu\n",off,len,minimum,(unsigned)legacy,rows,(unsigned long long)total_pcm);
}
static int64_t MAKTABASAUTI_CALL io_read(void *u,void *data,size_t size){return input_read(u,NULL,data,size);}
static int64_t MAKTABASAUTI_CALL io_seek(void *u,int64_t p,int w){return input_seek(u,NULL,p,w);}
static void faults_and_sdk(void)
{
 uint8_t packed[14],sap[256];size_t bytes=profile_fixture(packed,16,false),header=sap_fixture(sap,false,312);(void)header;
 maktabasauti_option_t opts[12]={{"lzss.clock","pal"},{"lzss.offset_bits","8"},{"lzss.length_bits","8"},{"lzss.min_match","1"},{"sample_rate","8000"}};
 Input input={0};input.base.data=packed;input.base.size=bytes;input.base.options=opts;input.base.count=5;input.available=bytes;input.eof=input.seekable=true;input.chunk=1;
 maktabasauti_host_t host=stream_host(&input);const maktabasauti_codec_t *codec=&maktabasauti_lzss_custom_desc;maktabasauti_stream_info_t info;void *state=NULL;
 const char *bad[]={"", "-1", "17", "x"};for(unsigned i=0;i<4;++i){opts[3].value=bad[i];CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state&&!input.base.attempts);}opts[3].value="1";
 opts[1].value="9";opts[2].value="2";CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_INVALID_ARGUMENT&&!state);opts[1].value="8";opts[2].value="8";
 const maktabasauti_option_t invalid[]={{"lzss.frame_limit","0"},{"lzss.frames","0"},{"lzss.frames","30001"},
  {"lzss.fastplay","0"},{"lzss.seek_limit_seconds","-1"},{"lzss.profile","lzss16"},{"lzss.version","future"}};
 for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];++i){opts[5]=invalid[i];input.base.count=6;
  maktabasauti_result_t error=codec->open(codec,&host,NULL,&info,&state);CHECK((error==MAKTABASAUTI_E_INVALID_ARGUMENT||error==MAKTABASAUTI_E_UNSUPPORTED_FEATURE)&&!state&&!input.base.attempts);}
 input.base.count=5;
 input.base.fail_on=1;CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NO_MEMORY&&!state&&!input.position);input.base.fail_on=0;
 input.position=0;CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&info.total_frames==MAKTABASAUTI_UNKNOWN_LENGTH);
 size_t n;int16_t out[17];CHECK(codec->read(state,out,17,&n)==MAKTABASAUTI_OK&&n==17);size_t before=input.position;uint64_t actual=999;
 input.error_at=1;CHECK(codec->seek(state,100,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_IO&&actual==999&&input.position==before);input.error_at=0;
 CHECK(codec->read(state,out,17,&n)==MAKTABASAUTI_OK&&n==17);
 input.error_at=1;input.fail_restore=true;CHECK(codec->seek(state,100,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_IO&&codec->last_error(state));
 CHECK(codec->read(state,out,1,&n)==MAKTABASAUTI_E_IO&&!n);input.error_at=0;input.fail_restore=false;CHECK(codec->reset(state)==MAKTABASAUTI_OK);codec->close(state);
 input.position=0;input.seekable=false;CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK&&!(info.flags&MAKTABASAUTI_STREAM_SEEKABLE));
 CHECK(codec->seek(state,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_NOT_SEEKABLE&&codec->reset(state)==MAKTABASAUTI_E_NOT_SEEKABLE);codec->close(state);
 input.position=0;opts[5]=(maktabasauti_option_t){"loop","on"};input.base.count=6;
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_E_NOT_SEEKABLE&&!state);
 input.seekable=true;input.position=0;opts[5]=(maktabasauti_option_t){"lzss.frame_limit","4"};
 CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);int16_t limited[4096];
 CHECK(codec->read(state,limited,4096,&n)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&n&&n<4096);
 CHECK(codec->read(state,limited,1,&n)==MAKTABASAUTI_E_UNSUPPORTED_FEATURE&&!n);codec->close(state);
 input.base.count=5;
 input.seekable=true;input.position=0;
 maktabasauti_registry_t *registry=NULL;CHECK(maktabasauti_registry_create(NULL,&registry)==MAKTABASAUTI_OK&&maktabasauti_registry_add(registry,codec)==MAKTABASAUTI_OK);
 maktabasauti_open_params_t params={0};params.struct_size=sizeof params;params.abi_version=MAKTABASAUTI_ABI_VERSION;params.registry=registry;params.codec="lzss-pokey-custom-experimental";params.options=opts;params.option_count=5;
#ifdef LZSS_CUSTOM_TEST_DEFAULT
 params.registry=NULL;
#endif
 maktabasauti_io_t io={0};io.struct_size=sizeof io;io.user=&input;io.read=io_read;io.seek=io_seek;params.io=io;
 maktabasauti_decoder_t *decoder=NULL;CHECK(maktabasauti_decoder_open(&params,&decoder)==MAKTABASAUTI_OK);
 CHECK(maktabasauti_decoder_read(decoder,out,17,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==17);
 CHECK(maktabasauti_decoder_seek(decoder,0,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==0);int16_t first[17];memcpy(first,out,sizeof first);
 CHECK(maktabasauti_decoder_read(decoder,out,17,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&!memcmp(first,out,sizeof first));
 input.available=0;input.eof=false;actual=999;
 CHECK(maktabasauti_decoder_seek(decoder,100,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_E_WOULD_BLOCK&&actual==999);
 uint64_t position;CHECK(maktabasauti_decoder_tell(decoder,&position)==MAKTABASAUTI_OK&&position==17);
 /* Existing core seek errors (including WOULD_BLOCK) remain sticky;
  * position and codec history are preserved, and a successful seek clears it. */
 input.available=bytes;input.eof=true;
 CHECK(maktabasauti_decoder_read(decoder,out,17,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_E_WOULD_BLOCK&&!n);
 CHECK(maktabasauti_decoder_seek(decoder,17,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK&&actual==17);
 Atari8Sapr ref;CHECK(atari8_sapr_open(&ref,sap,header,8000)==ATARI8_SAPR_OK);
 for(unsigned i=0;i<34;++i){int16_t frame[2];CHECK(atari8_sapr_next(&ref,frame)==ATARI8_SAPR_OK);if(i>=17)first[i-17]=frame[0];}
 CHECK(maktabasauti_decoder_read(decoder,out,17,MAKTABASAUTI_FORMAT_S16,&n)==MAKTABASAUTI_OK&&n==17&&!memcmp(out,first,sizeof first));
 maktabasauti_decoder_close(decoder);maktabasauti_registry_destroy(registry);CHECK(input.base.allocs==input.base.frees&&!input.maps);
 puts("PASS: custom LZSS SDK: malformed parameters, unknown length, allocation/I/O/restore failures, nonseekable input, registry and reset/seek");
}
static void memory_budget(void)
{
 uint8_t packed[10]={255};for(unsigned reg=0;reg<9;++reg)packed[9-reg]=(uint8_t)(reg*7u);
 size_t prefix=0;unsigned cases=0;
 for(unsigned off=0;off<=12;++off)for(unsigned seekable=0;seekable<2;++seekable){
  char offset[8],length[8];snprintf(offset,sizeof offset,"%u",off);snprintf(length,sizeof length,"%u",off>8?16u-off:2u);
  maktabasauti_option_t opts[]={{"lzss.clock","pal"},{"lzss.offset_bits",offset},{"lzss.length_bits",length},{"lzss.min_match","1"}};
  Input input={0};input.base.data=packed;input.base.size=sizeof packed;input.base.options=opts;input.base.count=4;input.chunk=1;input.available=sizeof packed;input.eof=true;input.seekable=seekable!=0;
  maktabasauti_host_t host=stream_host(&input);maktabasauti_stream_info_t info;void *state=NULL;const maktabasauti_codec_t *codec=&maktabasauti_lzss_custom_desc;
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
  if(!off&&!seekable)prefix=input.base.max_request-9u;
  CHECK(input.base.attempts==1&&input.base.max_request==prefix+(seekable?18u:9u)*(1u<<off)&&!input.maps);
  codec->close(state);CHECK(input.base.allocs==input.base.frees);++cases;
 }
 printf("PASS: custom LZSS memory budgets: %u configurations, %zu-byte control prefix, exactly 9*window nonseekable / 18*window seekable history, one allocation and no full input mapping\n",cases,prefix);
}
/* Whole video-frame dumps from asapscan or mono SAP-R. Exercise the
 * default PAL/NTSC period, including unknown-length streaming for normal tails. */
extern const maktabasauti_codec_t maktabasauti_lzss_stream_desc;
static void song_pcm(char **argv)
{
 size_t bytes,raw_size;
 uint8_t *packed=read_file(argv[1],&bytes),*raw=read_file(argv[2],&raw_size);
 CHECK(raw_size%9==0 && raw_size/9<=30000);
 bool ntsc=!strcmp(argv[8],"ntsc"),exact=!strcmp(argv[7],"exact");
 CHECK(ntsc||!strcmp(argv[8],"pal"));
 CHECK(exact||!strcmp(argv[7],"normal"));
 char frames[32];snprintf(frames,sizeof frames,"%zu",raw_size/9);
 uint8_t *sap=malloc(raw_size+64);CHECK(sap);
 size_t header=(size_t)sprintf((char *)sap,"SAP\r\nTYPE R\r\n%s\r\n",ntsc?"NTSC\r\n":"");
 memcpy(sap+header,raw,raw_size);
 Atari8Sapr ref;CHECK(atari8_sapr_open(&ref,sap,header+raw_size,8000)==ATARI8_SAPR_OK);
 size_t total=(size_t)ref.total_frames;
 CHECK(total==(uint64_t)(raw_size/9)*(ntsc?262u:312u)*114u*8000u/(ntsc?1789773u:1773447u));
 int16_t *expected=malloc(total*sizeof *expected);CHECK(expected);
 int16_t frame[2];bool active=false;
 for(size_t i=0;i<total;++i){
  CHECK(atari8_sapr_next(&ref,frame)==ATARI8_SAPR_OK);
  expected[i]=frame[0];active|=frame[0]!=0;
 }
 CHECK(active && atari8_sapr_next(&ref,frame)==ATARI8_SAPR_EOF);
 const maktabasauti_codec_t *codecs[]={&maktabasauti_lzss_custom_desc,
  &maktabasauti_lzss_stream_desc,&maktabasauti_lzss_pokey_desc};
 unsigned count=!strcmp(argv[9],"custom")?1:3;
 for(unsigned i=0;i<count;++i){
  const maktabasauti_codec_t *codec=codecs[i];
  maktabasauti_option_t opts[]={{"lzss.clock",argv[8]},{"lzss.version",argv[6]},{"sample_rate","8000"},
   {"lzss.profile",i?argv[9]:"custom"},{"lzss.offset_bits",argv[3]},{"lzss.length_bits",argv[4]},
   {"lzss.min_match",argv[5]},{"lzss.frames",frames}};
  Input input={0};input.base.data=packed;input.base.size=bytes;input.base.options=opts;input.base.count=exact?8:7;
  input.available=bytes;input.chunk=1;input.eof=input.seekable=true;
  maktabasauti_host_t host=i==2?host_for(&input.base):stream_host(&input);
  maktabasauti_stream_info_t info;void *state=NULL;
  CHECK(codec->open(codec,&host,NULL,&info,&state)==MAKTABASAUTI_OK);
  CHECK(info.total_frames==((exact||i==2)?total:MAKTABASAUTI_UNKNOWN_LENGTH));
  compare_remainder(codec,state,expected,0,total);
  uint64_t actual=0;
  CHECK(codec->seek(state,total-17,MAKTABASAUTI_SEEK_EXACT,&actual)==MAKTABASAUTI_OK && actual==total-17);
  compare_remainder(codec,state,expected,total-17,total);
  CHECK(codec->reset(state)==MAKTABASAUTI_OK);
  int16_t prefix[37];size_t got;
  CHECK(codec->read(state,prefix,37,&got)==MAKTABASAUTI_OK && got==37 && !memcmp(prefix,expected,sizeof prefix));
  codec->close(state);CHECK(input.base.allocs==input.base.frees && !input.maps);
 }
 printf("PASS: song %s %s %s %s rows=%zu frames=%zu adapters=%u\n",argv[8],argv[9],argv[6],argv[7],raw_size/9,total,count);
 free(expected);free(sap);free(raw);free(packed);
}
int main(int argc,char **argv)
{
 if(argc==10){song_pcm(argv);return 0;}
 if(argc==8){CHECK(!strcmp(argv[6],"legacy")||!strcmp(argv[6],"current"));CHECK(!strcmp(argv[7],"exact")||!strcmp(argv[7],"normal"));size_t bytes,raw_size;uint8_t *packed=read_file(argv[1],&bytes),*raw=read_file(argv[2],&raw_size);CHECK(raw_size%9==0);
  external_pcm(packed,bytes,raw,raw_size/9,(unsigned)atoi(argv[3]),(unsigned)atoi(argv[4]),(unsigned)atoi(argv[5]),!strcmp(argv[6],"legacy"));free(raw);free(packed);return 0;}
 CHECK(argc==1);memory_budget();faults_and_sdk();return 0;
}
