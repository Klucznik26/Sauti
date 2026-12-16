/* Appended only to a disposable external ASAP C copy. Original service
 * injection and CPU instructions remain intact; no renderer/scheduler runs. */
#include "sap_service_oracle.h"
#include <limits.h>
static SapServiceResult *service_result;
static unsigned service_origin;
static void service_capture(Cpu6502 *c,SapServiceState *s)
{
    s->pc=(uint16_t)c->pc;s->a=(uint8_t)c->a;s->x=(uint8_t)c->x;
    s->y=(uint8_t)c->y;s->sp=(uint8_t)c->s;
    s->p=(uint8_t)(0x20|c->vdi|c->c|((c->nz|c->nz>>1)&0x80)|((c->nz&255)==0?2:0));
    s->cycles=(unsigned)c->cycle-service_origin;memcpy(s->stack,c->memory+0x100,256);
}
static void sap_service_observe(Cpu6502 *c)
{
    if(service_result&&c->pc==0x2100){
        if(!service_result->entries)service_capture(c,&service_result->entry);
        ++service_result->entries;
    }
}
void *sap_service_oracle_new(void)
{ASAP *s=calloc(1,sizeof *s);if(s)s->cpu.asap=s;return s;}
void sap_service_oracle_free(void *s){free(s);}
void sap_service_oracle_run(void *state,const SapServiceCase *in,SapServiceResult *out)
{
    ASAP *s=state;Cpu6502 *c=&s->cpu;memset(out,0,sizeof *out);memset(c->memory,0,sizeof c->memory);
    memcpy(c->memory+0x100,in->stack,256);memcpy(c->memory+0x2100,in->code,32);
    c->pc=0x2000;c->a=in->a;c->x=in->x;c->y=in->y;c->s=in->sp;
    c->nz=((in->p&128)<<1)+(~in->p&2);c->c=in->p&1;c->vdi=in->p&76;
    c->cycle=(int)in->phase;s->nextEventCycle=INT_MAX;
    s->pokeys.basePokey.irqst=s->pokeys.extraPokey.irqst=0xff;
    service_origin=in->phase;service_result=out;
    if(in->after_rti){
        /* Original ASAP performs CheckIrq within RTI, before its caller
         * can inject another service. Keep that implementation intact. */
        c->pc=0x2300;c->vdi|=4;c->memory[0x2300]=0x40;
        c->memory[0x100+((in->sp+1u)&255u)]=in->p;
        c->memory[0x100+((in->sp+2u)&255u)]=0;
        c->memory[0x100+((in->sp+3u)&255u)]=0x20;
        c->memory[0xfffe]=0;c->memory[0xffff]=0x22;c->memory[0x2200]=0x40;
        s->pokeys.basePokey.irqst=0xfe;
        Cpu6502_DoFrame(c,c->cycle+1);
        if(c->pc!=0x2200||c->s!=in->sp)abort();
    }
    int return_pc=c->pc,return_sp=c->s;
    ASAP_Call6502PreservingRegisters(s,0x2100);
    for(unsigned steps=0;steps<100;++steps){
        Cpu6502_DoFrame(c,c->cycle+1);
        if(c->pc==return_pc&&c->s==return_sp){service_capture(c,&out->returned);service_result=NULL;return;}
    }
    abort();
}
