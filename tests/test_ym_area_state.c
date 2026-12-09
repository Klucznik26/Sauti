/* High-rate aperture synthesis state audit, before FIR decimation. */
#include "sauti_decoder.h"
#include "sauti_decoder_ym.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef SAUTI_YM_HQ
enum { RATE=44100 };
#else
enum { RATE=705600 };
#endif
enum { FRAMES=300, VBL=RATE/50, TOTAL=FRAMES*VBL };
static void be32(uint8_t *p,uint32_t v){
 p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);
 p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;
}
int main(void){
 static uint8_t song[37+16*FRAMES+4];
 const SautiDecoderOps *ops[]={&sauti_decoder_ym_ops};
 const uint32_t clocks[]={1773400u,16000000u};
 float *baseline=malloc((size_t)TOTAL*sizeof(float));
 assert(baseline);
 for(unsigned k=0;k<2;k++){
  memset(song,0,sizeof(song));
  memcpy(song,"YM6!LeOnArD!",12);
  be32(song+12,FRAMES);be32(song+22,clocks[k]);song[27]=50;
  be32(song+28,125);
  for(unsigned f=0;f<FRAMES;f++){
   uint8_t *r=song+37+16*f;
   for(unsigned ch=0;ch<3;ch++){
    unsigned p=(f%13==0)?0:((f*37u+ch*173u)%4096);
    r[ch*2]=(uint8_t)p;r[ch*2+1]=(uint8_t)(p>>8);
   }
   r[6]=(uint8_t)(f%32);r[7]=(uint8_t)(f%64);
   r[8]=15;r[9]=16;r[10]=(uint8_t)(f%16);
   unsigned ep=f%11==0?65535u:(f*11u)%513;
   r[11]=(uint8_t)ep;r[12]=(uint8_t)(ep>>8);
   r[13]=f%7==0?(uint8_t)((f/14)%16):255;
  }
  memcpy(song+37+16*FRAMES,"End!",4);
  SautiDecoder d={0};
  assert(sauti_legacy_decoder_open(&d,ops,1,song,sizeof song));
  assert(d.info.sample_rate==RATE && d.info.channels==1 && d.info.total_frames==TOTAL);
  uint64_t loop=0;
  assert(sauti_decoder_ym_loop_start(&d,&loop)&&loop==125u*VBL);
  assert(sauti_legacy_decoder_read(&d,baseline,TOTAL)==TOTAL);
#ifdef SAUTI_YM_HQ
  const float bound=1.0f; /* FIR can overshoot the pre-filter 0.5 limit. */
#else
  const float bound=0.5f;
#endif
  for(size_t i=0;i<TOTAL;i++)assert(baseline[i]>=-bound&&baseline[i]<=bound);
  float out[2048];
  assert(sauti_legacy_decoder_read(&d,out,1)==0);
  assert(sauti_legacy_decoder_seek(&d,0));
  for(size_t at=0;at<TOTAL;){
   size_t n=1+(at*37u+19u)%2048u;
   if(n>TOTAL-at)n=TOTAL-at;
   assert(sauti_legacy_decoder_read(&d,out,n)==n);
   assert(memcmp(out,baseline+at,n*sizeof(float))==0);
   at+=n;
  }
  const uint64_t jumps[]={5u*RATE+1u,5u*RATE-1u,125u*VBL,2u*VBL-1u,0,TOTAL-97u,TOTAL};
  for(unsigned i=0;i<sizeof(jumps)/sizeof(jumps[0]);i++){
   uint64_t pos=jumps[i];
   size_t n=TOTAL-pos<97u?(size_t)(TOTAL-pos):97u;
   assert(sauti_legacy_decoder_seek(&d,pos));
   assert(sauti_legacy_decoder_read(&d,out,97)==n);
   assert(memcmp(out,baseline+pos,n*sizeof(float))==0);
  }
  assert(!sauti_legacy_decoder_seek(&d,TOTAL+1u));
  sauti_legacy_decoder_close(&d);
  printf("PASS: %u Hz master clock, %u samples at %u Hz, mixed reads and seek\n",clocks[k],(unsigned)TOTAL,(unsigned)RATE);
 }
 free(baseline);
 printf("PASS: aperture state, %u baseline samples, two clocks, output %u Hz\n",(unsigned)(2*TOTAL),(unsigned)RATE);
 return 0;
}
