/* Bounded playback diagnostic; no reference code, music or WAV output. */
#include "../src/decoders/retro/atari8/atari8_sap_stream.h"
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include <errno.h>
#include <string.h>

#define EVENT_LIMIT UINT64_C(300000)

typedef struct {
    uint64_t interval, origin, events;
    bool capped;
    const Atari8Machine *machine;
    uint64_t next_frame, period;
} TraceOutput;

static bool number(const char *s, long low, long high, long *out)
{
    char *end;
    errno=0;
    long n=strtol(s,&end,10);
    if (errno || end==s || *end || n<low || n>high) return false;
    *out=n;
    return true;
}

static bool accept_event(TraceOutput *o)
{
    if (o->events>=EVENT_LIMIT) {
        o->capped=true;
        return false;
    }
    ++o->events;
    return true;
}

static void instruction(void *ctx, const Atari8Trace *t)
{
    TraceOutput *o=ctx;
    if (!accept_event(o)) return;
    printf("I\t%" PRIu64 "\t%" PRIu64 "\t%04X\t%02X %02X %02X\t%02X\t%02X\t%02X\t%02X\t%02X\t%u\t%u\n",
           o->interval,t->cycle-o->origin,(unsigned)t->pc,
           (unsigned)t->opcode,(unsigned)t->operand1,(unsigned)t->operand2,
           (unsigned)t->a,(unsigned)t->x,(unsigned)t->y,(unsigned)t->sp,
           (unsigned)t->p,(unsigned)t->irq,(unsigned)t->nmi);
}

/* Emit through the last fully committed cycle. The write observer
 * runs before the change, while interval completion includes all writes
 * at the current cycle, even at the end of the last requested frame. */
static void video_frames(TraceOutput *o, uint64_t cycle)
{
    while (o->next_frame <= cycle-o->origin) {
        if (!accept_event(o)) return;
        printf("F\t%" PRIu64, o->next_frame);
        for (unsigned chip=0; chip<(o->machine->core.stereo ? 2u : 1u); ++chip) {
            const Atari8Pokey *p=&o->machine->core.pokey[chip];
            for (unsigned i=0; i<4; ++i)
                printf(" %02X %02X",(unsigned)p->audf[i],(unsigned)p->audc[i]);
            printf(" %02X",(unsigned)p->audctl);
        }
        putchar('\n');
        o->next_frame+=o->period;
    }
}

static void write_pokey(void *ctx, uint64_t cycle, uint16_t address, uint8_t value)
{
    TraceOutput *o=ctx;
    if (o->period) {
        if (cycle>o->origin) video_frames(o,cycle-1u);
        return;
    }
    if (!accept_event(o)) return;
    printf("W\t%" PRIu64 "\t%" PRIu64 "\t%04X\t%02X\n",
           o->interval,cycle-o->origin,(unsigned)address,(unsigned)value);
}

static void snapshot(const Atari8Sapb *s, const TraceOutput *o)
{
    const Atari8Machine *m=&s->machine;
    printf("B\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%04X\t%02X\t%02X\t%02X\t%02X\t%02X\t%" PRIu64 "\t%" PRIu64,
           s->intervals,m->master_cycles-o->origin,m->frames,
           (unsigned)m->cpu.pc,(unsigned)m->cpu.a,(unsigned)m->cpu.x,
           (unsigned)m->cpu.y,(unsigned)m->cpu.sp,(unsigned)m->cpu.p,
           s->missed_intervals,s->abandoned_calls);
    for (unsigned chip=0;chip<(s->info.stereo?2u:1u);++chip) {
        const Atari8Pokey *p=&m->core.pokey[chip];
        printf("\t");
        for (unsigned i=0;i<4;++i)
            printf("%02X %02X ",(unsigned)p->audf[i],(unsigned)p->audc[i]);
        printf("%02X\t%02X\t%02X\t%02X",
               (unsigned)p->audctl,(unsigned)p->skctl,
               (unsigned)p->irq_enable,(unsigned)p->irq_pending);
        printf("\t%u,%u,%u,%u\t%u,%u,%u,%u\t%u,%u,%u",
               (unsigned)p->counter[0],(unsigned)p->counter[1],
               (unsigned)p->counter[2],(unsigned)p->counter[3],
               (unsigned)p->output[0],(unsigned)p->output[1],
               (unsigned)p->output[2],(unsigned)p->output[3],
               (unsigned)p->poly[0],(unsigned)p->poly[1],
               (unsigned)p->poly_shared);
    }
    putchar('\n');
}

int main(int argc, char **argv)
{
    long song,first,count;
    unsigned timing_flags=0;
    while (argc>1) {
        if (!strcmp(argv[argc-1],"--experimental-stimer")) timing_flags|=ATARI8_TIMING_STIMER;
        else if (!strcmp(argv[argc-1],"--experimental-slow-irq")) timing_flags|=ATARI8_TIMING_SLOW_IRQ;
        else if (!strcmp(argv[argc-1],"--stack-service")) timing_flags|=ATARI8_TIMING_SERVICE_STACK;
        else break;
        --argc;
    }
    bool events=argc==7 && !strcmp(argv[6],"--events");
    bool writes=argc==7 && !strcmp(argv[6],"--writes");
    bool video=argc==7 && !strcmp(argv[6],"--video-frames");
    if ((argc!=6 && !events && !writes && !video) || !number(argv[2],-1,255,&song) ||
        (strcmp(argv[3],"standard") && strcmp(argv[3],"frame-restart") && strcmp(argv[3],"format") && strcmp(argv[3],"auto")) ||
        !number(argv[4],0,video ? 0 : 1000000,&first) || !number(argv[5],1,100000,&count)) {
        fprintf(stderr,"Usage: %s INPUT.sap SONG format|auto|standard|frame-restart FIRST_INTERVAL COUNT [--events|--writes|--video-frames] [--experimental-stimer] [--experimental-slow-irq] [--stack-service]\n",argv[0]);
        return 2;
    }
    FILE *f=fopen(argv[1],"rb");
    if (!f) { perror(argv[1]); return 2; }
    if (fseek(f,0,SEEK_END)) { fclose(f); return 2; }
    long size=ftell(f);
    if (size<=0 || size>8L*1024*1024 || fseek(f,0,SEEK_SET)) {
        fclose(f); return 2;
    }
    uint8_t *data=malloc((size_t)size);
    if (!data) { fclose(f); return 2; }
    bool ok=fread(data,1,(size_t)size,f)==(size_t)size;
    if (fclose(f)) ok=false;
    if (!ok) { free(data); return 2; }

    bool restart=!strcmp(argv[3],"frame-restart");
    bool automatic=!strcmp(argv[3],"auto");
    if (automatic || !strcmp(argv[3],"format")) {
        Atari8SapbInfo info;
        if (timing_flags || atari8_sapb_parse(data,(size_t)size,&info)!=ATARI8_SAPB_OK) {
            free(data);
            fprintf(stderr,"format/auto requires a valid SAP B/C/D/S without timing overrides\n");
            return 1;
        }
        timing_flags=ATARI8_TIMING_STIMER;
        if (automatic) {
            Atari8SapStream *probe=NULL;
            Atari8SapbResult r=atari8_sap_stream_open_auto(&probe,data,(size_t)size,
                (int)song,48000,600000u,&restart);
            if (r!=ATARI8_SAPB_OK) {
                free(data);
                fprintf(stderr,"Auto preflight failed: %d\n",(int)r);
                return 1;
            }
            if (atari8_sap_stream_info(probe)->stack_service)
                timing_flags|=ATARI8_TIMING_SERVICE_STACK;
            atari8_sap_stream_close(probe);
        } else if (info.type=='D' && info.has_player) {
            restart=true;
            timing_flags|=ATARI8_TIMING_SERVICE_STACK;
        } else if (info.type=='B') {
            /* Use the same bounded PLAYER trial as the SDK, before tracing INIT. */
            Atari8SapbStream *probe=NULL;
            Atari8SapbResult r=atari8_sapb_stream_open_model(&probe,data,(size_t)size,
                (int)song,48000,true,false,ATARI8_STREAM_FIND_MAIN_LOOP);
            if (r!=ATARI8_SAPB_OK) {
                free(data);
                fprintf(stderr,"Scheduler probe failed: %d\n",(int)r);
                return 1;
            }
            restart=atari8_sapb_stream_frame_restart(probe);
            atari8_sapb_stream_close(probe);
        }
    }
    Atari8Sapb s={0};
    Atari8SapbResult result=atari8_sapb_open_model(
        &s,data,(size_t)size,(int)song,48000,NULL,NULL,
        restart,timing_flags);
    free(data);
    if (result!=ATARI8_SAPB_OK) {
        fprintf(stderr,"Open failed: %d\n",(int)result); return 1;
    }
    TraceOutput o={0};
    o.origin=s.machine.master_cycles;
    if (video) {
        o.machine=&s.machine;
        o.period=o.next_frame=(s.info.ntsc ? 262u : 312u)*114u;
        puts("# F: video frame end cycle, then nine audio registers per chip");
    }
    printf("# type=%c song=%u mode=%s clock=%u interval=%u stereo=%u origin=%" PRIu64 " player=%04X\n",
           s.info.type,s.selected_song,restart ? "frame-restart" : "standard",(unsigned)s.machine.pcm.clock_hz,
           (unsigned)s.info.interval,(unsigned)s.info.stereo,o.origin,
           (unsigned)s.info.player);
    printf("# stack_service=%u\n",(unsigned)s.stack_service);
    printf("# stimer=%s\n",s.machine.core.pokey[0].experimental_stimer ? "physical" : "legacy");
    puts("# trace_version=2; polys=poly4,poly5,poly9_17_shared");
    puts("# I: interval cycle PC opcode_bytes A X Y SP P IRQ NMI");
    puts("# W: interval cycle address raw_value");
    puts("# B: completed_intervals cycle PCM_frames PC A X Y SP P missed abandoned [AUDF/AUDC/AUDCTL SKCTL IRQEN IRQPENDING counters outputs polys] per chip");
    puts("# All cycles relative to playback open; B/C INIT excluded, D/S INIT included.");
    uint64_t end=(uint64_t)first+(uint64_t)count;
    while (s.intervals<end) {
        if (s.intervals==(uint64_t)first) {
            if (!video) snapshot(&s,&o);
            if (events || writes || video) {
                if (events) s.machine.observe_instruction=instruction;
                s.machine.observe_pokey_write=write_pokey;
                s.machine.observer_context=&o;
            }
        }
        o.interval=s.intervals;
        result=atari8_sapb_interval(&s);
        if (result!=ATARI8_SAPB_OK) {
            fprintf(stderr,"Interval %" PRIu64 " failed: SAP=%d machine=%d PC=%04X\n",
                    s.intervals,(int)result,(int)s.machine.status,(unsigned)s.machine.cpu.pc);
            return 1;
        }
        if (video) {
            video_frames(&o,s.machine.master_cycles);
            if (o.capped) { fputs("Video frame limit exceeded\n",stderr); return 1; }
        }
        else if (s.intervals>(uint64_t)first) snapshot(&s,&o);
        if (ferror(stdout)) return 1;
    }
    printf("# events=%" PRIu64 " capped=%u completed=%" PRIu64 "\n",
           o.events,(unsigned)o.capped,s.intervals);
    return fflush(stdout)==EOF ? 1 : 0;
}
