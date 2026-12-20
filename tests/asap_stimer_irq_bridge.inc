/* Append only to an externally obtained, pinned ASAP source copy.
 * Legal writes only; the ASAP timer schedule is read, never injected. */
#include <stdio.h>
#include "atari8_pokey.h"
#include "c012294.h"
static void triple_write(PokeyPair *a,ad_pokey *r,Atari8Pokey *p,int t,unsigned reg,unsigned value)
{
    PokeyPair_Poke(a,(int)reg,(int)value,t);
    ad_pokey_write(r,reg,value);
    if(!atari8_pokey_write(p,(uint8_t)reg,(uint8_t)value))exit(2);
}
int main(void)
{
    const unsigned controls[]={0x40,0x50,0x28},masks[]={1,2,4};
    unsigned failures=0;
    puts("ntsc,source,retrigger,first_sauti,first_c012,first_asap,first_sauti_pin,first_c012_pin,asap_scheduled_before_stimer,asap_scheduled_after_stimer,sauti_c012_status_mismatches");
    for(unsigned ntsc=0;ntsc<2;++ntsc)for(unsigned source=0;source<3;++source)
    for(unsigned retrigger=0;retrigger<2;++retrigger){
        PokeyPair *a=calloc(1,sizeof *a);if(!a)return 2;
        PokeyPair_Construct(a);PokeyPair_Initialize(a,ntsc!=0,false,48000);
        ad_pokey r;ad_pokey_init(&r,ntsc?1789773:1773447,48000);
        Atari8Pokey p;atari8_pokey_reset(&p,ntsc!=0);p.experimental_stimer=true;
        int first[3]={-1,-1,-1},pins[2]={-1,-1},before=-1,after=-1;unsigned bad=0;
        for(int t=0;t<=450;++t){
            if(t==0)triple_write(a,&r,&p,t,15,0);
            if(t==64){
                triple_write(a,&r,&p,t,8,0);
                for(unsigned ch=0;ch<4;++ch){triple_write(a,&r,&p,t,2*ch,7);triple_write(a,&r,&p,t,2*ch+1,0);}
                triple_write(a,&r,&p,t,15,3);triple_write(a,&r,&p,t,9,0);
            }
            if(t==100){
                triple_write(a,&r,&p,t,8,controls[source]);
                for(unsigned ch=0;ch<4;++ch){triple_write(a,&r,&p,t,2*ch,ch%2?0:31);triple_write(a,&r,&p,t,2*ch+1,0xaf);}
                triple_write(a,&r,&p,t,9,0);
            }
            if(t==300)triple_write(a,&r,&p,t,14,masks[source]);
            if(t==301&&retrigger){
                unsigned ch=source==0?0:source==1?1:3;
                before=a->basePokey.channels[ch].timerCycle;
                triple_write(a,&r,&p,t,9,0);
                after=a->basePokey.channels[ch].timerCycle;
            }
            Pokey_CheckIrq(&a->basePokey,t,0x800000);
            uint8_t status;if(!atari8_pokey_read(&p,14,&status))return 2;
            uint8_t rs=ad_pokey_read(&r,R_IRQST),as=(uint8_t)a->basePokey.irqst;
            if((status^rs)&7u)++bad;
            if(t>=300){
                if(first[0]<0&&!(status&masks[source]))first[0]=t;
                if(first[1]<0&&!(rs&masks[source]))first[1]=t;
                if(first[2]<0&&!(as&masks[source]))first[2]=t;
                if(pins[0]<0&&atari8_pokey_irq(&p))pins[0]=t;
                if(pins[1]<0&&ad_pokey_irq_asserted(&r))pins[1]=t;
            }
            if(t<450){ad_pokey_advance(&r,1);atari8_pokey_step(&p,1);}
        }
        printf("%u,%u,%u,%d,%d,%d,%d,%d,%d,%d,%u\n",ntsc,source,retrigger,first[0],first[1],first[2],pins[0],pins[1],before,after,bad);
        if(bad||first[0]<0||first[1]<0||first[2]<0)++failures;
        PokeyPair_Destruct(a);free(a);
    }
    return failures?1:0;
}
