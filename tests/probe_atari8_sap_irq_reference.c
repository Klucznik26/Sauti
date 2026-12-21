/* Optional actual SAP-D CPU-boundary IRQ witness against external C012294.
 * Reference state/IRQ never feeds back into the CPU. Compare only after
 * the first guest STIMER+4; the preceding cold phase remains unverified.
 * Not a second CPU, PCM oracle or complete power-on model.
 * Exit 0: equal observed boundaries; 1: differences; 2: invalid/unsupported
 * input, decoding fault or missing meaningful IRQ/STIMER observations.
 * A valid but inactive window emits a summary with code 2; differences
 * take priority even when only the native CPU observes an IRQ. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include "c012294.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    Atari8Machine *machine;
    ad_pokey reference;
    uint64_t cycle,first_stimer,writes,checks,status_bad,pad_bad,cpu_bad;
    uint64_t first_bad,first_reference_irq,first_native_irq;
    unsigned timer_mask;
    bool unsupported;
} Witness;
static void advance(Witness *w,uint64_t cycle)
{
    if(w->unsupported)return;
    if(cycle<w->cycle||cycle-w->cycle>UINT32_MAX){w->unsupported=true;return;}
    ad_pokey_advance(&w->reference,(uint32_t)(cycle-w->cycle));w->cycle=cycle;
}
static void write_event(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{
    Witness *w=context;advance(w,cycle);if(w->unsupported)return;
    unsigned reg=address&15u;
    /* Preserve raw writes: non-timer sources require their own profile. */
    if(reg==14u&&(value&0xf8u)){w->unsupported=true;return;}
    ad_pokey_write(&w->reference,reg,value);++w->writes;
    if(reg==9u&&!w->first_stimer)w->first_stimer=cycle;
    if(reg==14u)w->timer_mask|=value&7u;
}
static void instruction_event(void *context,const Atari8Trace *t)
{
    Witness *w=context;advance(w,t->cycle);
    if(w->unsupported||!w->first_stimer||t->cycle<w->first_stimer+4u)return;
    uint8_t status;
    if(!atari8_pokey_read(&w->machine->core.pokey[0],14,&status)){w->unsupported=true;return;}
    bool irq=ad_pokey_irq_asserted(&w->reference);
    bool native=atari8_pokey_irq(&w->machine->core.pokey[0]);
    bool bad_status=((status^ad_pokey_read(&w->reference,R_IRQST))&7u)!=0;
    bool bad_pad=irq!=native,bad_cpu=irq!=t->irq;
    ++w->checks;w->status_bad+=bad_status;w->pad_bad+=bad_pad;w->cpu_bad+=bad_cpu;
    if((bad_status||bad_pad||bad_cpu)&&!w->first_bad)w->first_bad=t->cycle;
    if(irq&&!w->first_reference_irq)w->first_reference_irq=t->cycle;
    if(native&&!w->first_native_irq)w->first_native_irq=t->cycle;
}
int main(int argc,char **argv)
{
    if(argc!=4||(strcmp(argv[3],"legacy")&&strcmp(argv[3],"physical")))return 2;
    char *end;errno=0;unsigned long intervals=strtoul(argv[2],&end,10);
    if(errno||!*argv[2]||*end||argv[2][0]=='-'||!intervals||intervals>100000u)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    if(fseek(f,0,SEEK_END)){fclose(f);return 2;}
    long size=ftell(f);if(size<=0||size>8L*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return 2;}
    uint8_t *data=malloc((size_t)size);if(!data){fclose(f);return 2;}
    bool read_ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if(fclose(f))read_ok=false;
    Atari8SapbInfo info;
    if(!read_ok||atari8_sapb_parse(data,(size_t)size,&info)!=ATARI8_SAPB_OK||info.type!='D'||info.stereo){free(data);return 2;}
    Atari8Sapb *s=calloc(1,sizeof *s);Witness *w=calloc(1,sizeof *w);
    if(!s||!w){free(s);free(w);free(data);return 2;}
    unsigned flags=info.has_player?ATARI8_TIMING_SERVICE_STACK:0u;
    if(!strcmp(argv[3],"physical"))flags|=ATARI8_TIMING_STIMER;
    Atari8SapbResult result=atari8_sapb_open_model(s,data,(size_t)size,0,48000,NULL,NULL,info.has_player,flags);
    free(data);
    if(result!=ATARI8_SAPB_OK||s->machine.master_cycles){free(s);free(w);return 2;}
    w->machine=&s->machine;ad_pokey_init(&w->reference,s->machine.pcm.clock_hz,48000);
    /* Native SAP starts with the documented OS-style SKCTL=3. C012294's
     * raw constructor holds SKCTL=0; apply the same visible register
     * baseline at time zero, without copying counters or clock phases. */
    if(s->machine.core.pokey[0].skctl!=3u){free(s);free(w);return 2;}
    ad_pokey_write(&w->reference,W_SKCTL,3u);
    s->machine.observe_instruction=instruction_event;s->machine.observe_pokey_write=write_event;s->machine.observer_context=w;
    for(unsigned long i=0;i<intervals;++i){
        result=atari8_sapb_interval(s);
        if(result!=ATARI8_SAPB_OK||w->unsupported)break;
    }
    if(result!=ATARI8_SAPB_OK||w->unsupported||!w->checks||!w->timer_mask||!w->first_stimer){
        fprintf(stderr,"Invalid witness: SAP=%u unsupported=%u checks=%" PRIu64 " mask=%u STIMER=%" PRIu64 "\n",(unsigned)result,(unsigned)w->unsupported,w->checks,w->timer_mask,w->first_stimer);
        free(s);free(w);return 2;
    }
    printf("{\"profile\":\"%s\",\"intervals\":%lu,\"clock_hz\":%u,\"master_cycles\":%" PRIu64 ",\"pcm_frames\":%" PRIu64 ",\"checks\":%" PRIu64 ",\"writes\":%" PRIu64 ",\"first_stimer\":%" PRIu64 ",\"first_bad\":%" PRIu64 ",\"first_reference_irq_boundary\":%" PRIu64 ",\"first_native_irq_boundary\":%" PRIu64 ",\"reference_irq_observed\":%s,\"native_irq_observed\":%s,\"status_bad\":%" PRIu64 ",\"pad_bad\":%" PRIu64 ",\"cpu_bad\":%" PRIu64 ",\"enabled_timer_mask\":%u}\n",
        argv[3],intervals,s->machine.pcm.clock_hz,s->machine.master_cycles,s->machine.frames,w->checks,w->writes,w->first_stimer,w->first_bad,w->first_reference_irq,w->first_native_irq,w->first_reference_irq?"true":"false",w->first_native_irq?"true":"false",w->status_bad,w->pad_bad,w->cpu_bad,w->timer_mask);
    bool bad=w->status_bad||w->pad_bad||w->cpu_bad;
    int verdict=bad?1:w->first_reference_irq?0:2;
    if(verdict==2)fputs("Unverified active IRQ: no reference edge in observed window\n",stderr);
    free(s);free(w);return fflush(stdout)==EOF||ferror(stdout)?2:verdict;
}
