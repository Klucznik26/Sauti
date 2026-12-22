#!/bin/sh
# Optional original external AcidSAP assertions, both actual POKEY backends.
# No external source or guest binary is bundled or linked into the library.
set -eu
cd "$(dirname "$0")/.."
: "${ACIDSAP_ASYNC_RECEIVE_FILE:?set the path to original pokey_asyncrecv.sap}"
CC=${CC:-cc}
out=${ATARI8_RECEIVE_ACID_OUT:-build/pokey-receive-acid}
mkdir -p "$out"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
export ASAN_OPTIONS
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
common="src/decoders/retro/atari8/atari8_cpu.c
src/decoders/retro/atari8/atari8_machine.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c
src/decoders/retro/atari8/atari8_sapb.c
src/decoders/retro/atari8/atari8_sapb_stream.c
src/decoders/retro/atari8/atari8_sap_stream.c
src/decoders/retro/atari8/atari8_sapr.c"
for backend in portable nasm; do
    case "$backend:${PORTABLE:-0}:$(uname -m)" in
        nasm:0:x86_64)
            "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_pokey_dac.asm -o "$out/$backend.o" ;;
        nasm:*) continue ;;
        portable:*)
            "$CC" $flags -c src/portable/sauti_pokey_dac_portable.c -o "$out/$backend.o" ;;
    esac
    "$CC" $flags -DSAUTI_POKEY_DAC_EXTERNAL tests/probe_atari8_pokey_receive_acid.c \
        $common "$out/$backend.o" -lm -o "$out/$backend"
    printf '%s\n' "AcidSAP receive backend: $backend"
    "$out/$backend" "$ACIDSAP_ASYNC_RECEIVE_FILE"
done
