/* Optional native SAP IRQ witness against external C012294.
 * SAP_B_IRQ_FROM_RESET adds opt-in B profiles sampled at every IRQ sync,
 * including idle clocks, from each model's reset. Requires GNU ld wraps
 * of atari8_machine_init, atari8_cpu_set_irq and atari8_cpu_step. No cold phase alignment.
 * The following STIMER qualification applies only to the SAP D profiles.
 * Reference state/IRQ never feeds back into the CPU. Compare only after
 * the first guest STIMER+4; the preceding cold phase remains unverified.
 * D timer-only isolates the core timer pad and status. A second chip
 * checks the actual CPU input with idle SEROC enabled. It cannot cover
 * serial transfers. Other profiles reject non-timer requests.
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
    ad_pokey reference;
    uint64_t first_stimer,writes,checks,status_bad,pad_bad;
    uint64_t first_bad,first_reference_irq,first_native_irq;
    unsigned timer_mask;
} ChipWitness;
typedef struct {
    Atari8Machine *machine;
    ChipWitness chip[2];
    ad_pokey cpu_ref;
    unsigned chips;
    uint64_t cycle,checks,cpu_checks,cpu_bad,clock_checks;
    bool unsupported,from_reset,timer_only;
    uint64_t masked_writes;
    Atari8CpuRead read;
    Atari8CpuWrite write;
    struct {uint16_t address;uint8_t value;bool write,irq;} bus[8];
    unsigned used;
    bool running,pending;
    uint64_t polls,accepted,idle_requests,entries,poll_bad,entry_bad,first_poll_bad;
} Witness;
static void advance(Witness *w,uint64_t cycle)
{
    if(w->unsupported)return;
    if(cycle<w->cycle||cycle-w->cycle>UINT32_MAX){w->unsupported=true;return;}
    for(unsigned ch=0;ch<w->chips;++ch)
        ad_pokey_advance(&w->chip[ch].reference,(uint32_t)(cycle-w->cycle));
    if(w->timer_only)ad_pokey_advance(&w->cpu_ref,(uint32_t)(cycle-w->cycle));
    w->cycle=cycle;
}
static void write_event(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{
    Witness *w=context;advance(w,cycle);if(w->unsupported)return;
    unsigned reg=address&15u,ch=w->chips==2u&&(address&0x10u)?1u:0u;
    ChipWitness *c=&w->chip[ch];
    if(w->timer_only&&!ch){
        if(reg==13u){w->unsupported=true;return;}
        ad_pokey_write(&w->cpu_ref,reg,value);
    }
    /* Preserve raw writes: non-timer sources require their own profile. */
    if(reg==14u&&(value&0xf8u)){
        if(!w->timer_only){w->unsupported=true;return;}
        ++w->masked_writes;
        value&=7u;
    }
    ad_pokey_write(&c->reference,reg,value);++c->writes;
    if(reg==9u&&!c->first_stimer)c->first_stimer=cycle;
    if(reg==14u)c->timer_mask|=value&7u;
}
static void instruction_event(void *context,const Atari8Trace *t)
{
    Witness *w=context;advance(w,t->cycle);if(w->unsupported)return;
    bool observed=false,base_ready=false;
    for(unsigned ch=0;ch<w->chips;++ch){
        ChipWitness *c=&w->chip[ch];
        if(!w->from_reset&&(!c->first_stimer||t->cycle<c->first_stimer+4u))continue;
        uint8_t status;
        if(!atari8_pokey_read(&w->machine->core.pokey[ch],14,&status)){w->unsupported=true;return;}
        bool irq=ad_pokey_irq_asserted(&c->reference);
        bool native=atari8_pokey_irq(&w->machine->core.pokey[ch]);
        bool bad_status=((status^ad_pokey_read(&c->reference,R_IRQST))&7u)!=0;
        bool bad_pad=irq!=native;
        ++c->checks;c->status_bad+=bad_status;c->pad_bad+=bad_pad;
        if((bad_status||bad_pad)&&!c->first_bad)c->first_bad=t->cycle;
        if(irq&&!c->first_reference_irq)c->first_reference_irq=t->cycle;
        if(native&&!c->first_native_irq)c->first_native_irq=t->cycle;
        observed=true;if(!ch)base_ready=true;
    }
    if(!observed)return;
    /* The existing stereo machine wires only base POKEY to CPU IRQ.
     * A secondary-only timer must not assert the CPU input. If base has
     * enabled timers, require its own STIMER-qualified observations. */
    if(base_ready||!w->chip[0].timer_mask){
        bool irq=ad_pokey_irq_asserted(w->timer_only?&w->cpu_ref:&w->chip[0].reference);
        bool bad_cpu=irq!=t->irq;
        ++w->cpu_checks;w->cpu_bad+=bad_cpu;
        if(bad_cpu&&!w->chip[0].first_bad)w->chip[0].first_bad=t->cycle;
    }
    ++w->checks;
}
static uint64_t first_nonzero(uint64_t a,uint64_t b)
{return !a?b:!b?a:a<b?a:b;}
static bool attach(Witness *w,Atari8Machine *machine)
{
    w->machine=machine;w->chips=machine->core.stereo?2u:1u;
    for(unsigned ch=0;ch<w->chips;++ch){
        ad_pokey_init(&w->chip[ch].reference,machine->pcm.clock_hz,48000);
        /* SAP visible register baseline; no counter/phase injection. */
        Atari8Pokey *p=&machine->core.pokey[ch];
        if(p->skctl!=3u||p->audctl||p->irq_enable)return false;
        for(unsigned v=0;v<4;++v)if(p->audf[v]||p->audc[v])return false;
        ad_pokey_write(&w->chip[ch].reference,W_SKCTL,3u);
    }
    if(w->timer_only){
        ad_pokey_init(&w->cpu_ref,machine->pcm.clock_hz,48000);
        ad_pokey_write(&w->cpu_ref,W_SKCTL,3u);
    }
    machine->observe_instruction=w->from_reset?NULL:instruction_event;machine->observe_pokey_write=write_event;machine->observer_context=w;
    return true;
}

#ifdef SAP_B_IRQ_FROM_RESET
/* Link this optional probe with --wrap=atari8_machine_init. B executes
 * INIT during open, so installing observers after open loses its writes. */
static Witness *active_b;
/* Observe completed bus transactions, not individual master clocks:
 * ANTIC and WSYNC can stretch a single CPU read. Sample C012294 after
 * the native callback has advanced the reference and forwarded writes. */
static void record_bus(Witness *w,uint16_t address,uint8_t value,bool write)
{
    if(!w->running||w->used>=8){w->unsupported=true;return;}
    unsigned i=w->used++;
    w->bus[i].address=address;
    w->bus[i].value=value;
    w->bus[i].write=write;
    w->bus[i].irq=ad_pokey_irq_asserted(&w->chip[0].reference);
}
static uint8_t read_bus(void *context,uint16_t address)
{
    uint8_t value=active_b->read(context,address);
    record_bus(active_b,address,value,false);
    return value;
}
static void write_bus(void *context,uint16_t address,uint8_t value)
{
    active_b->write(context,address,value);
    record_bus(active_b,address,value,true);
}
static bool irq_entry(const Witness *w,uint16_t pc,uint8_t sp,uint8_t p)
{
    const Atari8Cpu *cpu=&w->machine->cpu;
    if(w->used!=7||cpu->sp!=(uint8_t)(sp-3u)||!(cpu->p&ATARI8_CPU_I))return false;
    for(unsigned i=0;i<7;++i){
        uint16_t address=i<2?pc:i<5?(uint16_t)(0x100u|(uint8_t)(sp-(i-2u))):
            (uint16_t)(0xfffeu+i-5u);
        if(w->bus[i].address!=address||w->bus[i].write!=(i>=2&&i<5))return false;
    }
    return w->bus[2].value==(pc>>8)&&w->bus[3].value==(uint8_t)pc&&
        w->bus[4].value==((p|ATARI8_CPU_U)&~ATARI8_CPU_B)&&
        cpu->pc==(w->bus[5].value|((unsigned)w->bus[6].value<<8));
}
unsigned __real_atari8_cpu_step(Atari8Cpu *);
unsigned __wrap_atari8_cpu_step(Atari8Cpu *cpu)
{
    Witness *w=active_b;
    if(!w)return __real_atari8_cpu_step(cpu);
    uint8_t sp=cpu->sp,p=cpu->p;
    uint16_t pc=cpu->pc;
    bool expected=w->pending;
    w->running=true;w->used=0;
    unsigned cycles=__real_atari8_cpu_step(cpu);
    w->running=false;
    if(cycles!=w->used||cycles<2||cycles>8||w->unsupported){
        w->unsupported=true;return cycles;
    }
    bool entered=irq_entry(w,pc,sp,p);
    w->entries+=entered;
    w->entry_bad+=expected!=entered;
    w->pending=false;
    unsigned op=w->bus[0].value;
    if(!entered&&op!=0){ /* BRK masks IRQ while entering its vector */
        /* CLI/SEI/PLP sample with the old I. RTI has already pulled P.
         * Same-page taken branches poll on opcode fetch. */
        if(op==0x40)p=w->bus[3].value;
        unsigned sample=((op&31u)==16u&&cycles==3u)?0u:cycles-2u;
        w->pending=w->bus[sample].irq&&!(p&ATARI8_CPU_I);
        ++w->polls;
        w->accepted+=w->pending;
    }
    w->poll_bad+=w->pending!=cpu->irq_accepted;
    if(!w->first_poll_bad&&(w->poll_bad||w->entry_bad))w->first_poll_bad=w->machine->master_cycles;
    return cycles;
}
bool __real_atari8_machine_init(Atari8Machine *,bool,bool,uint32_t,bool,Atari8MachineSink,void *);
bool __wrap_atari8_machine_init(Atari8Machine *m,bool ntsc,bool stereo,uint32_t rate,
                                bool dc,Atari8MachineSink sink,void *context)
{
    if(!__real_atari8_machine_init(m,ntsc,stereo,rate,dc,sink,context))return false;
    if(!active_b)return true;
    if(!attach(active_b,m))return false;
    active_b->read=m->cpu.read;active_b->write=m->cpu.write;
    m->cpu.read=read_bus;m->cpu.write=write_bus;
    return true;
}
void __real_atari8_cpu_set_irq(Atari8Cpu *,bool);
void __wrap_atari8_cpu_set_irq(Atari8Cpu *cpu,bool asserted)
{
    __real_atari8_cpu_set_irq(cpu,asserted);
    Witness *w=active_b;
    if(!w||!w->machine||cpu!=&w->machine->cpu||w->unsupported)return;
    uint64_t cycle=w->machine->master_cycles;
    bool tick=cycle!=w->clock_checks;
    if(tick){
        if(cycle!=w->clock_checks+1u){w->unsupported=true;return;}
        ++w->clock_checks;
    }
    /* A register write can change IRQST on the same clock. Retain the
     * post-write observation as well as the one made before the write. */
    Atari8Trace sample={.cycle=cycle,.irq=cpu->irq_line};
    instruction_event(w,&sample);
    if(tick&&!w->running&&!w->pending&&!(cpu->p&ATARI8_CPU_I)&&
       ad_pokey_irq_asserted(&w->chip[0].reference)){
        w->pending=true;++w->idle_requests;
    }
}
#endif

int main(int argc,char **argv)
{
    if(argc!=4&&argc!=5)return 2;
    char expected_type='D';
#ifdef SAP_B_IRQ_FROM_RESET
    if(!strcmp(argv[3],"b-standard-reset")||!strcmp(argv[3],"b-restart-reset"))expected_type='B';
    if(!strcmp(argv[3],"c-standard-reset"))expected_type='C';
#endif
    bool from_reset=expected_type!='D';
    bool timer_only=!strcmp(argv[3],"timer-only");
    if(!from_reset&&!timer_only&&strcmp(argv[3],"legacy")&&strcmp(argv[3],"physical")&&strcmp(argv[3],"normal-push"))return 2;
    char *end;errno=0;unsigned long intervals=strtoul(argv[2],&end,10);
    if(errno||!*argv[2]||*end||argv[2][0]=='-'||!intervals||intervals>100000u)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    if(fseek(f,0,SEEK_END)){fclose(f);return 2;}
    long size=ftell(f);if(size<=0||size>8L*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return 2;}
    uint8_t *data=malloc((size_t)size);if(!data){fclose(f);return 2;}
    bool read_ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if(fclose(f))read_ok=false;
    Atari8SapbInfo info;
    if(!read_ok||atari8_sapb_parse(data,(size_t)size,&info)!=ATARI8_SAPB_OK||info.type!=expected_type){free(data);return 2;}
    int song=0;
    if(argc==5){
        if(!strcmp(argv[4],"-1"))song=-1;
        else{
            errno=0;unsigned long selected=strtoul(argv[4],&end,10);
            if(errno||argv[4][0]<'0'||argv[4][0]>'9'||*end||selected>=info.songs){free(data);return 2;}
            song=(int)selected;
        }
    }
    Atari8Sapb *s=calloc(1,sizeof *s);Witness *w=calloc(1,sizeof *w);
    if(!s||!w){free(s);free(w);free(data);return 2;}
    w->from_reset=from_reset;w->timer_only=timer_only;
#ifdef SAP_B_IRQ_FROM_RESET
    active_b=from_reset?w:NULL;
#endif
    unsigned flags=info.has_player?ATARI8_TIMING_SERVICE_STACK:0u;
    if(timer_only||!strcmp(argv[3],"physical"))flags|=ATARI8_TIMING_STIMER;
    /* Observe the ordinary push API without selecting diagnostic flags.
     * D+PLAYER retains that API's explicit frame-restart scheduler; this
     * option does not claim to select the SDK service-stack model. */
    Atari8SapbResult result=from_reset ?
        atari8_sapb_open_mode(s,data,(size_t)size,song,48000,NULL,NULL,!strcmp(argv[3],"b-restart-reset")) :
        !strcmp(argv[3],"normal-push") ?
        atari8_sapb_open_mode(s,data,(size_t)size,song,48000,NULL,NULL,info.has_player) :
        atari8_sapb_open_model(s,data,(size_t)size,song,48000,NULL,NULL,info.has_player,flags);
    free(data);
    if(result!=ATARI8_SAPB_OK||(!from_reset&&s->machine.master_cycles)){free(s);free(w);return 2;}
    if(!from_reset&&!attach(w,&s->machine)){free(s);free(w);return 2;}
    if(w->machine!=&s->machine){free(s);free(w);return 2;}
    for(unsigned long i=0;i<intervals;++i){
        result=atari8_sapb_interval(s);
        if(result!=ATARI8_SAPB_OK||w->unsupported)break;
    }
#ifdef SAP_B_IRQ_FROM_RESET
    active_b=NULL;
#endif
    if(from_reset&&(!w->polls||w->clock_checks!=s->machine.master_cycles))w->unsupported=true;
    unsigned timer_mask=0;uint64_t writes=0,stimer=0,first_bad=0,first_reference=0,first_native=0,status_bad=0,pad_bad=0;
    bool incomplete=false,missing_edge=false;
    for(unsigned ch=0;ch<w->chips;++ch){
        ChipWitness *c=&w->chip[ch];timer_mask|=c->timer_mask;writes+=c->writes;
        stimer=first_nonzero(stimer,c->first_stimer);first_bad=first_nonzero(first_bad,c->first_bad);
        first_reference=first_nonzero(first_reference,c->first_reference_irq);first_native=first_nonzero(first_native,c->first_native_irq);
        status_bad+=c->status_bad;pad_bad+=c->pad_bad;
        if(c->timer_mask&&((!from_reset&&!c->first_stimer)||!c->checks))incomplete=true;
        if(c->timer_mask&&!c->first_reference_irq)missing_edge=true;
    }
    if(timer_only&&w->masked_writes!=s->machine.sap_non_timer_irq_requests)w->unsupported=true;
    if(result!=ATARI8_SAPB_OK||w->unsupported||incomplete||!w->checks||!timer_mask||(!from_reset&&!stimer)){
        fprintf(stderr,"Invalid witness: SAP=%u unsupported=%u checks=%" PRIu64 " mask=%u STIMER=%" PRIu64 "\n",(unsigned)result,(unsigned)w->unsupported,w->checks,timer_mask,stimer);
        free(s);free(w);return 2;
    }
    printf("{\"profile\":\"%s\",\"intervals\":%lu,\"song\":%u,\"clock_hz\":%u,\"master_cycles\":%" PRIu64 ",\"pcm_frames\":%" PRIu64 ",\"checks\":%" PRIu64 ",\"writes\":%" PRIu64 ",\"first_stimer\":%" PRIu64 ",\"first_bad\":%" PRIu64 ",\"first_reference_irq_boundary\":%" PRIu64 ",\"first_native_irq_boundary\":%" PRIu64 ",\"reference_irq_observed\":%s,\"native_irq_observed\":%s,\"status_bad\":%" PRIu64 ",\"pad_bad\":%" PRIu64 ",\"cpu_bad\":%" PRIu64 ",\"enabled_timer_mask\":%u,\"cpu_checks\":%" PRIu64 ",\"cpu_irq_source_chip\":0,\"chips\":[",
        argv[3],intervals,s->selected_song,s->machine.pcm.clock_hz,s->machine.master_cycles,s->machine.frames,w->checks,writes,stimer,first_bad,first_reference,first_native,first_reference?"true":"false",first_native?"true":"false",status_bad,pad_bad,w->cpu_bad,timer_mask,w->cpu_checks);
    for(unsigned ch=0;ch<w->chips;++ch){
        ChipWitness *c=&w->chip[ch];
        printf("%s{\"index\":%u,\"writes\":%" PRIu64 ",\"checks\":%" PRIu64 ",\"first_stimer\":%" PRIu64 ",\"first_bad\":%" PRIu64 ",\"first_reference_irq_boundary\":%" PRIu64 ",\"first_native_irq_boundary\":%" PRIu64 ",\"status_bad\":%" PRIu64 ",\"pad_bad\":%" PRIu64 ",\"enabled_timer_mask\":%u}",ch?",":"",ch,c->writes,c->checks,c->first_stimer,c->first_bad,c->first_reference_irq,c->first_native_irq,c->status_bad,c->pad_bad,c->timer_mask);
    }
    if(from_reset)printf("],\"clock_checks\":%" PRIu64 ",\"polls\":%" PRIu64
        ",\"accepted\":%" PRIu64 ",\"idle_requests\":%" PRIu64 ",\"entries\":%" PRIu64
        ",\"poll_bad\":%" PRIu64 ",\"entry_bad\":%" PRIu64 ",\"first_poll_bad\":%" PRIu64 "}\n",
        w->clock_checks,w->polls,w->accepted,w->idle_requests,w->entries,
        w->poll_bad,w->entry_bad,w->first_poll_bad);
    else if(timer_only)printf("],\"masked_irqen_writes\":%" PRIu64 "}\n",w->masked_writes);
    else puts("]}");
    bool bad=status_bad||pad_bad||w->cpu_bad||w->poll_bad||w->entry_bad;
    int verdict=bad?1:missing_edge?2:0;
    if(verdict==2)fputs("Unverified active IRQ: an enabled chip has no reference edge in observed window\n",stderr);
    free(s);free(w);return fflush(stdout)==EOF||ferror(stdout)?2:verdict;
}
