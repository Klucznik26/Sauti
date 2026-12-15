#!/bin/sh
# Optional independent original-ASAP CPU oracle; no upstream code bundled.
set -eu
cd "$(dirname "$0")/.."
: "${SAP_ASAP_SOURCE_DIR:?set SAP_ASAP_SOURCE_DIR to an external ASAP source tree}"
CC=${CC:-cc}
out=${ATARI8_COVOX_CPU_OUT:-build/covox-cpu-reference}
mkdir -p "$out"
"${PYTHON:-python3}" - "$SAP_ASAP_SOURCE_DIR" "$out" <<'PY'
import hashlib,json,sys
from pathlib import Path
source,out=Path(sys.argv[1]),Path(sys.argv[2])
path=source/'asap.c';original=path.read_text()
marker='static void ASAP_PokeHardware(ASAP *self, int addr, int data)\n{'
if original.count(marker)!=1:
    raise SystemExit('unsupported external ASAP hardware-write definition')
# Keep all original calls/prototypes directed to the test observer, replacing
# only the implementation definition. The original source tree is untouched.
body=original.replace(marker,'static void ASAP_PokeHardware_unobserved(ASAP *self, int addr, int data)\n{')
body+='\n'+Path('tests/asap_covox_cpu_bridge.inc').read_text()
(out/'oracle.c').write_text(body)
inputs=[path,source/'asap.h',Path('tests/asap_covox_cpu_bridge.inc'),Path('tests/covox_cpu_oracle.h'),
        Path('tests/probe_atari8_covox_cpu_reference.c'),Path('tests/run_atari8_covox_cpu_reference.sh')]
(out/'reference-inputs.json').write_text(json.dumps({str(p.resolve()):hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs},indent=2)+'\n')
PY
flags="-std=c99 -pedantic -Wall -Wextra -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
# Reference and native code both use sanitizers; the external generated source
# gets its own warning policy so we do not edit it to satisfy native -Werror.
"$CC" $flags -D_POSIX_C_SOURCE=200809L -Wno-unused-function -Wno-unused-parameter -I"$SAP_ASAP_SOURCE_DIR" -Itests -c "$out/oracle.c" -o "$out/oracle.o"
"$CC" $flags -Werror tests/probe_atari8_covox_cpu_reference.c \
    src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_machine.c \
    src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c "$out/oracle.o" -lm -o "$out/reference"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
"$out/reference"
