/* Register-driven borrow/join/selector/split regression. Expected hashes
 * are generated exclusively by the separately supplied C012294 model. */
#include "../src/decoders/retro/atari8/atari8_pokey.h"
#include "atari8_pokey_transition_deadline_cases.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TRANSITION_REFERENCE
#include "c012294.h"
static unsigned active_case,active_clock;
#else
#include "atari8_pokey_transition_deadline_goldens.h"
typedef char GoldenCount[(sizeof transition_goldens/sizeof transition_goldens[0] ==
                         sizeof transition_cases/sizeof transition_cases[0]) ? 1 : -1];
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); exit(2); } } while (0)
typedef struct {
    Atari8Pokey native;
#ifdef TRANSITION_REFERENCE
    ad_pokey reference;
#endif
} Run;
static void wr(Run *r,unsigned reg,unsigned value)
{
    CHECK(atari8_pokey_write(&r->native,(uint8_t)reg,(uint8_t)value));
#ifdef TRANSITION_REFERENCE
    ad_pokey_write(&r->reference,reg,value);
#endif
}
static uint64_t digest(uint64_t h,unsigned bits,unsigned level,unsigned irq)
{
    h^=bits;h*=UINT64_C(1099511628211);h^=level;h*=UINT64_C(1099511628211);
    h^=irq;return h*UINT64_C(1099511628211);
}
static uint64_t step(Run *r,uint64_t h,unsigned mask,bool golden)
{
    atari8_pokey_step(&r->native,1);unsigned bits=0;uint8_t irq;
    for(unsigned ch=0;ch<4;++ch)bits|=r->native.output[ch]<<ch;
    bits|=r->native.filter_latch[0]<<4;bits|=r->native.filter_latch[1]<<5;
    CHECK(atari8_pokey_read(&r->native,14,&irq));
    unsigned level=atari8_pokey_level(&r->native);
#ifdef TRANSITION_REFERENCE
    ad_pokey_advance(&r->reference,1);unsigned reference_bits=0,reference_level=0;
    for(unsigned ch=0;ch<4;++ch){
        reference_bits|=r->reference.out[ch]<<ch;
        if((r->reference.AUDC[ch]&16u)||(r->reference.out[ch]^
           (ch<2?r->reference.highpass_latch[ch]:0)))reference_level+=r->reference.AUDC[ch]&15u;
    }
    reference_bits|=r->reference.highpass_latch[0]<<4;reference_bits|=r->reference.highpass_latch[1]<<5;
    unsigned reference_irq=ad_pokey_read(&r->reference,R_IRQST);
    if(!golden&&(bits!=reference_bits||level!=reference_level||((irq^reference_irq)&mask)!=0)){
        fprintf(stderr,"FAIL reference transition case=%u clock=%u bits=%u/%u level=%u/%u IRQ=%u/%u mask=%u\n",
                active_case,active_clock,bits,reference_bits,level,reference_level,irq,reference_irq,mask);
        exit(1);
    }
    ++active_clock;
    return digest(h,reference_bits,reference_level,reference_irq&mask);
#else
    (void)golden;return digest(h,bits,level,irq&mask);
#endif
}
#ifdef TRANSITION_REFERENCE
int main(int argc,char **argv)
#else
int main(void)
#endif
{
    bool golden=false;
#ifdef TRANSITION_REFERENCE
    if(argc!=2)return 2;
    golden=!strcmp(argv[1],"--golden");
    if(!golden&&strcmp(argv[1],"--regression"))return 2;
#endif
    unsigned cases=0;uint64_t clocks=0;
    for(unsigned ntsc=0;ntsc<(golden?1u:2u);++ntsc)
    for(unsigned i=0;i<sizeof transition_cases/sizeof transition_cases[0];++i){
        const TransitionCase *c=&transition_cases[i];Run r;
#ifdef TRANSITION_REFERENCE
        active_case=i;active_clock=0;
#endif
        atari8_pokey_reset(&r.native,ntsc!=0);r.native.experimental_stimer=true;
#ifdef TRANSITION_REFERENCE
        ad_pokey_init(&r.reference,ntsc?1789773:1773447,48000);
#endif
        wr(&r,15,0);atari8_pokey_step(&r.native,64);
#ifdef TRANSITION_REFERENCE
        ad_pokey_advance(&r.reference,64);
#endif
        unsigned low=2*c->pair,mask=c->pair?4u:3u;
        unsigned before=c->slow|c->filter;
        if(c->kind==2u)before|=c->pair?0x28u:0x50u;
        wr(&r,8,before);
        for(unsigned ch=0;ch<4;++ch){
            wr(&r,2*ch,ch==low?c->low:ch==low+1?c->high:7);
            wr(&r,2*ch+1,(c->mode<<5)|15u);
        }
        wr(&r,15,3);wr(&r,9,0);wr(&r,14,mask);
        uint64_t h=UINT64_C(14695981039346656037);
        for(unsigned t=0;t<c->pre;++t)h=step(&r,h,0,golden);
        if(c->mutation){
            wr(&r,2*low,c->mutation==1u?255u-c->low:c->low);
            wr(&r,2*(low+1),(c->high+20u)&255u);
        }
        wr(&r,14,0);wr(&r,14,mask);
        unsigned after=c->slow|c->filter;
        if(c->kind==0u||c->kind==3u)after|=c->pair?0x28u:0x50u;
        else if(c->kind==1u)after=(after^1u)|(c->pair?8u:16u);
        wr(&r,8,after);
        if(c->kind==3u){
            for(unsigned t=0;t<c->gap;++t)h=step(&r,h,mask,golden);
            unsigned final=(c->slow|c->filter)^((c->target&4u)?1u:0u);
            if(c->target&1u)final|=c->pair?0x08u:0x10u;
            if(c->target&2u)final|=c->pair?0x20u:0x40u;
            if(c->stimer==1u)wr(&r,9,0);
            wr(&r,8,final);
            if(c->stimer==2u)wr(&r,9,0);
        }
        unsigned post=c->kind==1u?80000u:1200u;
        for(unsigned t=0;t<post;++t)h=step(&r,h,mask,golden);
        clocks+=c->pre+post+(c->kind==3u?c->gap:0u);
#ifndef TRANSITION_REFERENCE
        if(h!=transition_goldens[i]){
            fprintf(stderr,"FAIL transition case=%u kind=%u ntsc=%u actual=%016" PRIx64 " expected=%016" PRIx64 "\n",
                    i,c->kind,ntsc,h,transition_goldens[i]);return 1;
        }
#endif
        if(golden)printf("UINT64_C(0x%016" PRIx64 "),\n",h);
        ++cases;
    }
    if(!golden)printf("PASS: POKEY transition deadlines: %u PAL/NTSC cases, %" PRIu64 " clocks including preambles; raw4/filter2/digital level/selected IRQST, C012294-only goldens\n",cases,clocks);
    return 0;
}
