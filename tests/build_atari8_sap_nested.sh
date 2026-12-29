#!/bin/sh
# Usage: sh tests/build_atari8_sap_nested.sh /path/to/asap build/sap-nested [--wsync104] [--group-refresh] [--instant-wsync] [--single-wsync] [--asap-vcount] [--asap-consol-rmw]
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
core=src/decoders/retro/atari8
src=$1
out=$2
shift 2
python3 - "$src/asap.c" "$tmp/observed_asap.c" "$core/atari8_machine.c" "$tmp/machine.c" "$@" <<'PY'
import hashlib, sys
from pathlib import Path
src = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(src).hexdigest() != '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72':
    raise SystemExit('unreviewed ASAP generated source')
s = src.decode()
for marker, action in [
    ('\t\tbreak;\n\tcase ASAPModuleType_DLT:\n\t\tASAP_Call6502(self, player + 0x103);',
     'soft_reference(origin+self->cpu.cycle,self->cpu.memory);'),
    ('int delta = ((self->consol & 8) - (data & 8)) << 20;',
     'speaker_write(&reference,origin+self->cpu.cycle,data);'),
    ('\tif ((self->vdi & 0x4) == 0 && ASAP_IsIrq(self->asap)) {',
     'if ((self->vdi & 4)==0 && ASAP_IsIrq(self->asap)) record_irq(&reference,origin+self->cycle);'),
    ('\tCpu6502_PushPc(&self->cpu);\n\tself->cpu.memory[0xd200] = 0x8;',
     'enter(&reference,self->cpu.pc,self->cpu.s);'),
    ('\t\tint data = self->memory[self->pc++];',
     'if (self->pc==0xd20e) leave(&reference,self->s,self->memory);'),
    ('\treturn Pokey_Poke(pokey, self, addr, data, cycle);',
     'audio_write(&reference,pokey==&self->extraPokey,addr,data,origin+cycle,refresh+wsync);')]:
    if s.count(marker) != 1:
        raise SystemExit('unexpected ASAP instrumentation site')
    s = s.replace(marker, action + '\n' + marker)
marker = 'self->cpu.cycle = cycle += 9;'
if s.count(marker) != 1:
    raise SystemExit('unexpected refresh site')
s = s.replace(marker, '{ refresh += 9; ' + marker + ' }')
marker = 'self->cpu.cycle += (x <= 106 ? 106 : 220) - x;'
if s.count(marker) != 1:
    raise SystemExit('unexpected WSYNC site')
s = s.replace(marker, 'wsync += (x <= 106 ? 106 : 220) - x; ++wsync_count; ' + marker)
# Diagnostic only. Both counters must use the same release phase.
options = sys.argv[5:]
if set(options) - {'--wsync104', '--group-refresh', '--instant-wsync', '--single-wsync', '--asap-vcount', '--asap-consol-rmw'}:
    raise SystemExit('unknown timing option')
if '--wsync104' in options:
    expr = 'x <= 106 ? 106 : 220'
    if s.count(expr) != 2:
        raise SystemExit('unexpected WSYNC expression')
    s = '#define DIAGNOSTIC_WSYNC104 1\n' + s.replace(expr, 'x <= 104 ? 104 : 218')
machine = Path(sys.argv[3]).read_text()
if '--group-refresh' in options:
    # Separate diagnostic build, single machine, starting at cycle zero.
    s = '#define DIAGNOSTIC_GROUP_REFRESH 1\n' + s
    gate = 'if (!m->sap_host_scheduled) break;'
    entry = '    Atari8Trace *t = &m->trace[m->trace_next];'
    if machine.count(gate) != 1 or machine.count(entry) != 1:
        raise SystemExit('unexpected native refresh site')
    machine = machine.replace(gate, 'break;')
    machine = machine.replace(entry, '''    static uint64_t next_line;
    extern bool probe_immediate_irq;
    if (!probe_immediate_irq && m->master_cycles >= next_line) {
        if (m->master_cycles-next_line < 50) {
            for (unsigned j=0;j<9;++j) tick(m);
            m->refresh_stalls+=9;
        }
        next_line+=114;
    }
''' + entry)
if '--instant-wsync' in options:
    s = '#define DIAGNOSTIC_INSTANT_WSYNC 1\n' + s
    start = machine.index('            uint64_t cycle=m->master_cycles-1u;')
    end = machine.index('            return;', start)
    phase = 104 if '--wsync104' in options else 106
    machine = machine[:start] + f'''            while (m->master_cycles%114u!={phase}u) tick(m);
''' + machine[end:]
# ASAP checks the previous IRQST latch inside PLP, RTI and CLI, before
# the next scanline event. Preserve real seven-cycle native IRQ entry.
marker = '    unsigned cycles = atari8_cpu_step(&m->cpu);'
if machine.count(marker) != 1:
    raise SystemExit('unexpected CPU step site')
machine = machine.replace(marker, '''    extern bool probe_immediate_irq;
    extern bool probe_check_irq(uint8_t opcode);
    bool interrupted=m->cpu.irq_accepted || m->cpu.nmi_pending;
''' + marker + '''
    extern bool mirror_irq;
    if (mirror_irq && interrupted && !probe_immediate_irq && cycles) {
        /* ASAP_HandleEvent dispatches the IRQ and fetches the first
         * handler instruction in the same interpreter iteration. */
        probe_immediate_irq=true;
        Atari8MachineResult result=atari8_machine_step(m);
        probe_immediate_irq=false;
        return result;
    }
    if (!interrupted && cycles && !(m->cpu.p&ATARI8_CPU_I) && probe_check_irq(t->opcode)) {
        probe_immediate_irq=true;
        Atari8MachineResult result=atari8_machine_step(m);
        probe_immediate_irq=false;
        return result;
    }''')
cpu = Path(sys.argv[3]).with_name('atari8_cpu.c').read_text()
if '--single-wsync' in options:
    if '--instant-wsync' not in options:
        raise SystemExit('--single-wsync requires --instant-wsync')
    # ASAP only dispatches the old-value write to POKEY. Preserve the
    # bus cycle but avoid the first WSYNC strobe in this diagnostic copy.
    marker = '    wr(c, a, old);'
    if cpu.count(marker) != 1:
        raise SystemExit('unexpected CPU RMW site')
    cpu = cpu.replace(marker, '    if ((a&0xff0f)==0xd40a) (void)rd(c,a); else wr(c,a,old);')
    s = '#define DIAGNOSTIC_SINGLE_WSYNC 1\n' + s
if '--asap-consol-rmw' in options:
    # ASAP reads backing RAM for non-POKEY RMW and skips the old write.
    # Retain both bus clocks in the diagnostic CPU.
    marker = '    /* NMOS bus writes the old value before the modified value. */'
    if cpu.count(marker) != 1:
        raise SystemExit('unexpected CPU RMW read site')
    cpu = '#include "atari8_machine.h"\n' + cpu.replace(marker, '''    if ((a&0xff1f)==0xd01f) {
        old=((Atari8Machine *)c->bus)->ram[a];
        (void)rd(c,a);
    } else''')
    s = '#define DIAGNOSTIC_ASAP_CONSOL_RMW 1\n' + s
if '--asap-vcount' in options:
    s = '#define DIAGNOSTIC_ASAP_VCOUNT 1\n' + s
# Native end-of-instruction polls must not trigger an extra machine
# step before injection when the mirror controls IRQ delivery.
marker = 'c->irq_accepted=(c->irq_history&poll)!=0;'
if cpu.count(marker)!=1:
    raise SystemExit('unexpected IRQ poll site')
cpu = cpu.replace(marker, 'extern bool mirror_irq; if (mirror_irq) c->irq_accepted=false; else ' + marker)
Path(sys.argv[4]).with_name('cpu.c').write_text(cpu)
Path(sys.argv[4]).write_text(machine)
Path(sys.argv[2]).write_text(s)
PY
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function \
    -D_POSIX_C_SOURCE=200809L -I"$tmp" -I"$src" -I"$core" -Wl,--wrap=atari8_machine_sap_service \
    tests/probe_atari8_sap_nested.c "$tmp/cpu.c" "$tmp/machine.c" \
    "$core"/atari8_core.c "$core"/atari8_pokey.c "$core"/atari8_pcm.c "$core"/atari8_sapb.c -lm -o "$out"
