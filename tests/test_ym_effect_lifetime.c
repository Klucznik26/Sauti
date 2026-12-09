/* Effect encoding/lifetime regression for classic and HQ PCM. */
#include "sauti_decoder.h"
#include "sauti_decoder_ym.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FRAMES=50, TOTAL=44100, DRUM=128, BASE=34+4+DRUM+3, SIZE=BASE+16*FRAMES+4 };
static void be32(uint8_t *p,uint32_t v){
 p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);
 p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;
}
static void fixture(uint8_t *p,int version,unsigned kind){
 memset(p,0,SIZE);
 memcpy(p,version==5?"YM5!LeOnArD!":"YM6!LeOnArD!",12);
 be32(p+12,FRAMES);p[21]=1;be32(p+22,2000000);p[27]=50;
 be32(p+34,DRUM);
 for(unsigned i=0;i<DRUM;i++)p[38+i]=(i&1u)?0:255;
 for(unsigned f=0;f<FRAMES;f++){
  uint8_t *r=p+BASE+16*f;
  r[7]=0x3f;r[13]=255;
 }
 uint8_t *r=p+BASE;
 if(kind==1){
  /* YM5 dedicated drum slot vs YM6 typed drum slot. */
  r[3]=version==5?0x10:0x50;r[8]=0x80;r[15]=100;
  /* R8 timer prescaler, low five bits = sample 0. */
 }else{
  r[1]=(uint8_t)(0x10u+(kind<<6));r[6]=0x80;r[14]=50;r[8]=15;
 }
 if(kind==3){
  r[8]=12;r[9]=16;r[11]=40;r[13]=12;
  for(unsigned f=1;f<FRAMES;f++){
   uint8_t *q=p+BASE+16*f;q[9]=16;q[11]=40;
   if(f==1)q[13]=12;
  }
 }
 memcpy(p+BASE+16*FRAMES,"End!",4);
}
static void decode(const uint8_t *song,float *out){
 SautiDecoder d={0};const SautiDecoderOps *ops[]={&sauti_decoder_ym_ops};
 assert(sauti_legacy_decoder_open(&d,ops,1,song,SIZE));
 assert(d.info.sample_rate==44100&&d.info.total_frames==TOTAL);
 assert(sauti_legacy_decoder_read(&d,out,TOTAL)==TOTAL);
 for(size_t i=0;i<TOTAL;i++)assert(out[i]>=-1.0f&&out[i]<=1.0f);
 const unsigned jumps[]={0,881,882,2000,11000,43000};
 for(unsigned i=0;i<sizeof(jumps)/sizeof(jumps[0]);i++){
  float tmp[127];assert(sauti_legacy_decoder_seek(&d,jumps[i]));
  assert(sauti_legacy_decoder_read(&d,tmp,127)==127);
  assert(!memcmp(tmp,out+jumps[i],sizeof tmp));
 }
 sauti_legacy_decoder_close(&d);
}
static double energy(const float *p,size_t a,size_t b){
 double sum=0;for(size_t i=a;i<b;i++)sum+=(double)p[i]*p[i];
 return sum;
}
int main(void){
 uint8_t a[SIZE],b[SIZE];
 float *x=malloc(TOTAL*sizeof(float)),*y=malloc(TOTAL*sizeof(float));
 assert(x&&y);
 for(unsigned kind=0;kind<2;kind++){
  fixture(a,5,kind);fixture(b,6,kind);
  decode(a,x);decode(b,y);
  assert(!memcmp(x,y,TOTAL*sizeof(float)));
  assert(energy(x,0,882)>0.0001);
  if(kind==1){
   /* Drum continues beyond triggering VBL and eventually exhausts. */
   assert(energy(x,882,8000)>0.0001);
  }else{
   /* No renewed SID command: no modulation in following frames. */
   assert(energy(x,22050,TOTAL)<1e-8);
  }
  assert(energy(x,33075,TOTAL)<1e-8);
 }
 /* YM5 restart bit is not a YM6 drum type. First activation already
  * starts the timer; setting this bit must not change the first run. */
 fixture(a,5,0);memcpy(b,a,SIZE);b[BASE+1]|=0x40;
 decode(a,x);decode(b,y);assert(!memcmp(x,y,TOTAL*sizeof(float)));
 /* Sinus SID must stop without renewal. */
 fixture(a,6,2);decode(a,x);
 assert(energy(x,0,882)>0.0001);
 assert(energy(x,22050,TOTAL)<1e-8);
 /* Buzzer stops at next VBL. Both streams explicitly reset the envelope
  * there; after FIR/DC transient the results converge. */
 fixture(a,6,3);memcpy(b,a,SIZE);b[BASE+1]=0;b[BASE+14]=0;
 decode(a,x);decode(b,y);
 assert(memcmp(x,y,882*sizeof(float)));
 for(size_t i=22050;i<TOTAL;i++){
  double delta=(double)x[i]-y[i];assert(delta>-0.000001&&delta<0.000001);
 }
 free(x);free(y);
 puts("PASS: YM5/YM6 effect encoding, SID/buzzer lifetime, drum continuation, PCM and seek");
 return 0;
}
