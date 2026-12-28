#include "atari8_sap_field.h"
#include "atari8_sapb.h"
#include <string.h>
#include <stdlib.h>

static bool eq(const uint8_t *p, size_t n, const char *s)
{
    return n == strlen(s) && memcmp(p, s, n) == 0;
}

static bool num(const uint8_t *p, size_t n, unsigned base,
                unsigned max, unsigned *out)
{
    unsigned v = 0;
    if (!n || (base == 16 && n > 4))
        return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned d;
        if (p[i] >= '0' && p[i] <= '9') d = p[i] - '0';
        else if (p[i] >= 'A' && p[i] <= 'F') d = p[i] - 'A' + 10u;
        else if (p[i] >= 'a' && p[i] <= 'f') d = p[i] - 'a' + 10u;
        else return false;
        if (d >= base || d > max || v > (max - d) / base)
            return false;
        v = v * base + d;
    }
    *out = v;
    return true;
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static bool valid_entry(unsigned address)
{
    return address < 0xffffu && !(address >= 0xd000u && address < 0xd800u);
}

static uint16_t init_entry(const Atari8SapbInfo *info)
{
    return info->type=='C' ? (uint16_t)(info->player+3u) : info->init;
}

static uint16_t play_entry(const Atari8SapbInfo *info)
{
    return info->type=='C' ? (uint16_t)(info->player+6u) : info->player;
}

/* Validate every segment before execution; optionally load it. */
static Atari8SapbResult segments(const uint8_t *data, size_t size,
                                const Atari8SapbInfo *info, Atari8Machine *m)
{
    size_t pos = info->binary_offset;
    bool any = false, init = false, player = !info->has_player || info->type=='S', music = info->type!='C';
    if (info->type=='C' && info->player>0xfff8u)
        return ATARI8_SAPB_UNSUPPORTED;
    unsigned entry_init=init_entry(info), entry_play=play_entry(info);
    if (!valid_entry(entry_init) || (info->has_player && info->type!='S' &&
        (!valid_entry(info->player) || !valid_entry(entry_play))))
        return ATARI8_SAPB_UNSUPPORTED;
    while (pos < size) {
        if (size - pos >= 2 && le16(data + pos) == 0xffffu)
            pos += 2;
        if (size - pos < 4)
            return ATARI8_SAPB_BAD_FORMAT;
        uint16_t start = le16(data + pos), end = le16(data + pos + 2);
        pos += 4;
        if (end < start)
            return ATARI8_SAPB_BAD_FORMAT;
        size_t n = (size_t)end - start + 1u;
        if (n > size - pos)
            return ATARI8_SAPB_BAD_FORMAT;
        if (entry_init >= start && entry_init <= end) init = true;
        if (entry_play >= start && entry_play <= end) player = true;
        if (info->type=='C' && info->music >= start && info->music <= end) music = true;
        /* SAP blocks are memory images, not writes to device registers.
         * Preserve backing bytes even for a segment spanning the I/O
         * window. CPU bus access still follows the hardware map. */
        if (m) memcpy(m->ram + start, data + pos, n);
        any = true;
        pos += n;
    }
    return any && init && player && music ? ATARI8_SAPB_OK : ATARI8_SAPB_BAD_FORMAT;
}

Atari8SapbResult atari8_sapb_parse(const uint8_t *data, size_t size,
                                   Atari8SapbInfo *info)
{
    if (!data || !info || size < 7 || size > 8u * 1024u * 1024u ||
        memcmp(data, "SAP\r\n", 5))
        return ATARI8_SAPB_BAD_FORMAT;
    Atari8SapbInfo x = {0};
    x.songs = 1;
    unsigned seen = 0, fast = 0, times = 0;
    size_t pos = 5;
    enum { TYPE=1, INIT=2, PLAYER=4, FAST=8, SONGS=16, DEF=32, STEREO=64, NTSC=128, MUSIC=256, COVOX=512 };
    while (pos < 16384u && pos < size) {
        if (size - pos >= 2 && le16(data + pos) == 0xffffu) {
            x.binary_offset = pos;
            break;
        }
        size_t start = pos;
        while (pos < size && pos < 16384u && data[pos] != '\r') {
            if ((data[pos] < 32 && data[pos]!='\t') || data[pos] > 126)
                return ATARI8_SAPB_BAD_FORMAT;
            ++pos;
        }
        if (pos >= 16384u || size - pos < 2 || data[pos+1] != '\n')
            return ATARI8_SAPB_BAD_FORMAT;
        size_t len = pos - start;
        const uint8_t *line = data + start;
        pos += 2;
        /* Accept empty header lines. */
        if (len == 0)
            continue;
        const uint8_t *a;
        size_t n;
        size_t k=atari8_sap_field(line,len,&a,&n);
        if (memchr(a,'\t',n)) return ATARI8_SAPB_BAD_FORMAT;
        unsigned bit = 0, v;
        if (eq(line,k,"TYPE")) {
            bit = TYPE;
            if (n != 1) return ATARI8_SAPB_BAD_FORMAT;
            if (*a != 'B' && *a != 'C' && *a != 'D' && *a != 'S') return ATARI8_SAPB_UNSUPPORTED;
            x.type=(char)*a;
        } else if (eq(line,k,"INIT") || eq(line,k,"PLAYER") || eq(line,k,"MUSIC")) {
            bit = eq(line,k,"INIT") ? INIT : (eq(line,k,"PLAYER") ? PLAYER : MUSIC);
            if (!num(a,n,16,65535u,&v)) return ATARI8_SAPB_BAD_FORMAT;
            if (bit == INIT) x.init = (uint16_t)v;
            else if (bit == PLAYER) x.player = (uint16_t)v;
            else x.music = (uint16_t)v;
        } else if (eq(line,k,"COVOX")) {
            bit=COVOX;
            if(!num(a,n,16,65535u,&v))return ATARI8_SAPB_BAD_FORMAT;
            if(v!=0xd600u)return ATARI8_SAPB_UNSUPPORTED;
            x.covox=true;x.stereo=true;
        } else if (eq(line,k,"FASTPLAY")) {
            bit = FAST;
            if (!num(a,n,10,32767u,&fast) || !fast) return ATARI8_SAPB_BAD_FORMAT;
        } else if (eq(line,k,"SONGS") || eq(line,k,"DEFSONG")) {
            bit = eq(line,k,"SONGS") ? SONGS : DEF;
            if (!num(a,n,10,bit == SONGS ? 256u : 255u,&v))
                return ATARI8_SAPB_BAD_FORMAT;
            if (bit == SONGS) {
                if (!v) return ATARI8_SAPB_BAD_FORMAT;
                x.songs = v;
            } else x.default_song = v;
        } else if (eq(line,k,"STEREO") || eq(line,k,"NTSC")) {
            bit = eq(line,k,"STEREO") ? STEREO : NTSC;
            if (n) return ATARI8_SAPB_BAD_FORMAT;
            if (bit == STEREO) x.stereo = true; else x.ntsc = true;
        } else if (eq(line,k,"AUTHOR") || eq(line,k,"NAME") || eq(line,k,"DATE")) {
            Atari8SapText *field=eq(line,k,"NAME") ? &x.metadata.name :
                (eq(line,k,"AUTHOR") ? &x.metadata.author : &x.metadata.date);
            if (!atari8_sap_text_parse(field,a,n)) return ATARI8_SAPB_BAD_FORMAT;
        } else if (eq(line,k,"TIME")) {
            /* Preserve existing acceptance; expose optional metadata. */
            if (!n || times >= 256u) return ATARI8_SAPB_BAD_FORMAT;
            x.time[times++] = atari8_sap_time_fields(a,n,true);
        } else {
            return ATARI8_SAPB_UNSUPPORTED;
        }
        if (seen & bit) return ATARI8_SAPB_BAD_FORMAT;
        seen |= bit;
    }
    if (!(seen & TYPE) || !x.binary_offset ||
        x.default_song >= x.songs || times > x.songs)
        return ATARI8_SAPB_BAD_FORMAT;
    if (x.type=='C') {
        if (!(seen & PLAYER) || !(seen & MUSIC) || (seen & INIT))
            return ATARI8_SAPB_BAD_FORMAT;
    } else {
        if (!(seen & INIT) || (seen & MUSIC) ||
            (x.type=='B' && !(seen & PLAYER)))
            return ATARI8_SAPB_BAD_FORMAT;
    }
    x.has_player = (seen & PLAYER) != 0;
    x.interval = (fast ? fast : (x.type=='S' ? 78u : (x.ntsc ? 262u : 312u))) * 114u;
    Atari8SapbResult r = segments(data,size,&x,NULL);
    if (r == ATARI8_SAPB_OK) *info = x;
    return r;
}

/* Recognize the standard 6502 idiom that saves the Atari OS immediate
 * VBI vector (VVBLKI at $0224/$0225) into the operand of an absolute JMP.
 * No file name, author, fixed player address or guest patch is used.
 * The two load/store pairs can occur in either byte order. */
static void recognize_vbi_tails(Atari8Machine *m)
{
    const uint8_t *ram=m->ram;
    for (unsigned i=0; i+11u<65536u; ++i) {
        const uint8_t *p=ram+i;
        if (p[0]!=0xad || p[2]!=2 || p[3]!=0x8d ||
            p[6]!=0xad || p[8]!=2 || p[9]!=0x8d)
            continue;
        unsigned lo, hi;
        if (p[1]==0x24 && p[7]==0x25) {
            lo=le16(p+4); hi=le16(p+10);
        } else if (p[1]==0x25 && p[7]==0x24) {
            hi=le16(p+4); lo=le16(p+10);
        } else continue;
        if (!lo || lo>=65535u || hi!=lo+1u ||
            ram[lo-1u]!=0x4c || ram[lo] || ram[hi])
            continue;
        unsigned tail=lo-1u;
        m->sap_vbi_tails[tail/8u] |= (uint8_t)(1u<<(tail%8u));
    }
}

Atari8SapbResult atari8_sapb_open_model(Atari8Sapb *s, const uint8_t *data,
                                  size_t size, int song, uint32_t rate,
                                  Atari8MachineSink sink, void *context,
                                  bool frame_restart, unsigned timing_flags)
{
    if (!s) return ATARI8_SAPB_BAD_FORMAT;
    Atari8SapbInfo info;
    Atari8SapbResult r = atari8_sapb_parse(data,size,&info);
    if (r != ATARI8_SAPB_OK) return s->status = r;
    if (song < -1 || (song >= 0 && (unsigned)song >= info.songs))
        return s->status = ATARI8_SAPB_BAD_FORMAT;
    if (frame_restart && info.type!='B' &&
        !(info.type=='D' && info.has_player)) return s->status=ATARI8_SAPB_UNSUPPORTED;
    if ((timing_flags&ATARI8_TIMING_SERVICE_STACK) &&
        (!frame_restart || info.type!='D' || !info.has_player))
        return s->status=ATARI8_SAPB_UNSUPPORTED;
    s->info = info;
    s->selected_song = song < 0 ? info.default_song : (unsigned)song;
    s->intervals = 0;
    s->missed_intervals = 0;
    s->frame_restart = frame_restart;
    s->idle_irq_timeout = false;
    s->stack_service=(timing_flags&ATARI8_TIMING_SERVICE_STACK)!=0;
    s->next_deadline = s->abandoned_calls = s->continuous_player_calls = 0;
    if (!atari8_machine_init(&s->machine,info.ntsc,info.stereo,rate,true,NULL,NULL))
        return s->status = ATARI8_SAPB_UNSUPPORTED;
    s->machine.sap_host_scheduled = true;
    s->machine.sap_covox=info.covox;
    for (unsigned ch=0;ch<(info.stereo?2u:1u);++ch) {
        /* SAP programs start with SKCTL already released. Use
         * settled prescaler phases, including propagation to audio, as
         * after a long Init. Do not advance the CPU or invent STIMER. */
        if (!(timing_flags&ATARI8_TIMING_SLOW_IRQ)) {
            s->machine.core.pokey[ch].phase28=3;
            s->machine.core.pokey[ch].phase114=30;
        }
        s->machine.core.pokey[ch].experimental_stimer=(timing_flags&ATARI8_TIMING_STIMER)!=0;
        s->machine.core.pokey[ch].experimental_slow_irq=(timing_flags&ATARI8_TIMING_SLOW_IRQ)!=0;
    }
    /* Hardware-inspired analog saturation is the SAP playback default.
     * Raw machine diagnostics retain linear PCM. */
    s->machine.nonlinear_mix = true;
    r = segments(data,size,&info,&s->machine);
    if (r != ATARI8_SAPB_OK) return s->status = r;
    s->machine.cpu.a = (uint8_t)s->selected_song;
    if (info.type=='D' || info.type=='S') {
        s->machine.sap_continuous = true;
        /* INIT is the running program, not a host subroutine. Audio
         * begins at entry; preserve CPU and master phase across chunks. */
        s->machine.cpu.pc = info.init;
        s->machine.cpu.sp = 0xff;
        s->machine.cpu.p = ATARI8_CPU_U;
        s->next_deadline = 0;
        atari8_pcm_set_band_limited(&s->machine.pcm,true);
        s->machine.sink = sink;
        s->machine.sink_context = context;
        return s->status = ATARI8_SAPB_OK;
    }
    if (frame_restart) {
        s->machine.cpu.sp = 0xff;
        s->machine.cpu.p = ATARI8_CPU_U | (s->machine.cpu.a ? 0 : ATARI8_CPU_Z);
        if (s->machine.cpu.a & 0x80u) s->machine.cpu.p |= ATARI8_CPU_N;
        if (atari8_machine_idle(&s->machine,9) != ATARI8_MACHINE_OK)
            return s->status = ATARI8_SAPB_RUNTIME;
    }
    uint64_t init_budget=(uint64_t)s->machine.pcm.clock_hz*2u;
    if (info.type=='C') {
        uint8_t selected=s->machine.cpu.a;
        s->machine.cpu.a=0x70;
        s->machine.cpu.x=(uint8_t)info.music;
        s->machine.cpu.y=(uint8_t)(info.music>>8);
        if (atari8_machine_call(&s->machine,init_entry(&info),init_budget)!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
        s->machine.cpu.a=0;
        s->machine.cpu.x=selected;
    }
    if (atari8_machine_call(&s->machine,init_entry(&info),init_budget)!=ATARI8_MACHINE_OK)
        return s->status=ATARI8_SAPB_RUNTIME;
    recognize_vbi_tails(&s->machine);
    if (frame_restart) {
        /* Begin scheduled playback on the next FASTPLAY grid point,
         * offset nine master cycles; discard INIT and alignment audio. */
        uint32_t phase = (uint32_t)(s->machine.master_cycles % info.interval);
        uint32_t wait = (info.interval + 9u - phase) % info.interval;
        if (atari8_machine_idle(&s->machine,wait) != ATARI8_MACHINE_OK)
            return s->status = ATARI8_SAPB_RUNTIME;
        s->next_deadline = s->machine.master_cycles;
    }
    /* INIT is not part of the output timeline. Keep hardware phase, but
     * start a fresh sample integrator and output frame count. */
    if (!atari8_pcm_init(&s->machine.pcm,s->machine.core.pokey[0].clock_hz,
                         rate,info.stereo ? 2u : 1u,true))
        return s->status = ATARI8_SAPB_RUNTIME;
    atari8_pcm_set_band_limited(&s->machine.pcm,true);
    s->machine.frames = 0;
    s->machine.sink = sink;
    s->machine.sink_context = context;
    return s->status = ATARI8_SAPB_OK;
}

Atari8SapbResult atari8_sapb_open_mode(Atari8Sapb *s, const uint8_t *data,
                                  size_t size, int song, uint32_t rate,
                                  Atari8MachineSink sink, void *context,
                                  bool frame_restart)
{
    return atari8_sapb_open_model(s,data,size,song,rate,sink,context,frame_restart,ATARI8_TIMING_STIMER);
}

Atari8SapbResult atari8_sapb_open(Atari8Sapb *s, const uint8_t *data,
                                  size_t size, int song, uint32_t rate,
                                  Atari8MachineSink sink, void *context)
{
    return atari8_sapb_open_mode(s,data,size,song,rate,sink,context,false);
}

static uint64_t player_budget(const Atari8Sapb *s)
{
    uint64_t budget = (uint64_t)s->info.interval * 8u;
    uint64_t ceiling = (uint64_t)s->machine.pcm.clock_hz * 2u;
    if (budget > ceiling) budget = ceiling;
    if (budget < s->info.interval) budget = s->info.interval;
    return budget;
}

/* A returning B/C PLAYER leaves the CPU parked at the host RTS marker.
 * An accepted timer IRQ must run before the next PLAYER, not wait for
 * that call to wake the CPU. Never fetch the marker as guest code. */
static Atari8MachineResult wait_after_player(Atari8Sapb *s, uint64_t deadline,
                                            uint64_t budget)
{
    Atari8Machine *m=&s->machine;
    const uint8_t sp=m->cpu.sp;
    const uint16_t marker=m->cpu.pc; /* standard $FFFF, restart $D203 */
    while (m->master_cycles<deadline) {
        if (!m->cpu.irq_accepted) {
            /* Only the primary chip drives IRQ. With no enabled timer
             * or with I set, no CPU activity can change this condition. */
            if ((m->cpu.p & ATARI8_CPU_I) || !(m->core.pokey[0].irq_enable & 7u))
                return atari8_machine_idle(m,(uint32_t)(deadline-m->master_cycles));
            if (atari8_machine_idle(m,1)!=ATARI8_MACHINE_OK) return m->status;
            /* An IRQ rising on the final bus cycle of RTS or RTI
             * missed the CPU poll. A held line has no second rising
             * edge, so sample its level on the idle clock as well. */
            if (m->cpu.irq_line) m->cpu.irq_accepted=true;
            continue;
        }
        uint64_t entered=m->master_cycles;
        do {
            if (atari8_machine_step(m)!=ATARI8_MACHINE_OK) return m->status;
            if (m->master_cycles-entered>budget) {
                /* A hung handler is not a non-returning PLAYER. */
                s->idle_irq_timeout=true;
                return m->status=ATARI8_MACHINE_BUDGET;
            }
        } while (m->cpu.pc!=marker || m->cpu.sp!=sp);
    }
    return ATARI8_MACHINE_OK;
}

/* Experimental scheduler based on observed frame-boundary behavior.
 * Guest state is retained, including the stack of an unfinished call.
 * The host models a six-cycle call and uses a reserved I/O address as
 * its return marker, without executing host code in guest RAM.
 * Each invocation is bounded by one interval plus an instruction;
 * after RTS, an IRQ may finish under its own watchdog.
 * JAM and unsupported I/O still fail. BRK is executed normally. */
static Atari8SapbResult restart_interval(Atari8Sapb *s)
{
    Atari8Machine *m=&s->machine;
    uint8_t sp=m->cpu.sp;
    m->sap_service_player=s->info.player;
    m->cpu.pc=0xd200u;
    m->trace_next=m->trace_count=m->before_zero_count=0;
    m->entered_zero=false;
    s->next_deadline+=s->info.interval;
    bool returned=false,calling=true;
    while (m->master_cycles<s->next_deadline) {
        /* Execute JSR on the CPU bus so refresh and the penultimate
         * IRQ poll apply. An IRQ accepted before JSR returns to $D200. */
        m->sap_service_fetch=calling && m->cpu.pc==0xd200u && m->cpu.sp==sp;
        Atari8MachineResult result=atari8_machine_step(m);
        if (m->sap_service_fetch && m->cpu.sp==(uint8_t)(sp-2u)) calling=false;
        m->sap_service_fetch=false;
        if (result!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
        if (m->cpu.pc==0xd203u && m->cpu.sp==sp) {
            returned=true;
            break;
        }
    }
    if (!returned) ++s->abandoned_calls;
    if (returned && wait_after_player(s,s->next_deadline,player_budget(s))!=ATARI8_MACHINE_OK)
        return s->status=ATARI8_SAPB_RUNTIME;
    /* Preserve a fixed grid even when WSYNC or a final instruction
     * overshoots one or more unusually short FASTPLAY intervals. */
    while (m->master_cycles>=s->next_deadline+s->info.interval) {
        s->next_deadline+=s->info.interval;
        ++s->missed_intervals;
    }
    ++s->intervals;
    return ATARI8_SAPB_OK;
}

/* Suspend the running INIT at an instruction boundary. Preserve only
 * architectural registers; IRQ state, cycles, memory and sound must
 * continue evolving during the PLAYER call. The host call uses an RTS
 * sentinel, with the same bounded, non-reentrant policy as B/C. */
static Atari8SapbResult continuous_interval(Atari8Sapb *s)
{
    Atari8Machine *m=&s->machine;
    uint32_t interval=s->info.interval;
    if (s->info.has_player) {
        uint16_t pc=m->cpu.pc;
        uint8_t a=m->cpu.a, x=m->cpu.x, y=m->cpu.y;
        uint8_t p=m->cpu.p, sp=m->cpu.sp;
        uint64_t budget=(uint64_t)interval*8u;
        uint64_t ceiling=(uint64_t)m->pcm.clock_hz*2u;
        if (budget>ceiling) budget=ceiling;
        if (budget<interval) budget=interval;
        /* Enter the periodic service with IRQ masked, like an NMI
         * handler. Guest CLI may enable IRQ again; do not clear the
         * pending POKEY source. Restore the interrupted P on return. */
        m->cpu.p |= ATARI8_CPU_I;
        if (atari8_machine_call(m,s->info.player,budget)!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
        m->cpu.pc=pc;
        m->cpu.a=a; m->cpu.x=x; m->cpu.y=y;
        m->cpu.p=p; m->cpu.sp=sp;
        ++s->continuous_player_calls;
    }
    /* First PLAYER is at time zero, before INIT. If a call or WSYNC
     * crosses a scheduled boundary, skip it rather than reentering. */
    s->next_deadline+=interval;
    while (m->master_cycles>s->next_deadline) {
        s->next_deadline+=interval;
        if (s->info.has_player) ++s->missed_intervals;
    }
    while (m->master_cycles<s->next_deadline) {
        if (atari8_machine_step(m)!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
    }
    ++s->intervals;
    return ATARI8_SAPB_OK;
}

/* Explicit D compatibility experiment: inject PLAYER at every grid
 * boundary, even if a previous invocation transferred control and
 * never returned. Unlike the B variant, continue executing guest code
 * after a normal return. Do not reset the CPU, stack or IRQ state at
 * deadlines; never clear an actual machine fault. */
static Atari8SapbResult continuous_restart_interval(Atari8Sapb *s)
{
    Atari8Machine *m=&s->machine;
    uint16_t pc=m->cpu.pc;
    uint8_t a=m->cpu.a, x=m->cpu.x, y=m->cpu.y;
    uint8_t p=m->cpu.p, sp=m->cpu.sp;
    /* Mask IRQ on service entry, not on the resumed INIT path. */
    m->cpu.p |= ATARI8_CPU_I;
    /* A synthetic subroutine frame, without modifying guest code. */
    m->ram[0x100u | m->cpu.sp--]=0xff;
    m->ram[0x100u | m->cpu.sp--]=0xfe;
    m->cpu.pc=s->info.player;
    ++s->continuous_player_calls;
    s->next_deadline+=s->info.interval;
    bool returned=false;
    while (m->master_cycles<s->next_deadline) {
        if (atari8_machine_step(m)!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
        if (!returned && m->cpu.pc==0xffffu && m->cpu.sp==sp) {
            m->cpu.pc=pc;
            m->cpu.a=a; m->cpu.x=x; m->cpu.y=y;
            m->cpu.p=p;
            returned=true;
        }
    }
    if (!returned) ++s->abandoned_calls;
    while (m->master_cycles>=s->next_deadline+s->info.interval) {
        s->next_deadline+=s->info.interval;
        ++s->missed_intervals;
    }
    ++s->intervals;
    return ATARI8_SAPB_OK;
}

/* Explicit instruction-backed service experiment. Unlike the legacy host
 * snapshots, the running guest saves/restores registers and flags through
 * its actual stack, with the interrupted I bit left intact. An unfinished
 * service keeps its live stack/CPU; the next deadline injects a new frame.
 * This follows ASAP's service ABI, not its grouped-refresh event timing. */
static Atari8SapbResult continuous_stack_interval(Atari8Sapb *s)
{
    Atari8Machine *m=&s->machine;
    /* A request sampled by the preceding instruction already owns the
     * next CPU boundary. Retire that IRQ entry before capturing the host
     * service context. Otherwise an RTI/IRQ loop can strand the wrapper
     * before its first PHP forever. Do not mask I or clear the source. */
    if (m->cpu.irq_accepted && atari8_machine_step(m)!=ATARI8_MACHINE_OK)
        return s->status=ATARI8_SAPB_RUNTIME;
    if (!atari8_machine_sap_service(m,s->info.player))
        return s->status=ATARI8_SAPB_RUNTIME;
    ++s->continuous_player_calls;s->next_deadline+=s->info.interval;
    bool returned=false;
    while (m->master_cycles<s->next_deadline) {
        if (atari8_machine_step(m)!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
        /* A guest can rewrite the return PC, or jump back to the same
         * PC/SP without unwinding the wrapper. Count its actual RTI. */
        const Atari8Trace *last=&m->trace[(m->trace_next+ATARI8_TRACE_SIZE-1u)%ATARI8_TRACE_SIZE];
        if (last->pc==0xd20eu && m->cpu.sp==(uint8_t)(last->sp+3u)) returned=true;
    }
    if (!returned) ++s->abandoned_calls;
    while (m->master_cycles>=s->next_deadline+s->info.interval) {
        s->next_deadline+=s->info.interval;++s->missed_intervals;
    }
    ++s->intervals;return ATARI8_SAPB_OK;
}

/* SoftSynth uses a host-driven RAM clock instead of a PLAYER call.
 * First tick is on the initial FASTPLAY grid point, as for D.
 * Unsigned byte arithmetic deliberately wraps at 0 and 255.
 * The guest CPU continues without register or stack intervention. */
static Atari8SapbResult softsynth_interval(Atari8Sapb *s)
{
    Atari8Machine *m=&s->machine;
    if (--m->ram[0x45]==0) ++m->ram[0xb07b];
    s->next_deadline+=s->info.interval;
    while (m->master_cycles<s->next_deadline) {
        if (atari8_machine_step(m)!=ATARI8_MACHINE_OK)
            return s->status=ATARI8_SAPB_RUNTIME;
    }
    ++s->intervals;
    return ATARI8_SAPB_OK;
}

static Atari8SapbResult run_interval(Atari8Sapb *s)
{
    if (!s) return ATARI8_SAPB_BAD_FORMAT;
    if (s->status != ATARI8_SAPB_OK) return s->status;
    if (s->info.type=='S') return softsynth_interval(s);
    if (s->info.type=='D') return s->stack_service ? continuous_stack_interval(s) :
        s->frame_restart ? continuous_restart_interval(s) : continuous_interval(s);
    if (s->frame_restart) return restart_interval(s);
    /* An IRQ crossing a boundary delays this call only. */
    uint64_t start = s->next_deadline ? s->next_deadline : s->machine.master_cycles;
    /* Compatibility policy: finish an overlong call, never reenter it.
     * Skip elapsed deadlines and return to the original FASTPLAY grid.
     * A non-returning routine still faults within eight periods and
     * at most two seconds of emulated time. */
    uint64_t budget=player_budget(s);
    if (atari8_machine_call(&s->machine,play_entry(&s->info),budget) != ATARI8_MACHINE_OK)
        return s->status = ATARI8_SAPB_RUNTIME;
    uint64_t spent = s->machine.master_cycles - start;
    uint64_t periods = (spent + s->info.interval - 1u) / s->info.interval;
    if (!periods) periods = 1;
    s->next_deadline=start+periods*s->info.interval;
    if (wait_after_player(s,s->next_deadline,budget)!=ATARI8_MACHINE_OK)
        return s->status=ATARI8_SAPB_RUNTIME;
    while (s->machine.master_cycles-s->next_deadline>=s->info.interval) {
        s->next_deadline+=s->info.interval;
        ++periods;
    }
    s->missed_intervals += periods - 1u;
    ++s->intervals;
    return ATARI8_SAPB_OK;
}

bool atari8_sapb_enable_declared_eof(Atari8Sapb *s)
{
    if (!s || s->status != ATARI8_SAPB_OK || s->intervals ||
        s->machine.frames || s->selected_song >= s->info.songs ||
        s->selected_song >= 256u)
        return false;
    const Atari8SapTime *t = &s->info.time[s->selected_song];
    if (t->status != ATARI8_SAP_TIME_VALID)
        return false;
    s->machine.output_limit = (uint64_t)t->duration_ms * s->machine.pcm.rate / 1000u;
    s->machine.limit_output = true;
    return true;
}

uint64_t atari8_sapb_output_frames(const Atari8Sapb *s)
{
    if (!s) return 0;
    const Atari8Machine *m = &s->machine;
    return m->limit_output && m->frames > m->output_limit
        ? m->output_limit : m->frames;
}

Atari8SapbResult atari8_sapb_interval(Atari8Sapb *s)
{
    if (!s) return ATARI8_SAPB_BAD_FORMAT;
    if (s->status != ATARI8_SAPB_OK) return s->status;
    Atari8Machine *m = &s->machine;
    if (m->limit_output && m->frames >= m->output_limit)
        return s->status = ATARI8_SAPB_EOF;
    Atari8SapbResult r = run_interval(s);
    if (r == ATARI8_SAPB_OK && m->limit_output && m->frames >= m->output_limit)
        return s->status = ATARI8_SAPB_EOF;
    return r;
}


/* Offline selection: never change the scheduler of an active stream.
 * A full finite execution pass catches failures late in the song. */
static Atari8SapbResult select_mode(const uint8_t *data,size_t size,
    int song,uint32_t rate,uint32_t max_ms,bool *frame_restart,unsigned *timing_flags,
    const Atari8SapAllocator *allocator)
{
    if (timing_flags) *timing_flags=0;
    if (!frame_restart) return ATARI8_SAPB_BAD_FORMAT;
    *frame_restart=false;
    Atari8SapbInfo info;
    Atari8SapbResult r=atari8_sapb_parse(data,size,&info);
    if (r!=ATARI8_SAPB_OK) return r;
    if (song < -1 || (song>=0 && (unsigned)song>=info.songs))
        return ATARI8_SAPB_BAD_FORMAT;
    if (rate<8000u || rate>192000u) return ATARI8_SAPB_UNSUPPORTED;
    unsigned selected=song<0?info.default_song:(unsigned)song;
    const Atari8SapTime *t=&info.time[selected];
    if (t->status!=ATARI8_SAP_TIME_VALID || t->duration_ms>max_ms)
        return ATARI8_SAPB_LIMIT;
    Atari8Sapb *s=allocator ? allocator->alloc(allocator->user,sizeof(*s)) : malloc(sizeof(*s));
    if (!s) return ATARI8_SAPB_NO_MEMORY;
    bool eligible=info.type=='B' || (info.type=='D' && info.has_player);
    bool service=timing_flags && info.type=='D' && info.has_player;
    bool standard_completed=false;
    for (unsigned mode=0;mode<(service?1u:2u);++mode) {
        bool restart=service || mode!=0;
        unsigned flags=service?ATARI8_TIMING_SERVICE_STACK:0;
        r=atari8_sapb_open_model(s,data,size,song,rate,NULL,NULL,restart,flags|ATARI8_TIMING_STIMER);
        if (r!=ATARI8_SAPB_OK) break; /* INIT failures never trigger retry */
        if (!atari8_sapb_enable_declared_eof(s)) {
            r=ATARI8_SAPB_RUNTIME;
            break;
        }
        s->machine.count_only=true; /* disposable execution state */
        unsigned long_calls=0;
        do {
            uint64_t before=s->missed_intervals;
            r=atari8_sapb_interval(s);
            if (r==ATARI8_SAPB_OK && s->missed_intervals-before>=2u && long_calls<2u)
                ++long_calls;
        } while (r==ATARI8_SAPB_OK);
        if (r==ATARI8_SAPB_EOF) {
            /* Stream auto only: repeated multi-period overruns slow the
             * PLAYER cadence even though each call eventually returns.
             * Ignore one-off stalls and the interval cut short by TIME.
             * Keep the completed standard pass if restart cannot finish. */
            if (timing_flags && info.type=='B' && !restart && long_calls==2u) {
                standard_completed=true;
                continue;
            }
            *frame_restart=restart;
            if (timing_flags) *timing_flags=flags;
            r=ATARI8_SAPB_OK;
            break;
        }
        if (mode || !eligible || s->idle_irq_timeout || r!=ATARI8_SAPB_RUNTIME ||
            s->machine.status!=ATARI8_MACHINE_BUDGET) break;
    }
    if (standard_completed && r==ATARI8_SAPB_RUNTIME)
        r=ATARI8_SAPB_OK; /* outputs still select the validated standard pass */
    if (allocator) allocator->free(allocator->user,s); else free(s);
    return r;
}

Atari8SapbResult atari8_sapb_select_mode(const uint8_t *data,size_t size,
    int song,uint32_t rate,uint32_t max_ms,bool *frame_restart)
{
    return select_mode(data,size,song,rate,max_ms,frame_restart,NULL,NULL);
}
Atari8SapbResult atari8_sapb_select_mode_alloc(const uint8_t *data,size_t size,
    int song,uint32_t rate,uint32_t max_ms,bool *frame_restart,const Atari8SapAllocator *allocator)
{
    if (frame_restart) *frame_restart=false;
    if (!allocator || !allocator->alloc || !allocator->realloc || !allocator->free)
        return ATARI8_SAPB_BAD_FORMAT;
    return select_mode(data,size,song,rate,max_ms,frame_restart,NULL,allocator);
}

Atari8SapbResult atari8_sapb_select_model_alloc(const uint8_t *data,size_t size,
    int song,uint32_t rate,uint32_t max_ms,bool *frame_restart,unsigned *timing_flags,
    const Atari8SapAllocator *allocator)
{
    if (frame_restart) *frame_restart=false;
    if (!timing_flags) return ATARI8_SAPB_BAD_FORMAT;
    *timing_flags=0;
    if (!allocator || !allocator->alloc || !allocator->realloc || !allocator->free)
        return ATARI8_SAPB_BAD_FORMAT;
    return select_mode(data,size,song,rate,max_ms,frame_restart,timing_flags,allocator);
}
