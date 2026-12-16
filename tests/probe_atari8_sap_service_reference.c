/* Complete instruction-backed preserved service call versus original ASAP.
 * Raw/no-refresh, no DMA, known RAM: call ABI and accepted-IRQ boundary,
 * not equality of the two full event schedulers or analog PCM. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include "sap_service_oracle.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {Atari8Machine *m;SapServiceResult result;unsigned origin;uint16_t return_pc;} Observer;
static void capture(const Atari8Machine *m,SapServiceState *s,unsigned origin)
{
    s->pc=m->cpu.pc;s->a=m->cpu.a;s->x=m->cpu.x;s->y=m->cpu.y;s->sp=m->cpu.sp;s->p=m->cpu.p;
    s->cycles=(unsigned)m->master_cycles-origin;memcpy(s->stack,m->ram+0x100,256);
}
static void instruction(void *context,const Atari8Trace *t)
{
    Observer *o=context;if(t->pc==0x2100){
        if(!o->result.entries)capture(o->m,&o->result.entry,o->origin);
        ++o->result.entries;
    }
    if(o->return_pc&&t->pc==o->return_pc&&o->result.entries&&!o->result.returned.pc)
        capture(o->m,&o->result.returned,o->origin);
}
static void same(const SapServiceState *a,const SapServiceState *b)
{
    CHECK(a->pc==b->pc&&a->a==b->a&&a->x==b->x&&a->y==b->y&&a->sp==b->sp&&a->p==b->p);
    CHECK(a->cycles==b->cycles&&!memcmp(a->stack,b->stack,256));
}
int main(void)
{
    static const uint8_t code[][32]={
        {0xa9,0x99,0xa2,0x88,0xa0,0x77,0x38,0xf8,0xb8,0x60},
        {0x08,0x68,0x85,0x80,0xa9,0x55,0x60},
        {0xba,0x86,0x80,0xa9,0x11,0x48,0x68,0x60},
        {0xa5,0x80,0x49,0xff,0x85,0x80,0x60}
    };
    static const uint8_t masks[]={1,2,4,8,64,128};
    Atari8Sapb *decoder=calloc(1,sizeof *decoder);void *oracle=sap_service_oracle_new();CHECK(decoder&&oracle);
    Atari8Machine *m=&decoder->machine;unsigned cases=0,boundaries=0;
    for(unsigned boundary=0;boundary<2;++boundary)for(unsigned flags=0;flags<64;++flags)for(unsigned sp=0;sp<256;++sp)for(unsigned pattern=0;pattern<4;++pattern){
        SapServiceCase in={0};in.a=(uint8_t)(flags*37+sp);in.x=(uint8_t)(sp*53+pattern);in.y=(uint8_t)(flags*29+pattern*83);
        in.sp=(uint8_t)sp;in.p=ATARI8_CPU_U;in.phase=(flags*17+sp*3+pattern)%114;
        for(unsigned b=0;b<6;++b)if(flags&(1u<<b))in.p|=masks[b];
        if(boundary&&(in.p&ATARI8_CPU_I))continue;
        in.after_rti=boundary!=0;
        for(unsigned i=0;i<256;++i)in.stack[i]=(uint8_t)(i*13+sp+pattern);
        memcpy(in.code,code[pattern],32);
        SapServiceResult ref={0};sap_service_oracle_run(oracle,&in,&ref);
        CHECK(atari8_machine_init(m,(cases&1u)!=0,false,48000,false,NULL,NULL));
        m->sap_continuous=true; /* No host refresh in the raw oracle. */
        memcpy(m->ram+0x100,in.stack,256);CHECK(atari8_machine_load(m,0x2100,in.code,32));
        m->cpu.pc=0x2000;m->cpu.a=in.a;m->cpu.x=in.x;m->cpu.y=in.y;m->cpu.p=in.p;m->cpu.sp=in.sp;
        m->master_cycles=in.phase;Observer o={0};o.m=m;o.origin=in.phase;
        m->observe_instruction=instruction;m->observer_context=&o;
        if(boundary){
            m->cpu.pc=0x2300;m->cpu.p|=ATARI8_CPU_I;m->ram[0x2300]=0x40;
            m->ram[0x100u|((in.sp+1u)&255u)]=in.p;
            m->ram[0x100u|((in.sp+2u)&255u)]=0;
            m->ram[0x100u|((in.sp+3u)&255u)]=0x20;
            m->ram[0xfffe]=0;m->ram[0xffff]=0x22;m->ram[0x2200]=0x40;
            m->ram[0x2000]=0x4c;m->ram[0x2001]=0;m->ram[0x2002]=0x20;
            m->core.pokey[0].irq_enable=m->core.pokey[0].irq_pending=1;
            m->core.pokey[0].audf[0]=255;m->core.pokey[0].counter[0]=256;
            m->cpu.irq_line=true; /* IRQ held while RTI initially has I=1. */
            CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK&&m->cpu.irq_accepted);
            CHECK(m->cpu.pc==0x2000&&m->cpu.sp==(uint8_t)(in.sp+3u));
            decoder->info=(Atari8SapbInfo){.type='D',.player=0x2100,.has_player=true,.songs=1,.interval=228};
            decoder->status=ATARI8_SAPB_OK;decoder->selected_song=0;
            decoder->frame_restart=decoder->stack_service=true;decoder->next_deadline=m->master_cycles;
            decoder->intervals=decoder->missed_intervals=decoder->abandoned_calls=decoder->continuous_player_calls=0;
            o.return_pc=0x2200;
            CHECK(atari8_sapb_interval(decoder)==ATARI8_SAPB_OK&&!decoder->abandoned_calls);
            CHECK(o.result.returned.pc==0x2200&&o.result.entries==1&&ref.entries==1);
            ++boundaries;
        }else{
            CHECK(atari8_machine_sap_service(m,0x2100));
            unsigned steps;
            for(steps=0;steps<100;++steps){CHECK(atari8_machine_step(m)==ATARI8_MACHINE_OK);
                if(m->cpu.pc==0x2000&&m->cpu.sp==in.sp)break;}
            CHECK(steps<100&&o.result.entries==1&&ref.entries==1);
            capture(m,&o.result.returned,in.phase);
            CHECK(m->cpu.a==in.a&&m->cpu.x==in.x&&m->cpu.y==in.y&&m->cpu.p==in.p);
        }
        same(&o.result.entry,&ref.entry);same(&o.result.returned,&ref.returned);
        ++cases;
    }
    sap_service_oracle_free(oracle);free(decoder);
    printf("PASS: SAP-D stack service versus original ASAP: %u complete calls, all 64 flag combinations/256 SP values, four mutating bodies, exact entry/return registers, stack bytes and raw CPU cycles\n",cases-boundaries);
    printf("PASS: SAP-D accepted-IRQ boundary versus original ASAP: %u RTI/IRQ/call cases, full scheduler path, exact entry/return stack/registers/cycles\n",boundaries);
    return 0;
}
