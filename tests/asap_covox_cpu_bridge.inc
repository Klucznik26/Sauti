/* Appended only to a disposable copy of externally supplied asap.c. It
 * exposes the original CPU's device-write timestamps without executing the
 * audio renderer. No reference implementation is bundled in Sauti. */
#include "covox_cpu_oracle.h"
#include <limits.h>
static CovoxCpuResult *covox_oracle_result;
static void ASAP_PokeHardware(ASAP *self,int addr,int data)
{
    if((addr&0xff00)!=0xd600||!covox_oracle_result)abort();
    CovoxCpuResult *r=covox_oracle_result;if(r->count>=4)abort();
    r->writes[r->count++]=(CovoxCpuWrite){(unsigned)self->cpu.cycle,(uint16_t)addr,(uint8_t)data};
    /* CPU-only observer: leave backing RAM unchanged, as the real COVOX
     * branch does. Avoid the unrelated reconstruction filter and scheduler. */
}
void *covox_cpu_oracle_new(void)
{
    ASAP *s=calloc(1,sizeof *s);if(s)s->cpu.asap=s;return s;
}
void covox_cpu_oracle_free(void *state){free(state);}
void covox_cpu_oracle_run(void *state,const CovoxCpuCase *in,CovoxCpuResult *out)
{
    ASAP *s=state;Cpu6502 *c=&s->cpu;memset(out,0,sizeof *out);covox_oracle_result=out;
    c->cycle=(int)in->phase;c->pc=in->pc;c->a=in->a;c->x=in->x;c->y=in->y;c->s=0xfd;
    c->nz=1;c->c=in->carry;c->vdi=4;s->nextEventCycle=INT_MAX;
    memcpy(c->memory+in->pc,in->code,3);c->memory[in->target]=in->old;
    if(in->indirect){c->memory[in->zp]=(uint8_t)in->pointer;c->memory[(in->zp+1u)&255u]=(uint8_t)(in->pointer>>8);}
    Cpu6502_DoFrame(c,(int)in->phase+1);
    out->cycles=(unsigned)c->cycle-in->phase;out->pc=(uint16_t)c->pc;
    out->a=(uint8_t)c->a;out->x=(uint8_t)c->x;out->y=(uint8_t)c->y;out->sp=(uint8_t)c->s;out->ram=c->memory[in->target];
    covox_oracle_result=NULL;
}
