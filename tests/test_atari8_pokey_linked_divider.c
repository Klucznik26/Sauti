/* Register-driven simultaneous divider/linked-source regression.
 * Golden mode hashes only the external C012294 model, never Sauti state. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_linked_divider_cases.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
#include "c012294.h"
#else
#include "atari8_pokey_linked_divider_goldens.h"
typedef char GoldenCount[(sizeof linked_divider_goldens/sizeof *linked_divider_goldens ==
                         sizeof linked_divider_cases/sizeof *linked_divider_cases)?1:-1];
#endif
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(2); } } while(0)
typedef struct {
    Atari8Pokey native;
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
    ad_pokey reference;
#endif
} Run;

static void wr(Run *r,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(&r->native,(uint8_t)reg,(uint8_t)value));
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
    ad_pokey_write(&r->reference,reg,value);
#endif
}

static uint64_t step(Run *r,uint64_t hash,unsigned mask,bool golden,unsigned index,unsigned clock)
{
    unsigned bits=0,level;
    uint8_t irq;
    atari8_pokey_step(&r->native,1);
    for(unsigned ch=0;ch<4;++ch)bits|=r->native.output[ch]<<ch;
    bits|=r->native.filter_latch[0]<<4;bits|=r->native.filter_latch[1]<<5;
    level=atari8_pokey_level(&r->native);
    CHECK(atari8_pokey_read(&r->native,14,&irq));
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
    unsigned reference_bits=0,reference_level=0;
    ad_pokey_advance(&r->reference,1);
    for(unsigned ch=0;ch<4;++ch){
        reference_bits|=r->reference.out[ch]<<ch;
        if((r->reference.AUDC[ch]&16u)||(r->reference.out[ch]^
           (ch<2?r->reference.highpass_latch[ch]:0)))reference_level+=r->reference.AUDC[ch]&15u;
    }
    reference_bits|=r->reference.highpass_latch[0]<<4;reference_bits|=r->reference.highpass_latch[1]<<5;
    unsigned reference_irq=ad_pokey_read(&r->reference,R_IRQST);
    if(!golden&&(bits!=reference_bits||level!=reference_level||((irq^reference_irq)&mask)!=0)){
        fprintf(stderr,"FAIL linked divider case=%u clock=%u bits=%u/%u level=%u/%u IRQ=%u/%u\n",
                index,clock,bits,reference_bits,level,reference_level,irq&mask,reference_irq&mask);
        exit(1);
    }
    bits=reference_bits;level=reference_level;irq=(uint8_t)reference_irq;
#else
    (void)golden;(void)index;(void)clock;
#endif
    hash^=bits;hash*=UINT64_C(1099511628211);
    hash^=level;hash*=UINT64_C(1099511628211);
    hash^=irq&mask;return hash*UINT64_C(1099511628211);
}

#ifdef POKEY_LINKED_DIVIDER_REFERENCE
int main(int argc,char **argv)
#else
int main(void)
#endif
{
    bool golden=false;
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
    if(argc!=2)return 2;
    golden=!strcmp(argv[1],"--golden");
    if(!golden&&strcmp(argv[1],"--regression"))return 2;
#endif
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<(golden?1u:2u);++ntsc)
    for(unsigned i=0;i<sizeof linked_divider_cases/sizeof *linked_divider_cases;++i){
        const unsigned *c=linked_divider_cases[i];Run r;
        atari8_pokey_reset(&r.native,ntsc!=0);r.native.experimental_stimer=true;
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
        ad_pokey_init(&r.reference,ntsc?1789773:1773447,48000);
#endif
        wr(&r,15,0);atari8_pokey_step(&r.native,64);
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
        ad_pokey_advance(&r.reference,64);
#endif
        unsigned low=2*c[0],filters=c[1]?6u:0u,mask=c[0]?4u:3u;
        unsigned old=(c[0]?0x28u:0x50u)|filters|c[7];
        wr(&r,8,old);
        for(unsigned ch=0;ch<4;++ch){
            wr(&r,2*ch,ch==low?c[3]:ch==low+1?c[4]:7u);
            wr(&r,2*ch+1,(c[2]<<5)|15u);
        }
        wr(&r,15,3);wr(&r,9,0);wr(&r,14,mask);
        uint64_t hash=UINT64_C(14695981039346656037);
        for(unsigned t=0;t<c[5];++t){hash=step(&r,hash,mask,golden,i,t);++clocks;}
        unsigned target=(c[0]?0x08u:0x10u)|filters|(c[7]^1u);
        wr(&r,8,target);
        if(c[11]){
            for(unsigned t=0;t<c[10];++t){hash=step(&r,hash,mask,golden,i,c[5]+t);++clocks;}
            wr(&r,8,target&~4u);
            for(unsigned t=0;t<c[11];++t){hash=step(&r,hash,mask,golden,i,c[5]+c[10]+t);++clocks;}
            wr(&r,8,target);
        }else if(c[9]){
            for(unsigned t=0;t<c[8];++t){hash=step(&r,hash,mask,golden,i,c[5]+t);++clocks;}
            wr(&r,8,old);
        }
        for(unsigned t=0;t<c[6];++t){hash=step(&r,hash,mask,golden,i,c[5]+c[8]+c[10]+c[11]+t);++clocks;}
#ifdef POKEY_LINKED_DIVIDER_REFERENCE
        if(golden)printf(" UINT64_C(0x%016llx),\n",(unsigned long long)hash);
#else
        if(hash!=linked_divider_goldens[i]){
            fprintf(stderr,"FAIL linked divider case=%u ntsc=%u actual=%016llx expected=%016llx\n",
                    i,ntsc,(unsigned long long)hash,(unsigned long long)linked_divider_goldens[i]);
            return 1;
        }
#endif
        ++cases;
    }
    if(!golden)printf("PASS: simultaneous divider/linked-source: %u PAL/NTSC profiles, %llu clocks; raw4/filter2/digital level/selected IRQST, C012294 fingerprints\n",
                      cases,(unsigned long long)clocks);
    return 0;
}
