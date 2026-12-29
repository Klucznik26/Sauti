/* SAP D services at integer multiples of the video rate. Only aggregate diagnostics leave the probe. */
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
    if ((addr&15)<9) t->audio[9*chip+(addr&15)]=(uint8_t)value;
}

#include "observed_asap.c"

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
    if (step->pc==0xd20e && !m->cpu.irq_accepted && !step->nmi)
        leave(&native,step->sp,m->ram);
}

static void write_event(void *context,uint64_t cycle,uint16_t addr,uint8_t value)
{
    Atari8Machine *m=context;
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
    pressed=argc==5 && !strcmp(argv[4],"--pressed");
    if (argc!=4 && !pressed) return 2;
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
    if (atari8_sapb_open_model(&s,data,size,(int)song,48000,NULL,NULL,true,
        ATARI8_TIMING_SERVICE_STACK|ATARI8_TIMING_STIMER)!=ATARI8_SAPB_OK ||
        s.info.type!='D' || !s.info.has_player ||
        !s.info.interval) return 2;
    unsigned period=114u*(s.info.ntsc?262u:312u);
    if (period%s.info.interval) return 2;
    unsigned services=period/s.info.interval;
    ASAP *a=ASAP_New();
    if (!a || !ASAP_Load(a,argv[1],data,(int)size) || !ASAP_PlaySong(a,(int)song,-1)) return 2;
    Atari8Machine *m=&s.machine;
    bus_read=m->cpu.read;
    m->cpu.read=native_read;
    m->observer_context=m;
    m->observe_instruction=observe;
    m->observe_pokey_write=write_event;
    m->count_only=true;
    unsigned service_diff=0,audio_diff=0,return_diff=0,first_diff=0,mask=0;
    for (long i=0;i<frames;++i) {
        origin=(uint64_t)i*period;
        ASAP_DoFrame(a);
        for (unsigned j=0;j<services;++j)
            if (atari8_sapb_interval(&s)!=ATARI8_SAPB_OK) return 2;
        if (memcmp(reference.audio,native.audio,sizeof native.audio)) {
            if (!audio_diff) first_diff=(unsigned)i+1;
            ++audio_diff;
            for (unsigned j=0;j<sizeof native.audio;++j)
                if (reference.audio[j]!=native.audio[j]) mask|=1u<<j;
        }
        if (reference.slot!=services || native.slot!=services) return 2;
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
    ASAP_Delete(a);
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
    return overflow || native.missing!=s.abandoned_calls || return_diff!=0;
}
