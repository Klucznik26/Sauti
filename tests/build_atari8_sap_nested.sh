#!/bin/sh
# Usage: sh tests/build_atari8_sap_nested.sh /path/to/asap build/sap-nested [--wsync104]
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 - "$1/asap.c" "$tmp/observed_asap.c" "${3:-}" <<'PY'
import hashlib, sys
from pathlib import Path
src = Path(sys.argv[1]).read_bytes()
if hashlib.sha256(src).hexdigest() != '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72':
    raise SystemExit('unreviewed ASAP generated source')
s = src.decode()
for marker, action in [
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
if sys.argv[3] == '--wsync104':
    expr = 'x <= 106 ? 106 : 220'
    if s.count(expr) != 2:
        raise SystemExit('unexpected WSYNC expression')
    s = '#define DIAGNOSTIC_WSYNC104 1\n' + s.replace(expr, 'x <= 104 ? 104 : 218')
elif sys.argv[3]:
    raise SystemExit('expected --wsync104 or no option')
Path(sys.argv[2]).write_text(s)
PY
core=src/decoders/retro/atari8
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function \
    -D_POSIX_C_SOURCE=200809L -I"$tmp" -I"$1" -I"$core" -Wl,--wrap=atari8_machine_sap_service \
    tests/probe_atari8_sap_nested.c "$core"/atari8_cpu.c "$core"/atari8_machine.c \
    "$core"/atari8_core.c "$core"/atari8_pokey.c "$core"/atari8_pcm.c "$core"/atari8_sapb.c -lm -o "$2"
