#!/bin/sh
# Independent original-ASAP preserved-service ABI/CPU oracle.
set -eu
cd "$(dirname "$0")/.."
: "${SAP_ASAP_SOURCE_DIR:?set to separately obtained ASAP source}"
out=${ATARI8_SAP_SERVICE_OUT:-build/sap-service-reference}
mkdir -p "$out"
"${PYTHON:-python3}" - "$SAP_ASAP_SOURCE_DIR" "$out" <<'PY'
import hashlib,json,sys
from pathlib import Path
source,out=Path(sys.argv[1]),Path(sys.argv[2])
p=source/'asap.c';original=p.read_bytes()
if hashlib.sha256(original).hexdigest()!='08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72':
 raise SystemExit('unreviewed ASAP generated source')
s=original.decode()
marker='\t\tint data = self->memory[self->pc++];'
assert s.count(marker)==1
s=s.replace(marker,'\t\tsap_service_observe(self);\n'+marker)
marker='static void Cpu6502_DoFrame(Cpu6502 *self, int cycleLimit);'
assert s.count(marker)==1
s=s.replace(marker,marker+'\nstatic void sap_service_observe(Cpu6502 *self);')
s+='\n'+Path('tests/asap_sap_service_bridge.inc').read_text()
(out/'oracle.c').write_text(s)
inputs=[p,source/'asap.h',Path('tests/asap_sap_service_bridge.inc'),Path('tests/sap_service_oracle.h'),Path('tests/probe_atari8_sap_service_reference.c')]
(out/'inputs.json').write_text(json.dumps({str(p.resolve()):hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs},indent=2)+'\n')
PY
flags="-std=c99 -pedantic -Wall -Wextra -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
"${CC:-cc}" $flags -D_POSIX_C_SOURCE=200809L -Wno-unused-function -Wno-unused-parameter -I"$SAP_ASAP_SOURCE_DIR" -Itests -c "$out/oracle.c" -o "$out/oracle.o"
"${CC:-cc}" $flags -Werror tests/probe_atari8_sap_service_reference.c src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_sapb.c src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c "$out/oracle.o" -lm -o "$out/compare"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1} "$out/compare"
