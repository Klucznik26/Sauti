/* Optional independent timer IRQST versus physical IRQ-pad oracle.
 * C012294 is supplied externally. No internal state/phase injection.
 * Only implemented timer masks (bits 0/1/2), not serial/keyboard IRQ. */
#include "c012294.h"
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint64_t observations,clocks;
static void compare(ad_pokey *r,const Atari8Pokey *p,unsigned setup,unsigned phase)
{
 uint8_t status;CHECK(atari8_pokey_read(p,14,&status));
 if(((status^ad_pokey_read(r,R_IRQST))&7u)||atari8_pokey_irq(p)!=ad_pokey_irq_asserted(r)){
  fprintf(stderr,"FAIL timer IRQ pad: setup=%u phase=%u status=%02x/%02x pin=%u/%u\n",
   setup,phase,status,ad_pokey_read(r,R_IRQST),atari8_pokey_irq(p),ad_pokey_irq_asserted(r));exit(1);
 }
 ++observations;
}
static void write_pair(ad_pokey *r,Atari8Pokey *p,unsigned reg,unsigned value)
{ad_pokey_write(r,reg,value);CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value));}
static void step(ad_pokey *r,Atari8Pokey *p,unsigned setup,unsigned phase)
{ad_pokey_advance(r,1);atari8_pokey_step(p,1);++clocks;compare(r,p,setup,phase);}
static void slow_timers(unsigned first_case)
{
 const unsigned ctl[]={0,1,0x10,0x11,8,9},mask[]={1,1,2,2,4,4};
 const unsigned freq[]={0,1,7,12,31};
 unsigned cases=0;uint64_t start_clocks=clocks,start_observations=observations;
 for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned source=0;source<6;++source)
 for(unsigned f=0;f<5;++f)for(unsigned phase=0;phase<8;++phase)
 for(unsigned order=0;order<2;++order){
  ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,ntsc?1789773:1773447,48000);
  atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
  /* Legal controlled Init, not either model's unspecified cold phase. */
  write_pair(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
  write_pair(&r,&p,8,0);
  for(unsigned ch=0;ch<4;++ch){write_pair(&r,&p,2*ch,7);write_pair(&r,&p,2*ch+1,0);}
  write_pair(&r,&p,15,3);write_pair(&r,&p,9,0);
  ad_pokey_advance(&r,4+phase);atari8_pokey_step(&p,4+phase);
  write_pair(&r,&p,8,ctl[source]);
  for(unsigned ch=0;ch<4;++ch){write_pair(&r,&p,2*ch,ch%2?0:freq[f]);write_pair(&r,&p,2*ch+1,0xaf);}
  if(order)write_pair(&r,&p,14,mask[source]);
  write_pair(&r,&p,9,0);
  if(!order)write_pair(&r,&p,14,mask[source]);
  bool reference_seen=false,native_seen=false;
  for(unsigned t=0;t<10000;++t){
   if(t==100+phase)write_pair(&r,&p,9,0);
   if(t==5000||t==7000){write_pair(&r,&p,14,0);compare(&r,&p,first_case+cases,t);}
   if(t==5001||t==7000){write_pair(&r,&p,14,mask[source]);compare(&r,&p,first_case+cases,t);}
   step(&r,&p,first_case+cases,t);
   reference_seen|=ad_pokey_irq_asserted(&r);native_seen|=atari8_pokey_irq(&p);
  }
  CHECK(reference_seen&&native_seen);++cases;
 }
 printf("PASS: slow timer IRQ pad: %u configurations, %llu observed clocks, %llu IRQST/pin observations; PAL/NTSC 64k/15k timer1 and slow joined timer2/4, Init, live STIMER, enable ordering, acknowledgement/re-enable and same-clock writes\n",cases,(unsigned long long)(clocks-start_clocks),(unsigned long long)(observations-start_observations));
}
/* SAP B: re-arm a fast joined timer 4, then change AUDF3/4 around
 * the next reload. Use the first observed pad edge as the time origin. */
static unsigned timer4_reload(unsigned first_case)
{
 unsigned cases=0;
 for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned delay=24;delay<=44;++delay)
 for(unsigned gap=6;gap<=9;++gap)for(unsigned high_first=0;high_first<2;++high_first){
  ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,ntsc?1789773:1773447,48000);
  atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
  write_pair(&r,&p,15,0);ad_pokey_advance(&r,64);atari8_pokey_step(&p,64);
  write_pair(&r,&p,8,0x28);write_pair(&r,&p,4,27);write_pair(&r,&p,6,0);
  write_pair(&r,&p,15,3);write_pair(&r,&p,9,0);write_pair(&r,&p,14,4);
  unsigned id=first_case+cases;
  for(unsigned t=0;t<100&&!ad_pokey_irq_asserted(&r);++t)step(&r,&p,id,t);
  CHECK(ad_pokey_irq_asserted(&r));
  /* In this setup the last effective write is at 32 for the pad
   * edge at 34. Test both byte orders and gaps spanning refresh stalls. */
  unsigned low=high_first?delay:delay-gap,high=high_first?delay-gap:delay;
  unsigned expected=34u+7u+(low<=32u?0x66u:27u)+(high<=32u?0x3500u:0u);
  for(unsigned t=1;t<=expected;++t){
   step(&r,&p,id,t);
   if(t==8||t==42)write_pair(&r,&p,14,0);
   if(t==14||t==48)write_pair(&r,&p,14,4);
   if(t==low)write_pair(&r,&p,4,0x66);
   if(t==high)write_pair(&r,&p,6,0x35);
   if(t==34)CHECK(ad_pokey_irq_asserted(&r));
   if(t>48)CHECK(ad_pokey_irq_asserted(&r)==(t==expected));
  }
  ++cases;
 }
 printf("PASS: SAP joined timer 4 reload: %u PAL/NTSC cases, IRQEN re-arm and split AUDF3/4 writes around reload\n",cases);
 return cases;
}
int main(void)
{
 const unsigned freq[]={0,1,7,31,255};unsigned cases=0;
 for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned source=0;source<4;++source)
 for(unsigned f=0;f<5;++f)for(unsigned phase=0;phase<8;++phase)
 for(unsigned rewrite=0;rewrite<4;++rewrite){
  /* Timer 1, joined timer 2, joined timer 4, then timer 1+4 together. */
  const unsigned ctl[]={0x40,0x50,0x28,0x68},mask[]={1,2,4,5};
  ad_pokey r;Atari8Pokey p;ad_pokey_init(&r,ntsc?1789773:1773447,48000);
  atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
  write_pair(&r,&p,15,0);for(unsigned t=0;t<64;++t)step(&r,&p,cases,t);
  write_pair(&r,&p,8,ctl[source]);
  for(unsigned ch=0;ch<4;++ch){write_pair(&r,&p,2*ch,(ch==0||ch==2)?freq[f]:0);write_pair(&r,&p,2*ch+1,0xaf);}
  write_pair(&r,&p,15,3);write_pair(&r,&p,9,0);write_pair(&r,&p,14,mask[source]);
  /* The selected fast sources must all have latched before acknowledging. */
  unsigned t;for(t=0;t<100000;++t){step(&r,&p,cases,t);if((r.IRQST&mask[source])==mask[source])break;}
  CHECK(t<100000&&atari8_pokey_irq(&p));
  for(unsigned i=0;i<phase;++i)step(&r,&p,cases,i);
  unsigned keep=source==3?(rewrite&1u?1u:4u):0;
  write_pair(&r,&p,14,keep);compare(&r,&p,cases,0);
  /* Neither a read nor zero clocks advances a physical pad. */
  ad_pokey_advance(&r,0);atari8_pokey_step(&p,0);compare(&r,&p,cases,0);
  Atari8Pokey saved=p;CHECK(!atari8_pokey_write(&p,14,0x80)&&!memcmp(&p,&saved,sizeof p));
  if(rewrite>=2){write_pair(&r,&p,14,mask[source]);compare(&r,&p,cases,0);write_pair(&r,&p,14,keep);compare(&r,&p,cases,0);}
  for(unsigned i=0;i<5;++i)step(&r,&p,cases,i+1);
  /* Re-enable live counters without retroactively latching a disabled event. */
  write_pair(&r,&p,14,mask[source]);compare(&r,&p,cases,0);
  for(unsigned i=0;i<600;++i){
   if(i==2||i==11||i==127){write_pair(&r,&p,14,0);compare(&r,&p,cases,i);}
   if(i==3||i==13||i==128){write_pair(&r,&p,14,mask[source]);compare(&r,&p,cases,i);}
   step(&r,&p,cases,i+1);
  }
  ++cases;
 }
 printf("PASS: timer IRQ pad: %u configurations, %llu clocks, %llu observations; PAL/NTSC, timer 1/2/4 and combined sources, IRQEN acknowledgement/re-enable/same-clock rewrites, zero clocks and rejected writes; IRQST immediate, pad until next clock\n",cases,(unsigned long long)clocks,(unsigned long long)observations);
 cases+=timer4_reload(cases);
 slow_timers(cases);
 return 0;
}
