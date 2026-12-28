#include "atari8_machine.h"
#include "atari8_antic.h"
#include <string.h>

static bool io_address(uint16_t a)
{
    return a >= 0xd000u && a < 0xd800u;
}

static void sync_irq(Atari8Machine *m)
{
    atari8_cpu_set_irq(&m->cpu, atari8_core_irq(&m->core) || m->sap_serial_pad);
}

/* SAP force-break with a fast independent timer 1 and slow timer 2.
 * The generic two-tone model reloads timer 1 at the timer 2 pulse.
 * On this route the resync load lands two clocks later. An output
 * already due on the very next clock survives the resync. */
static void sap_twotone_step(Atari8Machine *m,unsigned chip)
{
    Atari8Pokey *p=&m->core.pokey[chip];
    unsigned edge=m->sap_break_edge[chip];
    m->sap_break_edge[chip]=0;
    if ((p->skctl&0x8bu)!=0x8bu || (p->audctl&0x50u)!=0x40u ||
        p->experimental_slow_irq) {
        atari8_pokey_step(p,1);
        return;
    }
    /* An independent slow timer arms a four-clock reload mask on
     * delivery. Sample it on the next clock, after any SKCTL write.
     * This also detects consecutive periods with AUDF2=0. */
    bool resync=(!edge && p->mux_block[1]==4u) || edge==2u;
    resync=resync && !p->stimer_delay;
    /* The serial data latch still reads idle-high on the SKCTL write.
     * A timer 1 pulse already committed for this clock also resyncs. */
    if (edge==1u && p->counter[0]==1u) m->sap_break_edge[chip]=2u;
    /* Run the normal timer pipelines without the immediate two-tone
     * reload. This preserves the committed fast edge and the usual
     * AUDF capture on the independent slow channels. */
    uint8_t skctl=p->skctl;
    p->skctl&=(uint8_t)~8u;
    atari8_pokey_step(p,1);
    p->skctl=skctl;
    if (resync) {
        /* Sample AUDF one clock before reload. Include the remaining
         * clock in the fast countdown. The slow divider cannot tick yet. */
        p->counter[0]=(uint32_t)p->audf[0]+5u;
        p->counter[1]=(uint32_t)p->audf[1]+1u;
        p->fast_reload_valid[0]=false;
    }
}

/* SKCTL select 010 clocks one output bit per pair of timer 4 pulses.
 * The edge detector, shifter load and output-ready latch are successive
 * clocks. A queued byte can replace the stop bit at the next frame edge. */
static void sap_transmit(Atari8SapTransmitter *tx,const Atari8Pokey *p)
{
    if (tx->ready && (tx->enable & 16u)) tx->irq=true;
    tx->ready=false;
    if (tx->delay && !--tx->delay) {
        if (tx->load) {
            /* Writes up to the load replace the same holding byte. */
            tx->pending=false;
            tx->bits=10;
            tx->ready=true;
        } else if (tx->bits) --tx->bits;
    }
    if (!(p->skctl & 0x70u)) tx->divider=false;
    else if (p->receive_timer4_pulse) {
        tx->divider=!tx->divider;
        if (tx->divider && (p->skctl & 0x20u)) {
            /* A write on the pulse itself misses the setup window. */
            tx->delay=2;
            tx->load=tx->bits<=1u && tx->pending;
        }
    }
}

static void tick(Atari8Machine *m)
{
    int16_t frame[2]={0,0};
    bool ready;
    if (m->count_only && !m->sink) {
        /* Execution-only preflight: retain the exact sample clock
         * without calculating a waveform that will be discarded. */
        m->pcm.phase+=m->pcm.rate;
        ready=m->pcm.phase>=m->pcm.clock_hz;
        if (ready) m->pcm.phase-=m->pcm.clock_hz;
    } else {
    uint8_t levels[2];
    atari8_core_levels(&m->core, levels);
    /* CONSOL bit 3 drives the one-bit speaker (active low) for every
     * executable SAP type. Relative analog gain needs reference testing.
     * Keep the PCM input within its documented 0..60 range. */
    if (m->sap_covox) {
        int32_t mixed[2]={0,0};
        for(unsigned ch=0;ch<(m->core.stereo?2u:1u);++ch){
            int32_t base=m->nonlinear_mix ? atari8_pcm_pokey_dac(&m->core.pokey[ch]) : (int32_t)levels[ch]*65535/60;
            if((m->sap_host_scheduled||m->sap_continuous)&&!(m->console_latch&8u))base+=8738;
            mixed[ch]=base+m->covox_level[ch];
        }
        /* External DACs add after the POKEY curve. Do not clip away a
         * peak before a negative COVOX contribution can cancel it. */
        ready=atari8_pcm_feed_s32(&m->pcm,mixed,frame);
    } else if (m->nonlinear_mix) {
        uint16_t analog[2]={0,0};
        for (unsigned ch=0; ch<(m->core.stereo ? 2u : 1u); ++ch) {
            unsigned value=atari8_pcm_pokey_dac(&m->core.pokey[ch]);
            /* GTIA is downstream of POKEY saturation; retain the
             * provisional speaker gain, not a calibrated analog path. */
            if ((m->sap_host_scheduled || m->sap_continuous) && !(m->console_latch & 8u))
                value+=8738u;
            analog[ch]=(uint16_t)(value>65535u ? 65535u : value);
        }
        ready=atari8_pcm_feed_u16(&m->pcm,analog,frame);
    } else {
    if ((m->sap_host_scheduled || m->sap_continuous) && !(m->console_latch & 8u)) {
        for (unsigned ch=0; ch<(m->core.stereo ? 2u : 1u); ++ch) {
            unsigned level = levels[ch] + 8u;
            levels[ch] = (uint8_t)(level > 60u ? 60u : level);
        }
    }
    ready = atari8_pcm_feed(&m->pcm, levels, frame);
    }
    }
    if (m->sap_host_scheduled && ((m->core.pokey[0].skctl&8u) ||
        (m->core.stereo && (m->core.pokey[1].skctl&8u)))) {
        sap_twotone_step(m,0);
        if (m->core.stereo) sap_twotone_step(m,1);
    } else atari8_core_step(&m->core, 1);
    ++m->master_cycles;
    /* IRQEN reaches the physical pad one clock after the bus write.
     * Only the primary chip drives the CPU input. */
    if(m->sap_continuous){
        Atari8SapTransmitter *tx=m->sap_tx;
        sap_transmit(tx,&m->core.pokey[0]);
        if(m->core.stereo)sap_transmit(tx+1,&m->core.pokey[1]);
        m->sap_serial_pad=tx->irq || ((tx->enable&8u) && !tx->bits);
    }
    /* VBI status is readable at scanline 248, physical bus slot 7,
     * independently of NMIEN (Hardware Reference 1.2/4.8). The tick
     * completes slot master_cycles-1 before bus_read samples the latch.
     * The SAP player profile deliberately has no ANTIC NMI delivery. */
    if (m->sap_host_scheduled &&
        m->master_cycles % ((m->ntsc ? 262u : 312u) * 114u) == 248u * 114u + 8u)
        m->antic_nmist = 0x40;
    sync_irq(m);
    if (ready) {
        ++m->frames;
        if (m->sink && (!m->limit_output || m->frames <= m->output_limit))
            m->sink(m->sink_context, frame);
    }
}

/* ANTIC with display DMA disabled still refreshes DRAM at cycles
 * 25,29,...,57 of each 114-cycle scanline. This headless model stalls
 * both bus directions for DMA/HALT, distinct from read-only WSYNC RDY.
 * AcidSAP CPU loop timing is checked; finer bus arbitration and display
 * DMA are not claimed. Idle time and WSYNC already advance master time. */
static void cpu_bus_tick(Atari8Machine *m, bool reading)
{
    /* RDY takes effect one cycle after a WSYNC write and only on reads.
     * Preserve both windows of an NMOS RMW, including writes at 103/104.
     * Tick sound/IRQs during the wait, without consuming CPU cycles. */
    for (;;) {
        bool held=false;
        if (reading) for (unsigned i=0;i<2;++i)
            if (m->master_cycles>=m->wsync_start[i] && m->master_cycles<m->wsync_end[i]) held=true;
        if (held) { tick(m); continue; }
        if (!m->sap_host_scheduled) break;
        unsigned h = (unsigned)(m->master_cycles % 114u);
        if (h >= 25u && h <= 57u && (h - 25u) % 4u == 0) {
            tick(m);
            ++m->refresh_stalls;
            continue; /* Refresh can consume the one free WSYNC cycle. */
        }
        break;
    }
    tick(m);
}

static void io_fault(Atari8Machine *m, uint16_t a, bool writing)
{
    m->status = ATARI8_MACHINE_IO;
    m->fault_address = a;
    m->fault_write = writing;
    m->fault_value = 0;
}

static uint8_t service_byte(const Atari8Machine *m,uint16_t a)
{
    static const uint8_t code[]={0x08,0x48,0x8a,0x48,0x98,0x48,0x20,0,0,
        0x68,0xa8,0x68,0xaa,0x68,0x40};
    if (!m->sap_service_fetch || a<0xd200u || a>0xd20eu) return m->ram[a];
    unsigned offset=a-0xd200u;
    /* SAP B uses a bare JSR at the same host entry as the SAP D
     * register-saving trampoline. Only instruction fetches see it. */
    if (!m->sap_continuous) {
        if (offset==0u) return 0x20;
        if (offset==1u) return (uint8_t)m->sap_service_player;
        if (offset==2u) return (uint8_t)(m->sap_service_player>>8);
        return m->ram[a];
    }
    return offset==7u ? (uint8_t)m->sap_service_player :
        offset==8u ? (uint8_t)(m->sap_service_player>>8) : code[offset];
}

/* Sample/read or commit/write at the end of the modeled bus cycle.
 * Every real or dummy CPU access advances POKEY and the PCM integrator. */
static uint8_t bus_read(void *context, uint16_t a)
{
    Atari8Machine *m = context;
    cpu_bus_tick(m,true);
    if (m->status != ATARI8_MACHINE_OK)
        return 0xff;
    if (m->sap_service_fetch && a==m->cpu.pc && a>=0xd200u && a<=0xd20eu)
        return service_byte(m,a);
    if (!io_address(a))
        return m->ram[a];
    if (m->sap_covox && (a & 0xff00u)==0xd600u) return m->ram[a];
    if ((a & 0xff00u) == 0xd000u) {
        unsigned reg = a & 31u;
        if (reg < 16) return 0; /* no video collisions in headless mode */
        if (reg < 20) return 1; /* released joystick triggers */
        if (reg == 20) return m->ntsc ? 15 : 1;
        if (reg == 31) return (uint8_t)(15u & ~m->console_latch);
        return 0; /* unused GTIA read bits */
    }
    if (m->sap_continuous) {
        switch (a & 0xff03u) {
        case 0xd300u:
            return (m->pia_pactl & 4u)
                ? (uint8_t)((m->pia_porta & m->pia_ddra) |
                            (uint8_t)~m->pia_ddra)
                : m->pia_ddra;
        case 0xd301u:
            /* Input pins are pulled high; bit 2 selects data vs DDR. */
            return (m->pia_pbctl & 4u)
                ? (uint8_t)((m->pia_portb & m->pia_ddrb) |
                            (uint8_t)~m->pia_ddrb)
                : m->pia_ddrb;
        case 0xd302u: return m->pia_pactl;
        case 0xd303u: return m->pia_pbctl;
        default: break;
        }
    }
    if ((a & 0xff00u) == 0xd400u) {
        unsigned reg = a & 15u;
        if (m->sap_continuous && reg<=9u)
            return 0xff; /* write-only video registers and unused 6/8 */
        /* No attached light pen, no beam latch event in this profile. */
        if (m->sap_continuous && (reg==12u || reg==13u))
            return 0xff; /* deterministic idle approximation */
        if (reg == 11)
            return atari8_antic_vcount(m->master_cycles-1u,m->ntsc);
        if (reg == 15 && m->sap_host_scheduled)
            return (uint8_t)(m->antic_nmist | 0x1fu);
        if (reg == 10 || reg == 14)
            return 0xff; /* write-only registers, idle bus approximation */
    }
    /* XL-style bus pullups, with no PBI device or cartridge attached.
     * This is not the floating-bus behavior of every Atari model. */
    if ((a & 0xff00u) == 0xd100u || a >= 0xd500u)
        return 0xff;
    uint8_t value;
    if (atari8_core_read(&m->core, a, &value)) {
        /* SEROC is live and active low even when masked in IRQEN. */
        if (m->sap_continuous && (a&0xff0fu)==0xd20eu) {
            Atari8SapTransmitter *tx=&m->sap_tx[m->core.stereo && (a&16u)];
            value = (uint8_t)((value & ~0x18u) | atari8_sap_tx_status(tx));
        }
        return value;
    }
    io_fault(m, a, false);
    return 0xff;
}

static void bus_write(void *context, uint16_t a, uint8_t value)
{
    Atari8Machine *m = context;
    cpu_bus_tick(m,false);
    if (m->status != ATARI8_MACHINE_OK)
        return;
    if (!io_address(a)) {
        m->ram[a] = value;
        return;
    }
    if(m->sap_covox && (a & 0xff00u)==0xd600u){
        unsigned dac=a&3u,ch=(dac==0u||dac==3u)?0u:1u;
        ++m->sap_covox_writes;
        if(m->covox[dac]!=value){
            ++m->sap_covox_edges;m->covox[dac]=value;
            int sum=(int)m->covox[ch==0u?0u:1u]+m->covox[ch==0u?3u:2u]-256;
            /* ASAP's documented delta ratio: 2 units per DAC step versus
             * a POKEY peak of 1023. Round the normalized sum symmetrically.
             * This relative gain is not analog hardware calibration. */
            int scaled=sum*131070;m->covox_level[ch]=(scaled+(scaled<0?-511:511))/1023;
        }
        return;
    }
    if ((a & 0xff00u) == 0xd000u) {
        unsigned reg = a & 31u;
        /* No display or collision hardware in this music runtime. */
        if (reg == 31) {
            if (m->sap_host_scheduled || m->sap_continuous) {
                ++m->sap_consol_writes;
                if ((m->console_latch ^ value) & 8u) ++m->sap_consol_edges;
            }
            m->console_latch = value & 15u;
        }
        return;
    }
    if (m->sap_continuous && (a & 0xff03u)==0xd300u) {
        if (m->pia_pactl & 4u) m->pia_porta = value;
        else m->pia_ddra = value;
        return;
    }
    if (m->sap_continuous && (a & 0xff03u)==0xd301u) {
        /* SAP has a flat 64 KiB RAM map, not XL/XE ROMs or extra banks.
         * Preserve PIA state without remapping the guest music image. */
        if (m->pia_pbctl & 4u) m->pia_portb = value;
        else m->pia_ddrb = value;
        return;
    }
    if (m->sap_continuous && (a & 0xff03u)==0xd303u) {
        if (!(value & 1u) && ((value & 0x20u) || !(value & 8u))) {
            m->pia_pbctl = value & 0x3fu;
            return;
        }
    }
    if (m->sap_continuous && (a & 0xff03u)==0xd302u) {
        /* Headless port A, no attached peripheral. Support control
         * writes without enabled CA1/CA2 interrupts. */
        if (!(value & 1u) && ((value & 0x20u) || !(value & 8u))) {
            m->pia_pactl = value & 0x3fu;
            return;
        }
    }
    if ((a & 0xff00u) == 0xd400u) {
        unsigned reg = a & 15u;
        /* SAP timing assumes graphics DMA disabled, even when a rip
         * carries original video setup. Record requests explicitly;
         * do not run a display list or invent video bus stalls. */
        if (m->sap_continuous &&
            (reg<=5u || reg==7u || reg==9u)) {
            m->antic_video[reg]=value;
            if (reg==0) {
                m->antic_dmactl = value & 0x3fu;
                if (value & 0x2cu) ++m->sap_video_dma_requests;
            }
            return;
        }
        if (reg == 10) {
            /* Bus accesses commit after tick; physical write cycle is -1.
             * Altirra Hardware Reference 4.9: deadline 103, release 105,
             * one more available CPU cycle, and writes ignore RDY. */
            uint64_t cycle=m->master_cycles-1u;
            unsigned h=(unsigned)(cycle%114u),slot=m->wsync_next;
            m->wsync_start[slot]=m->master_cycles+1u;
            m->wsync_end[slot]=cycle-h+105u+(h>=104u?114u:0u);
            m->wsync_next=slot^1u;
            return;
        }
        if (reg == 11) return; /* VCOUNT is read-only */
        if (reg == 14 && (m->sap_host_scheduled || !(value & 0xc0u))) {
            /* SAP B/C use host calls, not ANTIC NMI dispatch.
             * Strict machine mode still rejects active ANTIC sources. */
            m->antic_nmien = value & 0xc0u;
            return;
        }
        if (reg == 15 && m->sap_host_scheduled) {
            m->antic_nmist = 0;
            return;
        }
    }
    if ((a & 0xff00u) == 0xd100u || a >= 0xd500u)
        return; /* no expansion device to receive the write */
    if (m->observe_pokey_write && (a & 0xff00u)==0xd200u)
        m->observe_pokey_write(m->observer_context,m->master_cycles,a,value);
    if (m->pokey_profile && (a & 0xff00u)==0xd200u) {
        Atari8PokeyProfile *p=m->pokey_profile;
        unsigned chip=m->core.stereo && (a & 0x10u) ? 1u : 0u;
        unsigned reg=a & 15u;
        if (reg<8u && (reg & 1u)) ++p->audc[chip][reg/2u][value>>4];
        else if (reg==8u) ++p->audctl[chip][value];
        else if (reg==9u) ++p->stimer[chip];
        else if (reg==15u) ++p->skctl[chip][value];
    }
    if (m->sap_continuous && (a & 0xff00u)==0xd200u &&
        (a & 15u)<=8u)
        ++m->sap_pokey_audio_writes;
    /* Keep serial interrupts local to continuous SAP D/S. */
    if ((m->sap_continuous || m->sap_host_scheduled) && (a & 0xff00u)==0xd200u) {
        if (m->sap_continuous) {
            unsigned chip=m->core.stereo && (a&16u);
            Atari8SapTransmitter *tx=&m->sap_tx[chip];
            if ((a&15u)==13u) {
                tx->pending=(m->core.pokey[chip].skctl&3u)!=0;
            } else if ((a&15u)==15u && !(value&3u)) {
                tx->pending=tx->load=tx->ready=false;
                tx->delay=tx->bits=0;
            } else if ((a&15u)==14u) {
                if (value&0xf8u) ++m->sap_non_timer_irq_requests;
                tx->enable=value&0x18u;
                if (!(value&16u))tx->irq=false;
                value &= 7u;
            }
        }
        if (m->sap_host_scheduled && (a&15u)==15u) {
            unsigned chip=m->core.stereo && (a&16u);
            uint8_t old=m->core.pokey[chip].skctl;
            m->sap_break_edge[chip]=(value&0x8bu)==0x8bu && !(old&0x80u);
        }
        /* SKCTL $23 selects a serial output clock with normal audio
         * clocks running. In the disconnected SIO profile it has the
         * same modeled audio behavior as $03; retain raw SKCTL below. */
        if ((a & 15u)==15u && value==0x23u) {
            unsigned chip=m->core.stereo && (a & 0x10u) ? 1u : 0u;
            if (!atari8_core_write(&m->core,a,3u)) {
                io_fault(m,a,true);
                m->fault_value=value;
                return;
            }
            m->core.pokey[chip].skctl=value;
            ++m->sap_serial_clock_requests;
            sync_irq(m);
            return;
        }
    }
    if (!atari8_core_write(&m->core, a, value)) {
        io_fault(m, a, true);
        m->fault_value = value;
        return;
    }
    sync_irq(m);
}

bool atari8_machine_init(Atari8Machine *m, bool ntsc, bool stereo,
                         uint32_t rate, bool dc_block,
                         Atari8MachineSink sink, void *context)
{
    if (!m)
        return false;
    memset(m, 0, sizeof(*m));
    atari8_core_reset(&m->core, ntsc, stereo);
    if (!atari8_pcm_init(&m->pcm, m->core.pokey[0].clock_hz, rate,
                         stereo ? 2u : 1u, dc_block)) {
        m->status = ATARI8_MACHINE_BAD_ARGUMENT;
        return false;
    }
    m->ntsc = ntsc;
    memset(m->covox,128,sizeof m->covox);
    m->console_latch = 8; /* OS-style idle console */
    /* Virtual XL-style port B with all RAM visible and no peripherals. */
    m->pia_pactl = 0x3c;
    m->pia_porta = 0xff;
    m->pia_pbctl = 0x3c;
    m->pia_ddrb = 0xff;
    m->pia_portb = 0xfe;
    m->sink = sink;
    m->sink_context = context;
    atari8_cpu_init(&m->cpu, bus_read, bus_write, m, 0);
    return true;
}

bool atari8_machine_load(Atari8Machine *m, uint16_t address,
                         const uint8_t *data, size_t size)
{
    if (!m || m->status != ATARI8_MACHINE_OK ||
        (!data && size) || size > 65536u - (size_t)address)
        return false;
    if (size && address < 0xd800u && (size_t)address + size > 0xd000u)
        return false;
    if (size)
        memmove(m->ram + address, data, size);
    return true;
}

Atari8MachineResult atari8_machine_step(Atari8Machine *m)
{
    if (!m)
        return ATARI8_MACHINE_BAD_ARGUMENT;
    if (m->status != ATARI8_MACHINE_OK)
        return m->status;
    sync_irq(m);
    Atari8Trace *t = &m->trace[m->trace_next];
    *t = (Atari8Trace){
        .pc = m->cpu.pc, .opcode = service_byte(m,m->cpu.pc),
        .operand1 = service_byte(m,(uint16_t)(m->cpu.pc + 1u)),
        .operand2 = service_byte(m,(uint16_t)(m->cpu.pc + 2u)),
        .a = m->cpu.a, .x = m->cpu.x, .y = m->cpu.y,
        .sp = m->cpu.sp, .p = m->cpu.p,
        .irq = m->cpu.irq_line, .nmi = m->cpu.nmi_pending,
        .irq_vector = (uint16_t)(m->ram[0xfffe] | ((uint16_t)m->ram[0xffff] << 8)),
        .cycle = m->master_cycles
    };
    m->trace_next = (m->trace_next + 1u) % ATARI8_TRACE_SIZE;
    if (m->trace_count < ATARI8_TRACE_SIZE) ++m->trace_count;
    if (m->observe_instruction)
        m->observe_instruction(m->observer_context,t);
    unsigned cycles = atari8_cpu_step(&m->cpu);
    if (m->cpu.pc == 0 && t->pc != 0 && !m->entered_zero) {
        m->entered_zero = true;
        m->first_zero = *t;
        m->before_zero_count = m->trace_count;
        for (unsigned i = 0; i < m->trace_count; ++i)
            m->before_zero[i] = m->trace[(m->trace_next + ATARI8_TRACE_SIZE - m->trace_count + i) % ATARI8_TRACE_SIZE];
    }
    if (!cycles && m->status == ATARI8_MACHINE_OK)
        m->status = ATARI8_MACHINE_CPU_STOP;
    return m->status;
}

bool atari8_machine_sap_service(Atari8Machine *m,uint16_t player)
{
    if (!m || m->status!=ATARI8_MACHINE_OK || !m->sap_continuous ||
        m->cpu.stopped || io_address(player)) return false;
    m->sap_service_fetch=true; m->sap_service_player=player;
    m->ram[0x100u|m->cpu.sp--]=(uint8_t)(m->cpu.pc>>8);
    m->ram[0x100u|m->cpu.sp--]=(uint8_t)m->cpu.pc;
    m->cpu.pc=0xd200u;
    return true;
}

Atari8MachineResult atari8_machine_idle(Atari8Machine *m, uint32_t cycles)
{
    if (!m)
        return ATARI8_MACHINE_BAD_ARGUMENT;
    if (m->status != ATARI8_MACHINE_OK)
        return m->status;
    while (cycles--)
        tick(m);
    return m->status;
}

/* A few legacy SAP-B images invoke an original VBI handler directly.
 * They restore their saved scratch area and tail-jump through an
 * uninstalled previous VBI vector instead of executing RTS.
 * Accept only a recognized chain site and an intact host stack frame.
 * This is a host ABI adaptation, never a change to the CPU instruction. */
static bool sap_vbi_return(const Atari8Machine *m, uint8_t sp, uint16_t entry)
{
    uint16_t vector = (uint16_t)(m->ram[0x224] | ((uint16_t)m->ram[0x225] << 8));
    if (!m->sap_host_scheduled || m->cpu.pc != 0 ||
        m->cpu.sp != (uint8_t)(sp-2u) || !m->trace_count ||
        (vector != 0 && vector != entry) || m->ram[0] ||
        m->ram[0x100u | sp] != 0xff ||
        m->ram[0x100u | (uint8_t)(sp-1u)] != 0xfe)
        return false;
    const Atari8Trace *t = &m->trace[(m->trace_next+ATARI8_TRACE_SIZE-1u)%ATARI8_TRACE_SIZE];
    return t->opcode == 0x4c && !t->operand1 && !t->operand2 &&
           !t->nmi && (!t->irq || (t->p & ATARI8_CPU_I)) &&
           (m->sap_vbi_tails[t->pc/8u] & (1u << (t->pc%8u)));
}

Atari8MachineResult atari8_machine_call(Atari8Machine *m, uint16_t entry,
                                        uint64_t cycle_budget)
{
    if (!m)
        return ATARI8_MACHINE_BAD_ARGUMENT;
    if (m->status != ATARI8_MACHINE_OK)
        return m->status;
    if (!cycle_budget || entry == 0xffffu || io_address(entry))
        return ATARI8_MACHINE_BAD_ARGUMENT;
    if (m->cpu.stopped)
        return m->status = ATARI8_MACHINE_CPU_STOP;
    uint8_t sp = m->cpu.sp;
    /* RTS increments the pulled address: $FFFE -> $FFFF. */
    m->ram[0x100u | m->cpu.sp] = 0xff;
    --m->cpu.sp;
    m->ram[0x100u | m->cpu.sp] = 0xfe;
    --m->cpu.sp;
    m->cpu.pc = entry;
    m->trace_next = m->trace_count = 0;
    m->entered_zero = false;
    m->before_zero_count = 0;
    uint64_t start = m->master_cycles;
    while (m->master_cycles - start < cycle_budget) {
        Atari8MachineResult r = atari8_machine_step(m);
        if (r != ATARI8_MACHINE_OK)
            return r;
        if (m->master_cycles - start > cycle_budget)
            break;
        if (m->cpu.pc == 0xffffu && m->cpu.sp == sp)
            return ATARI8_MACHINE_OK;
        if (sap_vbi_return(m,sp,entry)) {
            /* Consume the synthetic host frame without executing
             * arbitrary zero-page data. As with host call setup, no
             * guest instruction or bus cycles are fabricated. */
            m->cpu.sp = sp;
            m->cpu.pc = 0xffffu;
            ++m->sap_vbi_returns;
            return ATARI8_MACHINE_OK;
        }
    }
    return m->status = ATARI8_MACHINE_BUDGET;
}
