/* SAP S and SAP D with optional services at integer multiples of the video rate. Only aggregate diagnostics leave the probe. */
#include "atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bound storage even if the two streams diverge. One video frame is
 * shorter than 36000 bus clocks, including display refresh. */
enum { CAP=65536 };
typedef struct {
    uint64_t cycle, stalls;
    unsigned frame;
    uint8_t value;
} Write;

typedef struct {
    Write queue[CAP];
    unsigned calls, returns, missing, multiple, redirected, changed_sp;
    unsigned pc, sp, frame_returns, slot, returns_by_slot[312];
    uint8_t audio[18], audio_by_slot[312][18];
    unsigned audc4_count, audc4_volume;
    uint64_t first_irq, entries;
} Trace;

static Trace reference, native;
static uint64_t origin, refresh, wsync, wsync_count;
static unsigned pairs, value_diff, earlier, later, crossed, residual, peak, max_residual;
static bool overflow;

static void compare_writes(void)
{
    /* Pair by ordinal across frames. Cycle stamps are write completion
     * times. The residual also subtracts each engine's own DMA/RDY waits. */
    while (!overflow && pairs<reference.audc4_count && pairs<native.audc4_count) {
        Write a=reference.queue[pairs%CAP], b=native.queue[pairs%CAP];
        ++pairs;
        if (a.value!=b.value) ++value_diff;
        if (a.frame!=b.frame) ++crossed;
        if (b.cycle<a.cycle) ++earlier;
        if (b.cycle>a.cycle) ++later;
        uint64_t d=b.cycle<a.cycle?a.cycle-b.cycle:b.cycle-a.cycle;
        if (d>peak) peak=(unsigned)d;
        a.cycle-=a.stalls;
        b.cycle-=b.stalls;
        d=b.cycle<a.cycle?a.cycle-b.cycle:b.cycle-a.cycle;
        if (d) ++residual;
        if (d>max_residual) max_residual=(unsigned)d;
    }
}
static void enter(Trace *t, unsigned pc, unsigned sp)
{
    if (t->slot>=312) exit(2);
    if (t->slot) {
        t->returns_by_slot[t->slot-1]=t->frame_returns;
        memcpy(t->audio_by_slot[t->slot-1],t->audio,sizeof t->audio);
    }
    ++t->slot;
    t->pc=pc;
    t->sp=sp;
    t->frame_returns=0;
    ++t->calls;
}

/* Compare only the first wrapper RTI with this service's entry. A guest
 * may abandon an older stack entirely or unwind several calls at once. */
static void leave(Trace *t, unsigned sp, const uint8_t *ram)
{
    ++t->returns;
    if (t->frame_returns++) return;
    unsigned pc=ram[256+(uint8_t)(sp+2)] | (ram[256+(uint8_t)(sp+3)]<<8);
    if (t->sp!=(uint8_t)(sp+3)) ++t->changed_sp;
    if (t->pc!=pc) ++t->redirected;
}

static void finish(Trace *t)
{
    t->returns_by_slot[t->slot-1]=t->frame_returns;
    memcpy(t->audio_by_slot[t->slot-1],t->audio,sizeof t->audio);
    for (unsigned j=0;j<t->slot;++j) {
        if (!t->returns_by_slot[j]) ++t->missing;
        if (t->returns_by_slot[j]>1) ++t->multiple;
    }
    t->slot=0;
}

/* Compare all AUDF/AUDC/AUDCTL writes in order within one video frame.
 * A frame contains fewer CPU cycles than CAP, even including overshoot. */
static struct { uint64_t cycle; unsigned reg, value; } audio_events[CAP];
static unsigned written, consumed;
static uint64_t matched, wrong_value, wrong_time, unpaired;

static void audio_write(Trace *t, unsigned chip, unsigned addr, unsigned value,
                        uint64_t cycle, uint64_t stalls)
{
    if (!chip && (addr&15)==7) {
        if (t->audc4_count-pairs>=CAP) overflow=true;
        t->queue[t->audc4_count%CAP]=(Write){cycle,stalls,t->calls,(uint8_t)value};
        ++t->audc4_count;
        if (value&16) ++t->audc4_volume;
        compare_writes();
    }
    if ((addr&15)>=9) return;
    unsigned reg=9*chip+(addr&15);
    t->audio[reg]=(uint8_t)value;
    if (t==&reference) {
        if (written==CAP) exit(3);
        audio_events[written].cycle=cycle;
        audio_events[written].reg=reg;
        audio_events[written++].value=value;
    } else if (consumed<written) {
        if (audio_events[consumed].reg!=reg || audio_events[consumed].value!=value) ++wrong_value;
        if (audio_events[consumed].cycle!=cycle) ++wrong_time;
        ++consumed;
        ++matched;
    } else ++unpaired;
}

/* Compare the speaker bit independently of POKEY and console keys. */
static struct { uint64_t cycle; unsigned bit; } speaker[CAP];
static unsigned sp_written, sp_consumed, previous_bit=8;
static unsigned long long sp_pairs, sp_edges, sp_value_diff, sp_time_diff, sp_unpaired;

static void speaker_write(Trace *t,uint64_t cycle,unsigned value)
{
    unsigned bit=value&8;
    if (t==&reference) {
        if (sp_written==CAP) exit(3);
        if (bit!=previous_bit) ++sp_edges;
        previous_bit=bit;
        speaker[sp_written].cycle=cycle;
        speaker[sp_written++].bit=bit;
    } else if (sp_consumed<sp_written) {
        if (speaker[sp_consumed].bit!=bit) ++sp_value_diff;
        if (speaker[sp_consumed].cycle!=cycle) ++sp_time_diff;
        ++sp_consumed;
        ++sp_pairs;
    } else ++sp_unpaired;
}

static Atari8CpuWrite bus_write;
static void native_write(void *context,uint16_t addr,uint8_t value)
{
    Atari8Machine *m=context;
    bus_write(context,addr,value);
    if ((addr&0xff1f)==0xd01f) speaker_write(&native,m->master_cycles,m->console_latch);
}

/* Seven CPU cycles per IRQ, at most 35568 clocks per video frame. */
static uint64_t irq_times[5200];
static unsigned irq_written, irq_consumed, irq_time_diff, irq_unpaired;
static void record_irq(Trace *t, uint64_t cycle)
{
    if (!t->entries++) t->first_irq=cycle;
    if (t==&reference) {
        if (irq_written>=sizeof irq_times/sizeof irq_times[0]) exit(3);
        irq_times[irq_written++]=cycle;
    } else if (irq_consumed<irq_written) {
        if (cycle!=irq_times[irq_consumed++]) ++irq_time_diff;
    } else ++irq_unpaired;
}

/* Sample the two SoftSynth bytes after each update, before guest code
 * can overwrite them. At most one update per scanline. */
static struct { uint64_t cycle; uint8_t count, tick; } soft[312];
static unsigned soft_written, soft_consumed, soft_pairs, soft_time_diff, soft_value_diff;
static bool soft_pending;
static void soft_reference(uint64_t cycle,const uint8_t *ram)
{
    if (soft_written>=312) exit(3);
    soft[soft_written].cycle=cycle;
    soft[soft_written].count=ram[0x45];
    soft[soft_written++].tick=ram[0xb07b];
}

#include "observed_asap.c"

/* Diagnostic only. Feed an independent ASAP chip pair from native bus
 * writes. Do not copy the reference CPU's IRQ decisions or registers. */
static PokeyPair mirror;
bool mirror_irq;
static bool mirror_status, mirror_random;
static unsigned long long random_reads, random_diff;
static unsigned status_reads, status_diff, timer_diff;

bool probe_immediate_irq;
bool probe_check_irq(uint8_t opcode)
{
    return mirror_irq && (opcode==0x28 || opcode==0x40 || opcode==0x58)
        && mirror.basePokey.irqst!=0xff;
}

static Pokey *chip_for(unsigned addr)
{
    return (addr&mirror.extraPokeyMask)?&mirror.extraPokey:&mirror.basePokey;
}

static void end_mirror(unsigned period)
{
    for (unsigned i=0;i<4;++i) {
        if (i==2) continue;
        PokeyChannel_EndFrame(&mirror.basePokey.channels[i],period);
        PokeyChannel_EndFrame(&mirror.extraPokey.channels[i],period);
    }
    PokeyPair_EndFrame(&mirror,period);
}

/* Counterfactual input profile only. Keep the actual CPU bus cycle,
 * then report a pressed trigger in place of the normal released state. */
static bool pressed;
static unsigned trigger_reads[4];
static Atari8CpuRead bus_read;
static uint8_t native_read(void *context,uint16_t addr)
{
    uint8_t value=bus_read(context,addr);
#ifdef DIAGNOSTIC_ASAP_VCOUNT
    if ((addr&0xff0f)==0xd40b) {
        Atari8Machine *m=context;
        uint64_t cycle=m->master_cycles-origin;
        return cycle>114u*(m->ntsc?262u:312u)?0:(uint8_t)(cycle/228u);
    }
#endif
    if ((addr&0xff0f)==0xd20a) {
        Atari8Machine *m=context;
        if (m->sap_service_fetch && addr==0xd20a && m->cpu.pc==addr) return value;
        uint8_t expected=(uint8_t)PokeyPair_Peek(&mirror,addr,(int)(m->master_cycles-origin));
        ++random_reads;
        if (expected!=value) ++random_diff;
        if (mirror_random) return expected;
    }
    if ((addr&0xff0f)==0xd20e) {
        Atari8Machine *m=context;
        if (m->sap_service_fetch && addr==0xd20e && m->cpu.pc==addr) return value;
        ++status_reads;
        uint8_t expected=(uint8_t)chip_for(addr)->irqst;
        if (expected!=value) ++status_diff;
        if ((expected^value)&7u) ++timer_diff;
        if (mirror_status) return expected;
    }
    if ((addr&0xff1c)==0xd010) {
        ++trigger_reads[addr&3];
        if (pressed) return 0;
    }
    return value;
}


bool __real_atari8_machine_sap_service(Atari8Machine *,uint16_t);
bool __wrap_atari8_machine_sap_service(Atari8Machine *m,uint16_t addr)
{
    enter(&native,m->cpu.pc,m->cpu.sp);
    return __real_atari8_machine_sap_service(m,addr);
}

static void observe(void *context,const Atari8Trace *step)
{
    Atari8Machine *m=context;
    if (soft_pending) {
        soft_pending=false;
        if (soft_consumed>=soft_written) exit(3);
        if (soft[soft_consumed].cycle!=step->cycle) ++soft_time_diff;
        if (soft[soft_consumed].count!=m->ram[0x45] ||
            soft[soft_consumed].tick!=m->ram[0xb07b]) ++soft_value_diff;
        ++soft_consumed;
        ++soft_pairs;
    }
    int cycle=(int)(step->cycle-origin);
    if (!probe_immediate_irq) {
        Pokey_CheckIrq(&mirror.basePokey,cycle,0x800000);
        Pokey_CheckIrq(&mirror.extraPokey,cycle,0x800000);
    }
    if (mirror_irq)
        m->cpu.irq_accepted=mirror.basePokey.irqst!=0xff && !(step->p&ATARI8_CPU_I);
    if (m->cpu.irq_accepted && !step->nmi) record_irq(&native,step->cycle);
    if (m->sap_service_fetch && step->pc==0xd20e && !m->cpu.irq_accepted && !step->nmi)
        leave(&native,step->sp,m->ram);
}

static void write_event(void *context,uint64_t cycle,uint16_t addr,uint8_t value)
{
    Atari8Machine *m=context;
    Pokey_Poke(chip_for(addr),&mirror,addr,value,(int)(cycle-origin));
    audio_write(&native,m->core.stereo && (addr&16),addr,value,cycle,cycle-m->cpu.cycles);
}

static void report(const char *name,const Trace *t)
{
    printf("%s audc4=%u volume_only=%u ",name,t->audc4_count,t->audc4_volume);
    printf("calls=%u returns=%u missing=%u multiple=%u redirected=%u changed_sp=%u\n",
           t->calls,t->returns,t->missing,t->multiple,t->redirected,t->changed_sp);
}

int main(int argc,char **argv)
{
    bool strict=false;
    if (argc<4) return 2;
    for (int i=4;i<argc;++i) {
        if (!strcmp(argv[i],"--pressed")) pressed=true;
        else if (!strcmp(argv[i],"--strict-timing")) strict=true;
        else if (!strcmp(argv[i],"--mirror-irq")) mirror_irq=true;
        else if (!strcmp(argv[i],"--mirror-status")) mirror_status=true;
        else if (!strcmp(argv[i],"--mirror-random")) mirror_random=true;
        else return 2;
    }
#ifdef DIAGNOSTIC_WSYNC104
    puts("reference=ASAP-modified-wsync104");
#else
    puts("reference=ASAP");
#endif
#ifdef DIAGNOSTIC_GROUP_REFRESH
    puts("native=Sauti-modified-group-refresh");
#else
    puts("native=Sauti");
#endif
#ifdef DIAGNOSTIC_INSTANT_WSYNC
    puts("wsync=instant");
#else
    puts("wsync=RDY");
#endif
#ifdef DIAGNOSTIC_ASAP_CONSOL_RMW
    puts("rmw_consol=ASAP");
#endif
#ifdef DIAGNOSTIC_SINGLE_WSYNC
    puts("rmw_wsync=single");
#endif
#ifdef DIAGNOSTIC_ASAP_VCOUNT
    puts("vcount=ASAP");
#endif
    char *end;
    long song=strtol(argv[2],&end,10);
    if (*end || end==argv[2] || song<0 || song>255) return 2;
    long frames=strtol(argv[3],&end,10);
    if (*end || end==argv[3] || frames<1 || frames>100000) return 2;
    static uint8_t data[65536];
    FILE *f=fopen(argv[1],"rb");
    if (!f) return 2;
    size_t size=fread(data,1,sizeof data,f);
    if (ferror(f) || !feof(f) || fclose(f)) return 2;
    static Atari8Sapb s;
    Atari8SapbInfo info;
    if (atari8_sapb_parse(data,size,&info)!=ATARI8_SAPB_OK ||
        (info.type!='D' && info.type!='S')) return 2;
    bool service=info.type=='D' && info.has_player;
    unsigned flags=ATARI8_TIMING_STIMER;
    if (service) flags|=ATARI8_TIMING_SERVICE_STACK;
    if (atari8_sapb_open_model(&s,data,size,(int)song,48000,NULL,NULL,service,
        flags)!=ATARI8_SAPB_OK || !s.info.interval) return 2;
    unsigned period=114u*(s.info.ntsc?262u:312u);
    if (period%s.info.interval) return 2;
    unsigned intervals=period/s.info.interval;
    unsigned services=service?intervals:0;
    ASAP *a=ASAP_New();
    if (!a || !ASAP_Load(a,argv[1],data,(int)size) || !ASAP_PlaySong(a,(int)song,-1)) return 2;
    Atari8Machine *m=&s.machine;
    PokeyPair_Construct(&mirror);
    PokeyPair_Initialize(&mirror,s.info.ntsc,s.info.stereo,a->currentSampleRate);
    /* ASAP_RestartSong mutes during INIT then releases the dividers. */
    Pokey_Mute(&mirror.basePokey,15);
    Pokey_Mute(&mirror.extraPokey,15);
    Pokey_Mute(&mirror.basePokey,0);
    Pokey_Mute(&mirror.extraPokey,0);
    bus_write=m->cpu.write;
    m->cpu.write=native_write;
    bus_read=m->cpu.read;
    m->cpu.read=native_read;
    m->observer_context=m;
    m->observe_instruction=observe;
    m->observe_pokey_write=write_event;
    m->count_only=true;
    unsigned service_diff=0,audio_diff=0,return_diff=0,first_diff=0,mask=0;
    for (long i=0;i<frames;++i) {
        origin=(uint64_t)i*period;
        written=consumed=0;
        sp_written=sp_consumed=0;
        irq_written=irq_consumed=0;
        soft_written=soft_consumed=0;
        ASAP_DoFrame(a);
        PokeyPair_StartFrame(&mirror);
        for (unsigned j=0;j<intervals;++j) {
            soft_pending=info.type=='S';
            if (atari8_sapb_interval(&s)!=ATARI8_SAPB_OK) return 2;
            if (soft_pending) return 2;
        }
        if (soft_written!=soft_consumed) return 2;
        sp_unpaired+=sp_written-sp_consumed;
        unpaired+=written-consumed;
        irq_unpaired+=irq_written-irq_consumed;
        end_mirror(period);
        if (memcmp(reference.audio,native.audio,sizeof native.audio)) {
            if (!audio_diff) first_diff=(unsigned)i+1;
            ++audio_diff;
            for (unsigned j=0;j<sizeof native.audio;++j)
                if (reference.audio[j]!=native.audio[j]) mask|=1u<<j;
        }
        if (reference.slot!=services || native.slot!=services) return 2;
        if (!services) continue;
        finish(&native);
        finish(&reference);
        for (unsigned j=0;j<services;++j) {
            if (reference.returns_by_slot[j]!=native.returns_by_slot[j]) ++return_diff;
            if (memcmp(reference.audio_by_slot[j],native.audio_by_slot[j],sizeof native.audio))
                ++service_diff;
        }
    }
    printf("ASAP refresh=%llu wsync=%llu strobes=%llu Sauti refresh=%llu wsync=%llu\n",
           (unsigned long long)refresh,(unsigned long long)wsync,(unsigned long long)wsync_count,
           (unsigned long long)m->refresh_stalls,
           (unsigned long long)(m->master_cycles-m->cpu.cycles-m->refresh_stalls));
    PokeyPair_Destruct(&mirror);
    ASAP_Delete(a);
    printf("mirror_random=%u random_reads=%llu random_diff=%llu\n",
           (unsigned)mirror_random,random_reads,random_diff);
    printf("speaker_pairs=%llu speaker_edges=%llu/%llu speaker_value_diff=%llu "
           "speaker_time_diff=%llu speaker_unpaired=%llu\n",sp_pairs,sp_edges,
           (unsigned long long)m->sap_consol_edges,sp_value_diff,sp_time_diff,sp_unpaired);
    if (info.type=='S')
        printf("soft_pairs=%u soft_time_diff=%u soft_value_diff=%u\n",
               soft_pairs,soft_time_diff,soft_value_diff);
    printf("audio_pairs=%llu audio_value_diff=%llu audio_time_diff=%llu audio_unpaired=%llu\n",
           (unsigned long long)matched,(unsigned long long)wrong_value,
           (unsigned long long)wrong_time,(unsigned long long)unpaired);
    printf("irq_mode=%s entries=%llu/%llu first=%llu/%llu status_reads=%u status_diff=%u\n",
           mirror_irq?"mirror":"native",(unsigned long long)reference.entries,
           (unsigned long long)native.entries,(unsigned long long)reference.first_irq,
           (unsigned long long)native.first_irq,status_reads,status_diff);
    printf("status_mode=%s timer_diff=%u irq_time_diff=%u irq_unpaired=%u\n",
           mirror_status?"mirror":"native",timer_diff,irq_time_diff,irq_unpaired);
    printf("pressed=%u trig0=%u trig1=%u trig2=%u trig3=%u\n",
           (unsigned)pressed,trigger_reads[0],trigger_reads[1],trigger_reads[2],trigger_reads[3]);
    report("ASAP",&reference);
    report("Sauti",&native);
    printf("services_per_frame=%u service_diff=%u\n",services,service_diff);
    printf("return_diff=%u audio_diff=%u first_diff=%u reg_mask=%x unfinished=%llu\n",return_diff,audio_diff,first_diff,mask,
           (unsigned long long)s.abandoned_calls);
    printf("audc4_sequence_match=%d\n",reference.audc4_count==native.audc4_count &&
           !overflow && !value_diff && pairs>0);
    printf("pairs=%u value_diff=%u earlier=%u later=%u crossed=%u peak=%u "
           "residual=%u max_residual=%u overflow=%u\n",
           pairs,value_diff,earlier,later,crossed,peak,residual,max_residual,(unsigned)overflow);
    if (strict && (soft_time_diff || soft_value_diff || sp_value_diff || sp_time_diff || sp_unpaired || sp_edges!=m->sap_consol_edges ||
                   wrong_value || wrong_time || unpaired || irq_time_diff ||
                   irq_unpaired || service_diff || audio_diff)) return 1;
    return overflow || native.missing!=s.abandoned_calls || return_diff!=0;
}
