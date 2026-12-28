/* One SAP D service per video frame. Only aggregate diagnostics leave the probe. */
#include "atari8_sapb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned calls, returns, missing, multiple, redirected, changed_sp;
    unsigned pc, sp, frame_returns;
    uint8_t audio[18];
    unsigned audc4_count, audc4_volume;
    uint64_t audc4_hash;
} Trace;

static Trace reference, native;
static void enter(Trace *t, unsigned pc, unsigned sp)
{
    t->pc=pc;
    t->sp=sp;
    t->frame_returns=0;
    ++t->calls;
}

/* Compare only the first wrapper RTI with this frame's entry. A guest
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
    if (!t->frame_returns) ++t->missing;
    if (t->frame_returns>1) ++t->multiple;
}

static void audio_write(Trace *t, unsigned chip, unsigned addr, unsigned value)
{
    if (!chip && (addr&15)==7) {
        ++t->audc4_count;
        if (value&16) ++t->audc4_volume;
        t->audc4_hash=(t->audc4_hash^(uint8_t)value)*1099511628211ULL;
    }
    if ((addr&15)<9) t->audio[9*chip+(addr&15)]=(uint8_t)value;
}

#include "observed_asap.c"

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
    (void)cycle;
    audio_write(&native,m->core.stereo && (addr&16),addr,value);
}

static void report(const char *name,const Trace *t)
{
    printf("%s audc4=%u volume_only=%u ",name,t->audc4_count,t->audc4_volume);
    printf("calls=%u returns=%u missing=%u multiple=%u redirected=%u changed_sp=%u\n",
           t->calls,t->returns,t->missing,t->multiple,t->redirected,t->changed_sp);
}

int main(int argc,char **argv)
{
    if (argc!=4) return 2;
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
        s.info.interval!=114u*(s.info.ntsc?262u:312u)) return 2;
    ASAP *a=ASAP_New();
    if (!a || !ASAP_Load(a,argv[1],data,(int)size) || !ASAP_PlaySong(a,(int)song,-1)) return 2;
    Atari8Machine *m=&s.machine;
    m->observer_context=m;
    m->observe_instruction=observe;
    m->observe_pokey_write=write_event;
    m->count_only=true;
    unsigned audio_diff=0,return_diff=0,first_diff=0,mask=0;
    for (long i=0;i<frames;++i) {
        ASAP_DoFrame(a);
        if (atari8_sapb_interval(&s)!=ATARI8_SAPB_OK) return 2;
        if (memcmp(reference.audio,native.audio,sizeof native.audio)) {
            if (!audio_diff) first_diff=(unsigned)i+1;
            ++audio_diff;
            for (unsigned j=0;j<sizeof native.audio;++j)
                if (reference.audio[j]!=native.audio[j]) mask|=1u<<j;
        }
        if (reference.calls!=i+1 || native.calls!=i+1) return 2;
        finish(&native);
        finish(&reference);
        if (reference.frame_returns!=native.frame_returns) ++return_diff;
    }
    ASAP_Delete(a);
    report("ASAP",&reference);
    report("Sauti",&native);
    printf("return_diff=%u audio_diff=%u first_diff=%u reg_mask=%x unfinished=%llu\n",return_diff,audio_diff,first_diff,mask,
           (unsigned long long)s.abandoned_calls);
    printf("audc4_sequence_match=%d\n",reference.audc4_count==native.audc4_count &&
           reference.audc4_hash==native.audc4_hash);
    return native.missing!=s.abandoned_calls || return_diff!=0;
}
