/* Diagnostic driver; no test-only change to production source. */
#include "atari8_mpt_md1_stream.h"
#include "atari8_mpt_md2_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static unsigned word(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static uint8_t *file(const char *path,size_t *size){FILE *f=fopen(path,"rb");CHECK(f&&!fseek(f,0,SEEK_END));long n=ftell(f);CHECK(n>0&&n<=65536&&!fseek(f,0,SEEK_SET));uint8_t *p=malloc((size_t)n);CHECK(p&&fread(p,1,(size_t)n,f)==(size_t)n&&!fclose(f));*size=(size_t)n;return p;}
int main(int argc,char **argv){
 CHECK(argc>=6&&argc<=8);unsigned mode=(unsigned)atoi(argv[1]);CHECK(mode==1||mode==2);
 bool ntsc=false,explicit_bank=false;
 Atari8MptVariant bank_type=mode==2?ATARI8_MPT_D8:ATARI8_MPT_D15;
 for(int i=6;i<argc;++i){
  if(!strcmp(argv[i],"--ntsc")){CHECK(!ntsc);ntsc=true;}
  else{CHECK(mode==1&&!explicit_bank&&(!strcmp(argv[i],"d8")||!strcmp(argv[i],"d15")));explicit_bank=true;bank_type=!strcmp(argv[i],"d8")?ATARI8_MPT_D8:ATARI8_MPT_D15;}
 }
 size_t ns,ms,bs;uint8_t *code=file(argv[2],&ns),*music=file(argv[3],&ms),*samples=file(argv[4],&bs);
 uint8_t cold[ATARI8_MPT_RESIDENT_SIZE]={0};unsigned base=0x500;
 for(size_t at=0;at<ns;){CHECK(ns-at>=2);if(word(code+at)==65535){at+=2;continue;}CHECK(ns-at>=4);unsigned first=word(code+at),last=word(code+at+2);at+=4;CHECK(last>=first&&last-first+1<=ns-at&&first>=base&&last<base+sizeof cold);memcpy(cold+first-base,code+at,last-first+1);at+=last-first+1;}
 Atari8Mpt module;Atari8MptBank bank;CHECK(atari8_mpt_parse(music,ms,mode==1?ATARI8_MPT_MD1:ATARI8_MPT_MD2,&module)==ATARI8_MPT_OK);
 CHECK(atari8_mpt_bank_parse(samples,bs,bank_type,&bank)==ATARI8_MPT_OK);
 Atari8MptMd1Stream *s1=NULL;Atari8MptMd2Stream *s2=NULL;unsigned calls=(unsigned)atoi(argv[5]);CHECK(calls>=8&&calls<=4096);
 if(mode==1){Atari8MptMd1StreamConfig c={0};c.resident=cold;c.resident_size=sizeof cold;c.bass=(Atari8MptBassTable){cold+0x4c6,cold+0x505,256};c.call_limit=calls;c.rate=8000;c.ntsc=ntsc;c.scanlines=ntsc?262:312;c.play_address=base+3;c.init_address=base+0x6cd;c.bass_low_address=base+0x4c6;c.bass_high_address=base+0x505;c.wrapper_address=0xd200;c.refresh=c.framed_startup=true;CHECK(atari8_mpt_md1_stream_open(&s1,&module,&bank,&c,NULL)==ATARI8_MPT_OK);}
 else{Atari8MptMd2StreamConfig c={0};c.resident=cold;c.resident_size=sizeof cold;c.call_limit=calls;c.rate=8000;c.ntsc=ntsc;c.scanlines=ntsc?262:312;c.play_address=base+3;c.wrapper_address=0xd200;c.refresh=c.framed_startup=true;CHECK(atari8_mpt_md2_stream_open(&s2,&module,&bank,&c,NULL)==ATARI8_MPT_OK);}
 int16_t pcm[37][2];size_t n;Atari8MptResult r;do{r=s1?atari8_mpt_md1_stream_read(s1,pcm,37,&n):atari8_mpt_md2_stream_read(s2,pcm,37,&n);CHECK(fwrite(pcm,sizeof pcm[0],n,stdout)==n);}while(r==ATARI8_MPT_OK);
 CHECK(r==ATARI8_MPT_LIMIT);if(s1)atari8_mpt_md1_stream_close(s1);else atari8_mpt_md2_stream_close(s2);free(samples);free(music);free(code);return 0;
}
