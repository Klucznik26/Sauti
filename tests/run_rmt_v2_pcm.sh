#!/bin/bash
# Test-only ASAP and C012294 references. No downloads or product linkage.
set -euo pipefail
cd "$(dirname "$0")/.."
asap=${ASAP_SOURCE:?set ASAP_SOURCE to the local ASAP source directory}
chip=${RMT_POKEY_REFERENCE_DIR:?set RMT_POKEY_REFERENCE_DIR to the local C012294 directory}
out=${1:?pass a new output directory}
mkdir "$out"
src=src/decoders/retro/atari8
flags=(-std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie)
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
make build/sauti_rmt_row.o build/sauti_pokey_dac.o build/sauti_rmt_pcm.o
for backend in c nasm; do
    kernels=()
    pcm=src/portable/sauti_rmt_pcm_portable.c
    if [[ $backend == nasm ]]; then
        kernels=(-DSAUTI_RMT_ROW_EXTERNAL -DSAUTI_POKEY_DAC_EXTERNAL build/sauti_rmt_row.o build/sauti_pokey_dac.o)
        pcm=build/sauti_rmt_pcm.o
    fi
    common=("$src"/atari8_{rmt,rmt_voice,rmt_cycle,rmt_player,pokey,pcm}.c "${kernels[@]}")
    cc "${flags[@]}" tests/trace_atari8_rmt_writes.c "${common[@]}" -lm -o "$out/trace-$backend"
    cc "${flags[@]}" -I"$chip" -Iinclude -Isrc/maktabasauti -DRMT_COMPARE_PLAYER \
        tests/probe_rmt_sap_pcm_sdk.c "$chip/c012294.c" src/sauti_decoder.c "$pcm" \
        "$src"/{sauti_decoder_rmt,maktabasauti_rmt,atari8_core,atari8_rmt_stream}.c \
        src/maktabasauti/mks_{alloc,pcm,reader,io,core,nolegacy,registry,decoder}.c \
        "${common[@]}" -lm -o "$out/sdk-$backend"
    python3 tests/probe_rmt_v2_pcm.py "$asap" "$chip" "$out/trace-$backend" \
        "$out/sdk-$backend" "$out/$backend.json"
done
python3 - "$out" <<'PY'
import json
from pathlib import Path
import sys
a,b = [json.loads((Path(sys.argv[1])/f'{name}.json').read_bytes())['rows'] for name in ('c','nasm')]
if a != b:
    raise SystemExit('C and NASM results differ')
print('PASS identical C and NASM reports')
PY
