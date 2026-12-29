/* Compare the four digital POKEY inputs to the SAP mixer on every clock.
 * GNU ld wraps attach before INIT and sample after writes, before ticking.
 * The external chip never supplies samples or CPU inputs to Sauti.
 * IRQ diagnostics compare two reference chips on the same guest trace.
 * Only the second masks non-timer IRQEN bits. No effect on gate verdict.
 * Exit 0 requires active gates and matching raw outputs, filtered gates
 * and active voices. Exit 1 reports differences, 2 invalid or inactive. */
#include "../src/decoders/retro/atari8/atari8_sapb.h"
#include "c012294.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

typedef struct {
    ad_pokey ref, timers;
    uint64_t serial_delta, first_serial_delta;
    uint64_t timer_enables, first_timer_enable, first_cpu_high, first_ref_high;
    uint64_t high_writes, seroc_enables, serout_writes, pad_delta, first_delta, cpu_delta;
    uint64_t first_cpu_delta, ref_high, cpu_high, timer_status_delta, first_timer_delta;
    uint64_t cycle, checks, writes, first, mismatches, active;
    uint64_t random_reads, random_bad, first_random_bad;
    unsigned first_mask;
    uint64_t volume_only;
    uint64_t raw[4], gate[4], voice[4];
} Chip;
static Chip chips[2];
static Atari8Sapb sap;
static uint64_t frames,nonzero,first_pcm_frame,last_pcm_frame;
static void capture(void *context,const int16_t pcm[2])
{
    (void)context;
    ++frames;
    if(pcm[0]||pcm[1]){
        /* One-based, with zero reserved for an entirely silent window. */
        if(!nonzero)first_pcm_frame=frames;
        last_pcm_frame=frames;
        ++nonzero;
    }
}
static Atari8Machine *machine;
/* The SAP machine has no external NMI source. Check the IRQ frame
 * immediately after vector fetch, before a service can reuse the stack. */
static uint64_t irq_entries, irq_entry_bad, first_irq_entry, irq_with_i;
unsigned __real_atari8_cpu_step(Atari8Cpu *);
unsigned __wrap_atari8_cpu_step(Atari8Cpu *cpu)
{
    if(!cpu->irq_accepted||cpu->nmi_pending)return __real_atari8_cpu_step(cpu);
    if(!machine||cpu!=&machine->cpu)exit(2);
    uint8_t sp=cpu->sp, p=cpu->p;
    uint16_t pc=cpu->pc;
    const uint8_t *ram=machine->ram;
    uint16_t vector=(uint16_t)(ram[0xfffe]|((unsigned)ram[0xffff]<<8));
    uint64_t start=cpu->cycles;
    if(!irq_entries)first_irq_entry=machine->master_cycles;
    ++irq_entries;
    unsigned elapsed=__real_atari8_cpu_step(cpu);
    const uint8_t *stack=ram+0x100;
    if(elapsed!=7||cpu->cycles-start!=7||cpu->pc!=vector||
       cpu->sp!=(uint8_t)(sp-3)||cpu->p!=(p|ATARI8_CPU_I)||
       stack[sp]!=(pc>>8)||stack[(uint8_t)(sp-1)]!=(uint8_t)pc||
       stack[(uint8_t)(sp-2)]!=((p&~ATARI8_CPU_B)|ATARI8_CPU_U))
        ++irq_entry_bad;
    return elapsed;
}
static uint64_t soft_cycle, soft_checks, soft_increments, soft_bad;
static uint8_t expected_count, expected_tick;

/* Inspect RAM before the guest can overwrite either SoftSynth byte. */
static void check_softsynth(void *ctx,const Atari8Trace *trace)
{
    (void)ctx;
    machine->observe_instruction=NULL;
    ++soft_checks;
    if(trace->cycle!=soft_cycle||machine->ram[0x45]!=expected_count||
       machine->ram[0xb07b]!=expected_tick)++soft_bad;
}
static unsigned count;

static void advance(Chip *c,uint64_t cycle)
{
    if(cycle<c->cycle||cycle-c->cycle>1)exit(2);
    if(cycle!=c->cycle){
        ad_pokey_advance(&c->ref,1);
        ad_pokey_advance(&c->timers,1);
    }
    c->cycle=cycle;
}
/* A CPU read completes after the final POKEY tick, including RDY stalls.
 * Instruction fetches in the SAP D service stub bypass the chip. */
static Atari8CpuRead bus_read;
static uint8_t observe_read(void *context,uint16_t address)
{
    Atari8Machine *m=context;
    uint8_t value=bus_read(context,address);
    if((address&0xff0fu)==0xd20au &&
       !(m->sap_service_fetch&&address==0xd20au&&m->cpu.pc==address)){
        Chip *c=&chips[count==2&&(address&16u)];
        advance(c,m->master_cycles);
        ++c->random_reads;
        if(value!=ad_pokey_read(&c->ref,R_RANDOM)){
            if(!c->random_bad)c->first_random_bad=m->master_cycles;
            ++c->random_bad;
        }
    }
    return value;
}
static void write_event(void *context,uint64_t cycle,uint16_t address,uint8_t value)
{
    (void)context;
    Chip *c=&chips[count==2&&(address&16u)];
    advance(c,cycle);
    ad_pokey_write(&c->ref,address&15u,value);
    unsigned reg=address&15u;
    if(reg==14u){
        if(value&7u){
            if(!c->timer_enables)c->first_timer_enable=cycle;
            ++c->timer_enables;
        }
        if(value&0xf8u)++c->high_writes;
        if(value&8u)++c->seroc_enables;
        value&=7u;
    }else if(reg==13u)++c->serout_writes;
    ad_pokey_write(&c->timers,reg,value);
    ++c->writes;
}
bool __real_atari8_machine_init(Atari8Machine *,bool,bool,uint32_t,bool,Atari8MachineSink,void *);
bool __wrap_atari8_machine_init(Atari8Machine *m,bool ntsc,bool stereo,uint32_t rate,
                                bool dc,Atari8MachineSink sink,void *context)
{
    if(machine||!__real_atari8_machine_init(m,ntsc,stereo,rate,dc,sink,context))return false;
    machine=m;
    count=stereo?2:1;
    for(unsigned i=0;i<count;++i){
        ad_pokey_init(&chips[i].ref,m->pcm.clock_hz,rate);
        ad_pokey_write(&chips[i].ref,W_SKCTL,3);
        ad_pokey_init(&chips[i].timers,m->pcm.clock_hz,rate);
        ad_pokey_write(&chips[i].timers,W_SKCTL,3);
    }
    bus_read=m->cpu.read;
    m->cpu.read=observe_read;
    m->observe_pokey_write=write_event;
    return true;
}
uint16_t __real_atari8_pcm_pokey_dac(const Atari8Pokey *);
uint16_t __wrap_atari8_pcm_pokey_dac(const Atari8Pokey *p)
{
    if(!machine)exit(2);
    unsigned index=p!=&machine->core.pokey[0];
    Chip *c=&chips[index];
    if(index>=count||p!=&machine->core.pokey[index]||c->checks!=machine->master_cycles)exit(2);
    advance(c,c->checks);
    if(!index){
        bool irq=ad_pokey_irq_asserted(&c->ref);
        if(irq&&!c->ref_high)c->first_ref_high=c->checks;
        if(machine->cpu.irq_line&&!c->cpu_high)c->first_cpu_high=c->checks;
        c->ref_high+=irq;
        c->cpu_high+=machine->cpu.irq_line;
        if(machine->cpu.irq_line&&(machine->cpu.p&ATARI8_CPU_I))++irq_with_i;
        if(irq!=machine->cpu.irq_line){
            if(!c->cpu_delta)c->first_cpu_delta=c->checks;
            ++c->cpu_delta;
        }
    }
    uint8_t status;
    if(!atari8_pokey_read(p,14,&status))exit(2);
    uint8_t ref_status=ad_pokey_read(&c->ref,R_IRQST);
    if(machine->sap_continuous && ((atari8_sap_tx_status(&machine->sap_tx[index])^ref_status)&0x18u)){
        if(!c->serial_delta)c->first_serial_delta=c->checks;
        ++c->serial_delta;
    }
    if((status^ref_status)&7u){
        if(!c->timer_status_delta)c->first_timer_delta=c->checks;
        ++c->timer_status_delta;
    }
    if(ad_pokey_irq_asserted(&c->ref)!=ad_pokey_irq_asserted(&c->timers)){
        if(!c->pad_delta)c->first_delta=c->checks;
        ++c->pad_delta;
    }
    unsigned mask=0,active=0,volume=0;
    for(unsigned i=0;i<4;++i){
        unsigned ctl=p->audc[i];
        if(ctl!=c->ref.AUDC[i])exit(2);
        unsigned raw=p->output[i]^c->ref.out[i];
        unsigned gate=raw^(i<2?(p->filter_latch[i]^c->ref.highpass_latch[i]):0);
        bool enabled=(ctl&15u)&&!(ctl&16u);
        c->raw[i]+=raw;
        c->gate[i]+=gate;
        active|=enabled;
        volume|=(ctl&16u)&&(ctl&15u);
        if(enabled&&gate){++c->voice[i];mask|=1u<<i;}
    }
    if(mask&&!c->mismatches){c->first=c->checks;c->first_mask=mask;}
    c->mismatches+=mask!=0;
    c->active+=active;
    c->volume_only+=volume;
    ++c->checks;
    return __real_atari8_pcm_pokey_dac(p);
}
static void array(const char *name,const uint64_t values[4])
{
    printf(",\"%s\":[",name);
    for(unsigned i=0;i<4;++i)printf("%s%" PRIu64,i?",":"",values[i]);
    putchar(']');
}
int main(int argc,char **argv)
{
    if(argc!=5)return 2;
    bool service=!strcmp(argv[3],"service-stack");
    bool restart=!strcmp(argv[3],"restart");
    if(!service&&!restart&&strcmp(argv[3],"standard"))return 2;
    char *end;
    bool declared=!strcmp(argv[2],"declared");
    bool grid=!strncmp(argv[2],"grid:",5);
    long intervals=strtol(argv[2]+(grid?5:0),&end,10);
    if(!declared&&(*end||intervals<1||intervals>100000))return 2;
    long song=strtol(argv[4],&end,10);
    if(end==argv[4]||*end||song<0||song>255)return 2;
    static uint8_t data[8*1024*1024];
    FILE *f=fopen(argv[1],"rb");
    if(!f)return 2;
    size_t n=fread(data,1,sizeof data,f);
    bool ok=fgetc(f)==EOF&&!ferror(f);
    if(fclose(f)||!ok||atari8_sapb_open_model(&sap,data,n,(int)song,48000,capture,NULL,
        restart||service,ATARI8_TIMING_STIMER|(service?ATARI8_TIMING_SERVICE_STACK:0))!=ATARI8_SAPB_OK||!machine)return 2;
    if(service!=(sap.info.type=='D'&&sap.info.has_player))return 2;
    uint64_t origin=machine->master_cycles,edges=machine->sap_consol_edges;
    bool active=false;
    uint64_t late=0,max_late=0,grid_bad=0,pcm_clock_bad=0;
    if(declared){
        if(!atari8_sapb_enable_declared_eof(&sap)||!machine->output_limit||
           machine->output_limit>48000ull*3600)return 2;
        /* Bound execution even if the PCM clock stalls. */
        intervals=(long)((machine->output_limit*machine->pcm.clock_hz+47999)/48000
                         /sap.info.interval+2);
    }
    for(long i=0;i<intervals;++i){
        if(sap.info.type=='S'){
            soft_cycle=machine->master_cycles;
            expected_count=(uint8_t)(machine->ram[0x45]-1u);
            expected_tick=(uint8_t)(machine->ram[0xb07b]+(expected_count==0));
            if(!expected_count)++soft_increments;
            machine->observe_instruction=check_softsynth;
        }
        Atari8SapbResult result=atari8_sapb_interval(&sap);
        if(result!=ATARI8_SAPB_OK&&!(declared&&result==ATARI8_SAPB_EOF))return 2;
        uint64_t elapsed=machine->master_cycles-origin;
        uint64_t due=((uint64_t)i+1+sap.missed_intervals)*sap.info.interval;
        if(sap.next_deadline!=origin+due||elapsed<due||elapsed-due>=sap.info.interval)
            ++grid_bad;
        if(elapsed>due){
            ++late;
            if(elapsed-due>max_late)max_late=elapsed-due;
        }
        uint64_t expected=elapsed*48000/machine->pcm.clock_hz;
        if(machine->frames!=expected)++pcm_clock_bad;
        if(declared&&expected>machine->output_limit)expected=machine->output_limit;
        if(frames!=expected)++pcm_clock_bad;
        /* Count skipped deadlines toward the requested video window.
         * Keep complete PLAYER calls, even when the last one overruns. */
        if(grid && elapsed>=(uint64_t)intervals*sap.info.interval)break;
        if(result==ATARI8_SAPB_EOF)break;
    }
    if(declared){
        if(sap.status!=ATARI8_SAPB_EOF||frames!=machine->output_limit)return 2;
        uint64_t stopped=machine->master_cycles;
        if(atari8_sapb_interval(&sap)!=ATARI8_SAPB_EOF||machine->master_cycles!=stopped)return 2;
    }else if(frames!=machine->frames)return 2;
    int status=0;
    for(unsigned i=0;i<count;++i){
        Chip *c=&chips[i];
        if(c->checks!=machine->master_cycles||!c->checks)return 2;
        printf("{\"chip\":%u,\"origin\":%" PRIu64 ",\"checks\":%" PRIu64 ",\"writes\":%" PRIu64
            ",\"active\":%" PRIu64 ",\"bad\":%" PRIu64 ",\"first\":%" PRIu64 ",\"mask\":%u",
            i,origin,c->checks,c->writes,c->active,c->mismatches,c->first,c->first_mask);
        printf(",\"volume_only\":%" PRIu64,c->volume_only);
        printf(",\"irqen_high\":%" PRIu64 ",\"seroc_enables\":%" PRIu64
               ",\"serout_writes\":%" PRIu64 ",\"irq_mask_delta_clocks\":%" PRIu64
               ",\"first_irq_mask_delta\":%" PRIu64,
               c->high_writes,c->seroc_enables,c->serout_writes,c->pad_delta,c->first_delta);
        if(machine->sap_continuous)
            printf(",\"serial_status_delta_clocks\":%" PRIu64 ",\"first_serial_delta\":%" PRIu64,
                   c->serial_delta,c->first_serial_delta);
        printf(",\"timer_enables\":%" PRIu64 ",\"first_timer_enable\":%" PRIu64,
               c->timer_enables,c->first_timer_enable);
        if(!i)printf(",\"first_ref_irq\":%" PRIu64 ",\"first_cpu_irq\":%" PRIu64,
                     c->first_ref_high,c->first_cpu_high);
        if(!i)printf(",\"cpu_irq_delta_clocks\":%" PRIu64 ",\"first_cpu_irq_delta\":%" PRIu64
                     ",\"ref_irq_asserted\":%" PRIu64 ",\"cpu_irq_asserted\":%" PRIu64,
                     c->cpu_delta,c->first_cpu_delta,c->ref_high,c->cpu_high);
        printf(",\"timer_status_delta_clocks\":%" PRIu64 ",\"first_timer_status_delta\":%" PRIu64,
               c->timer_status_delta,c->first_timer_delta);
        if(!i)printf(",\"consol_edges\":%" PRIu64 ",\"pcm_frames\":%" PRIu64
                     ",\"pcm_nonzero\":%" PRIu64,machine->sap_consol_edges-edges,frames,nonzero);
        if(!i)printf(",\"first_pcm_frame\":%" PRIu64 ",\"last_pcm_frame\":%" PRIu64,
                     first_pcm_frame,last_pcm_frame);
        if(!i)printf(",\"cpu_irq_with_i\":%" PRIu64,irq_with_i);
        if(!i)printf(",\"irq_entries\":%" PRIu64 ",\"irq_entry_bad\":%" PRIu64
                     ",\"first_irq_entry\":%" PRIu64,irq_entries,irq_entry_bad,first_irq_entry);
        if(!i&&sap.info.type=='S')
            printf(",\"softsynth_checks\":%" PRIu64 ",\"softsynth_increments\":%" PRIu64
                   ",\"softsynth_bad\":%" PRIu64,soft_checks,soft_increments,
                   soft_bad+sap.continuous_player_calls);
        if(!i)printf(",\"period\":%u,\"missed\":%" PRIu64 ",\"unfinished\":%" PRIu64
                     ",\"late\":%" PRIu64 ",\"max_late\":%" PRIu64
                     ",\"grid_bad\":%" PRIu64 ",\"pcm_clock_bad\":%" PRIu64,
                     sap.info.interval,sap.missed_intervals,sap.abandoned_calls,
                     late,max_late,grid_bad,pcm_clock_bad);
        if(!i)printf(",\"intervals\":%" PRIu64 ",\"generated_frames\":%" PRIu64
                     ",\"declared_eof\":%u",sap.intervals,machine->frames,(unsigned)declared);
        printf(",\"random_reads\":%" PRIu64 ",\"random_bad\":%" PRIu64
               ",\"first_random_bad\":%" PRIu64,c->random_reads,c->random_bad,c->first_random_bad);
        array("raw",c->raw);array("gate",c->gate);array("voice",c->voice);
        puts("}");
        active|=c->active!=0;
        for(unsigned v=0;v<4;++v)if(c->raw[v]||c->gate[v]||c->voice[v])status=1;
    }
    return fflush(stdout)||ferror(stdout)||!active?2:status;
}
