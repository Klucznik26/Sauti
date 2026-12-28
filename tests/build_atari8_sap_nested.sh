#!/bin/sh
# Usage: sh tests/build_atari8_sap_nested.sh /path/to/asap build/sap-nested
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
python3 - "$1/asap.c" "$tmp/observed_asap.c" <<'PY'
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
     'audio_write(&reference,pokey==&self->extraPokey,addr,data);')]:
    if s.count(marker) != 1:
        raise SystemExit('unexpected ASAP instrumentation site')
    s = s.replace(marker, action + '\n' + marker)
Path(sys.argv[2]).write_text(s)
PY
core=src/decoders/retro/atari8
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function \
    -D_POSIX_C_SOURCE=200809L -I"$tmp" -I"$1" -I"$core" -Wl,--wrap=atari8_machine_sap_service \
    tests/probe_atari8_sap_nested.c "$core"/atari8_cpu.c "$core"/atari8_machine.c \
    "$core"/atari8_core.c "$core"/atari8_pokey.c "$core"/atari8_pcm.c "$core"/atari8_sapb.c -lm -o "$2"
