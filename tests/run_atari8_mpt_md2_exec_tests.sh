#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_MPT_MD2_EXEC_OUT:-build/md2-exec-regression-${PORTABLE:-0}}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64) "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_atari8_cpu_clocks.asm -o "$out/clock.o" ;;
    *) "$CC" $flags -c src/portable/sauti_atari8_cpu_clocks_portable.c -o "$out/clock.o" ;;
esac
common="src/decoders/retro/atari8/atari8_mpt_md2_exec.c
src/decoders/retro/atari8/atari8_mpt_md2_sampler.c
src/decoders/retro/atari8/atari8_mpt_md2_melody.c
src/decoders/retro/atari8/atari8_mpt_md2_drum.c
src/decoders/retro/atari8/atari8_mpt.c"
"$CC" $flags tests/test_atari8_mpt_md2_exec.c $common "$out/clock.o" -o "$out/unit"
"$out/unit"
if [ -n "${MPT_REFERENCE_DIR:-}" ]; then
    "$CC" $flags tests/probe_atari8_mpt_md2_exec_reference.c $common \
        src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
        src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_pcm.c src/decoders/retro/atari8/atari8_mpt_pcm.c "$out/clock.o" -lm -o "$out/reference"
    "$out/reference" "$MPT_REFERENCE_DIR/mpt.obx" "$MPT_REFERENCE_DIR/mpt.labels"
fi
printf '%s\n' 'PASS: focused MD2 instruction-boundary sampler suite'
