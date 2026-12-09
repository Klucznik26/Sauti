/* Independent direct-index YM2 Mad Max timer oracle at the HQ PCM boundary.
 * Only the FIR design is shared; source timing and convolution are separate. */
#include "sauti_decoder.h"
#include "sauti_decoder_ym.h"
#include "sauti_ym_fir.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FRAMES=50, TOTAL=44100, TRIGGER=5*882, HIGH_TOTAL=TOTAL*16 };
int main(void){
 const SautiDecoderOps *ops[]={&sauti_decoder_ym_ops};
 const unsigned timers[]={1,20,255};
 uint8_t song[4+14*FRAMES],bank_data[257];
 const SautiYm2Sample bank[]={{bank_data,sizeof bank_data}};
 double coeff[SAUTI_YM_TAPS];
 float *high=calloc(HIGH_TOTAL,sizeof(float)),*pcm=malloc(TOTAL*sizeof(float));
 assert(high&&pcm);
 sauti_ym_fir_coefficients(coeff);
 for(unsigned i=0;i<sizeof bank_data;i++)bank_data[i]=(uint8_t)(i*73u+17u);
 for(unsigned t=0;t<sizeof timers/sizeof timers[0];t++){
  memset(song,0,sizeof song);
  memcpy(song,"YM2!",4);
  for(unsigned f=0;f<FRAMES;f++){
   song[4+7*FRAMES+f]=0x3f;
   song[4+13*FRAMES+f]=0xff;
  }
  song[4+10*FRAMES+5]=0x80;
  song[4+12*FRAMES+5]=(uint8_t)timers[t];
  memset(high,0,HIGH_TOTAL*sizeof(float));
  for(unsigned n=TRIGGER*16;n<HIGH_TOTAL;n++){
   uint64_t index=(uint64_t)(n-TRIGGER*16)*614400u/((uint64_t)timers[t]*705600u);
   if(index>=sizeof bank_data)break;
   high[n]=(((float)bank_data[index]-128.0f)/384.0f)*0.5f;
  }
  SautiDecoder d={0};
  assert(sauti_legacy_decoder_open(&d,ops,1,song,sizeof song));
  assert(d.info.sample_rate==44100&&d.info.total_frames==TOTAL);
  assert(sauti_decoder_ym2_set_bank(&d,bank,1));
  assert(sauti_legacy_decoder_read(&d,pcm,TOTAL)==TOTAL);
  for(unsigned n=0;n<TOTAL;n++){
   double sum=0;
   for(unsigned k=0;k<SAUTI_YM_TAPS;k++){
    int j=(int)(n*16+k)-SAUTI_YM_HALF;
    if(j>=0&&j<HIGH_TOTAL)sum+=coeff[k]*(double)high[j];
   }
   assert(pcm[n]==(float)sum);
  }
  const unsigned jumps[]={0,TRIGGER-32,TRIGGER,TRIGGER+100,TRIGGER+5000};
  for(unsigned j=0;j<sizeof jumps/sizeof jumps[0];j++){
   float replay[127];
   assert(sauti_legacy_decoder_seek(&d,jumps[j]));
   assert(sauti_legacy_decoder_read(&d,replay,127)==127);
   assert(!memcmp(replay,pcm+jumps[j],sizeof replay));
  }
  sauti_legacy_decoder_close(&d);
 }
 free(high);free(pcm);
 puts("PASS: YM2 HQ Mad Max MFP/4, 132300 filtered PCM samples and seek");
 return 0;
}
