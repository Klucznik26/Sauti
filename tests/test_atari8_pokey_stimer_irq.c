/* IRQEN-before-STIMER regression. Absolute cycles and first IRQ edges were
 * independently checked with pinned C012294; ASAP keeps an older scheduled
 * timerCycle across the second STIMER and is not the golden for this case.
 * This test deliberately selects physical STIMER, not the legacy default. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %u: %s\n",(unsigned)__LINE__,#x);exit(1);}}while(0)
static void write_reg(Atari8Pokey *p,unsigned reg,unsigned value)
{CHECK(atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value));}
int main(void)
{
    const unsigned controls[]={0x40,0x50,0x28},masks[]={1,2,4};
    const unsigned first_irq[3][2]={{314,340},{332,343},{332,343}};
    unsigned cases=0,observations=0;
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned source=0;source<3;++source)
    for(unsigned retrigger=0;retrigger<2;++retrigger){
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        for(unsigned t=0;t<=450;++t){
            if(t==0)write_reg(&p,15,0);
            if(t==64){
                write_reg(&p,8,0);
                for(unsigned ch=0;ch<4;++ch){write_reg(&p,2*ch,7);write_reg(&p,2*ch+1,0);}
                write_reg(&p,15,3);write_reg(&p,9,0);
            }
            if(t==100){
                write_reg(&p,8,controls[source]);
                for(unsigned ch=0;ch<4;++ch){write_reg(&p,2*ch,ch%2?0:31);write_reg(&p,2*ch+1,0xaf);}
                write_reg(&p,9,0);
            }
            if(t==300)write_reg(&p,14,masks[source]);
            if(t==301&&retrigger)write_reg(&p,9,0);
            uint8_t status;CHECK(atari8_pokey_read(&p,14,&status));
            bool asserted=t>=first_irq[source][retrigger];
            CHECK((status&7u)==(asserted?(7u^masks[source]):7u));
            CHECK(atari8_pokey_irq(&p)==asserted);
            ++observations;
            if(t<450)atari8_pokey_step(&p,1);
        }
        ++cases;
    }
    printf("PASS: IRQEN before physical STIMER: %u configurations, %u exact IRQST/pin observations; PAL/NTSC timer1/2/4, retrigger/control, independent C012294 deadlines\n",cases,observations);
    return 0;
}
