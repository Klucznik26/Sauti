/* Native 4-bit DigiDrum must enter the same DAC/mixer as a volume write.
 * Use a one-VBL fixture with timer /200, count 255: one byte lasts
 * 20.75 ms, longer than the 20 ms VBL. Compare every output sample
 * against equivalent ordinary PSG registers, including FIR endpoints. */
#include "sauti_decoder.h"
#include "sauti_decoder_ym.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { BASE=34+2*5+3, SIZE=BASE+16+4, TOTAL=882 };
static void be32(uint8_t *p,uint32_t v){
 p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;
}
static void fixture(uint8_t *p,unsigned a,unsigned b,unsigned level_a,unsigned level_b,int effect){
 memset(p,0,SIZE);
 memcpy(p,"YM6!LeOnArD!",12);
 be32(p+12,1);be32(p+16,4);p[21]=2;be32(p+22,2000000);p[27]=50;
 be32(p+34,1);p[38]=(uint8_t)(0xa0u|level_a);
 be32(p+39,1);p[43]=(uint8_t)(0x50u|level_b);
 uint8_t *r=p+BASE;
 /* Other voices also contribute to the nonlinear common node. */
 r[7]=0x3f;r[8]=11;r[9]=9;r[10]=6;r[13]=255;
 if(effect){
  r[1]=(uint8_t)(0x40u|((a+1u)<<4));r[6]=0xe0;r[14]=255;
  r[8+a]=0;
  /* Deliberately enable both gates on the drum voice in the dump. */
  r[7]&=(uint8_t)~(9u<<a);
  if(b<3){
   r[3]=(uint8_t)(0x40u|((b+1u)<<4));r[8+b]=1;
   r[8]|=0xe0;r[15]=255;r[7]&=(uint8_t)~(9u<<b);
  }
 }else{
  r[8+a]=(uint8_t)level_a;
  if(b<3)r[8+b]=(uint8_t)level_b;
 }
 memcpy(p+BASE+16,"End!",4);
}
static void decode(const uint8_t *song,float *out){
 SautiDecoder d={0};const SautiDecoderOps *ops[]={&sauti_decoder_ym_ops};
 assert(sauti_legacy_decoder_open(&d,ops,1,song,SIZE));
 assert(d.info.sample_rate==44100&&d.info.total_frames==TOTAL);
 assert(sauti_legacy_decoder_read(&d,out,TOTAL)==TOTAL);
 for(size_t i=0;i<TOTAL;i++)assert(out[i]>=-1.0f&&out[i]<=1.0f);
 assert(sauti_legacy_decoder_seek(&d,123));
 float again[73];assert(sauti_legacy_decoder_read(&d,again,73)==73);
 assert(!memcmp(out+123,again,sizeof again));
 sauti_legacy_decoder_close(&d);
}
int main(void){
 uint8_t a[SIZE],b[SIZE];float x[TOTAL],y[TOTAL];
 unsigned cases=0;
 for(unsigned voice=0;voice<3;voice++)for(unsigned l=0;l<16;l++){
  fixture(a,voice,3,l,0,1);fixture(b,voice,3,l,0,0);
  decode(a,x);decode(b,y);assert(!memcmp(x,y,sizeof x));cases++;
 }
 for(unsigned l=0;l<16;l++){
  fixture(a,0,1,l,15-l,1);fixture(b,0,1,l,15-l,0);
  decode(a,x);decode(b,y);assert(!memcmp(x,y,sizeof x));cases++;
 }
 printf("PASS: native 4-bit DigiDrum vs PSG register writes, %u cases, %u PCM samples and seek\n",cases,cases*TOTAL);
 return 0;
}
