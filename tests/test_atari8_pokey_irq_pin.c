/* IRQST acknowledgement and physical-pad propagation are distinct.
 * Reference-derived one-clock boundary; no internal latch injection. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint8_t status(const Atari8Pokey *p)
{uint8_t v;CHECK(atari8_pokey_read(p,14,&v));return v;}
static void write_reg(Atari8Pokey *p,unsigned r,unsigned v)
{CHECK(atari8_pokey_write(p,(uint8_t)r,(uint8_t)v));}
int main(void)
{
 const unsigned ctl[]={0x40,0x50,0x28,0x68},mask[]={1,2,4,5},freq[]={0,1,7,31,255};
 unsigned cases=0;
 for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned stimer=0;stimer<2;++stimer)
 for(unsigned slow=0;slow<2;++slow)for(unsigned source=0;source<4;++source)
 for(unsigned f=0;f<5;++f){
  Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);
  CHECK(!atari8_pokey_irq(&p)&&status(&p)==255);
  p.experimental_stimer=stimer!=0;p.experimental_slow_irq=slow!=0;
  write_reg(&p,15,0);atari8_pokey_step(&p,64);write_reg(&p,8,ctl[source]);
  for(unsigned ch=0;ch<4;++ch){write_reg(&p,2*ch,(ch==0||ch==2)?freq[f]:0);write_reg(&p,2*ch+1,0xaf);}
  write_reg(&p,15,3);write_reg(&p,9,0);write_reg(&p,14,mask[source]);
  unsigned t;for(t=0;t<100000;++t){atari8_pokey_step(&p,1);if(((uint8_t)~status(&p)&mask[source])==mask[source])break;}
  CHECK(t<100000&&atari8_pokey_irq(&p));
  if(source==3){write_reg(&p,14,4);CHECK(status(&p)==0xfb&&atari8_pokey_irq(&p));atari8_pokey_step(&p,1);CHECK(atari8_pokey_irq(&p));}
  write_reg(&p,14,0);CHECK(status(&p)==255&&atari8_pokey_irq(&p));
  atari8_pokey_step(&p,0);CHECK(status(&p)==255&&atari8_pokey_irq(&p));
  Atari8Pokey before=p;
  CHECK(!atari8_pokey_write(&p,14,8)&&!memcmp(&p,&before,sizeof p));
  /* Same-clock enable cannot resurrect a cleared status or shorten hold. */
  write_reg(&p,14,mask[source]);CHECK(status(&p)==255&&atari8_pokey_irq(&p));
  write_reg(&p,14,0);CHECK(status(&p)==255&&atari8_pokey_irq(&p));
  Atari8Pokey clone=p;
  atari8_pokey_step(&p,1);atari8_pokey_step(&clone,1);
  CHECK(!memcmp(&p,&clone,sizeof p)&&status(&p)==255&&!atari8_pokey_irq(&p));
  write_reg(&p,14,mask[source]);CHECK(status(&p)==255&&!atari8_pokey_irq(&p));
  for(t=0;t<100000;++t){atari8_pokey_step(&p,1);if(status(&p)!=255)break;}
  CHECK(t<100000&&atari8_pokey_irq(&p));
  write_reg(&p,14,0);CHECK(atari8_pokey_irq(&p));atari8_pokey_reset(&p,ntsc!=0);
  CHECK(status(&p)==255&&!atari8_pokey_irq(&p));
  ++cases;
 }
 printf("PASS: IRQST/pad boundary: %u configurations; all timer sources/combined, PAL/NTSC, default/experimental clocks, immediate status, next-clock IRQEN pad release, zero clocks, repeated/rejected writes, copied state, re-enable and reset\n",cases);
 return 0;
}
