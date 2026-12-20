/* Check the external oracle against a no-write control: two inverse
 * AUDCTL writes with no intervening clock. No Sauti state participates.
 * Diagnostic only: exit zero means the bounded audit finished. Counts are
 * evidence about this pinned model, not an assertion about physical bus writes.
 * Expected source: tests/atari8_pokey_reference_sources.json. */
#include "c012294.h"
#include <stdio.h>
static unsigned difference(ad_pokey *a,ad_pokey *b,unsigned mask){
 unsigned d=0,la=0,lb=0;
 for(unsigned ch=0;ch<4;++ch){if(a->out[ch]!=b->out[ch])d|=1u;
  if((a->AUDC[ch]&16u)||(a->out[ch]^(ch<2?a->highpass_latch[ch]:0)))la+=a->AUDC[ch]&15u;
  if((b->AUDC[ch]&16u)||(b->out[ch]^(ch<2?b->highpass_latch[ch]:0)))lb+=b->AUDC[ch]&15u;}
 for(unsigned ch=0;ch<2;++ch)if(a->highpass_latch[ch]!=b->highpass_latch[ch])d|=2u;
 if(la!=lb)d|=4u;
 if((ad_pokey_read(a,R_IRQST)^ad_pokey_read(b,R_IRQST))&mask)d|=8u;
 return d;
}
int main(void){
 const unsigned lows[]={0,7,255},highs[]={0,3};unsigned cases=0,bad=0,counts[2]={0,0},mismatches[2]={0,0};
 for(unsigned pair=0;pair<2;++pair)for(unsigned slow=0;slow<2;++slow)
 for(unsigned filter=0;filter<2;++filter)for(unsigned mode=0;mode<8;++mode)
 for(unsigned li=0;li<3;++li)for(unsigned hi=0;hi<2;++hi){
  ad_pokey base;ad_pokey_init(&base,1773447,48000);ad_pokey_write(&base,15,0);ad_pokey_advance(&base,64);
  unsigned low=pair*2,old=slow|(pair?0x28u:0x50u)|(filter?6u:0u),mask=pair?4u:3u;
  ad_pokey_write(&base,8,old);
  for(unsigned ch=0;ch<4;++ch){ad_pokey_write(&base,ch*2,ch==low?lows[li]:ch==low+1?highs[hi]:7);ad_pokey_write(&base,ch*2+1,(mode<<5)|15);}
  ad_pokey_write(&base,15,3);ad_pokey_write(&base,9,0);ad_pokey_write(&base,14,mask);
  for(unsigned t=0;t<370;++t){
   if(t>=256&&(t-256u)%4u==0u)for(unsigned mixed=0;mixed<2;++mixed){
    ad_pokey a=base,b=base;unsigned seen=0,first=0;
    ad_pokey_write(&b,8,old^(pair?0x20u:0x40u)^(mixed?1u:0u));ad_pokey_write(&b,8,old);
    for(unsigned k=0;k<1200;++k){ad_pokey_advance(&a,1);ad_pokey_advance(&b,1);unsigned d=difference(&a,&b,mask);if(d&&!seen)first=k;seen|=d;}
    if(seen){++bad;++mismatches[mixed];printf("CASE %u %u %u %u %u %u %u %u %u %u\n",pair,slow,filter,mode,li,hi,t,mixed,seen,first);}++cases;++counts[mixed];
   }
   ad_pokey_advance(&base,1);
  }
 }
 printf("CONTROL clock-only %u %u\nCONTROL clock-and-divider %u %u\nTOTAL %u %u\n",counts[0],mismatches[0],counts[1],mismatches[1],cases,bad);return 0;
}
