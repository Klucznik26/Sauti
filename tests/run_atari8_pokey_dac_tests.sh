#!/bin/sh
# Exhaustive DAC gate: independent formula, NASM/portable, real wrapper gates.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
out=${ATARI8_POKEY_DAC_OUT:-build/pokey-dac-regression}
mkdir -p "$out/nasm" "$out/portable"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
export ASAN_OPTIONS
flags="-std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
for backend in portable nasm; do
    case "$backend:${PORTABLE:-0}:$(uname -m)" in
        nasm:0:x86_64)
            "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_pokey_dac.asm -o "$out/$backend/sauti_pokey_dac.o" ;;
        nasm:*) continue ;;
        portable:*)
            "$CC" $flags -c src/portable/sauti_pokey_dac_portable.c -o "$out/$backend/sauti_pokey_dac.o" ;;
    esac
    "$CC" $flags -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pokey_dac.c \
        src/decoders/retro/atari8/atari8_pcm.c src/decoders/retro/atari8/atari8_pokey.c \
        "$out/$backend/sauti_pokey_dac.o" -lm -o "$out/$backend/test"
    printf '%s\n' "DAC backend: $backend"
    "$out/$backend/test"
    "$CC" $flags -O2 -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pcm_band.c \
        src/decoders/retro/atari8/atari8_pcm.c "$out/$backend/sauti_pokey_dac.o" -lm -o "$out/$backend/band"
    "$out/$backend/band"
    "$CC" $flags -O2 -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pokey_quiet.c \
        src/decoders/retro/atari8/atari8_pokey.c "$out/$backend/sauti_pokey_dac.o" -o "$out/$backend/quiet"
    "$out/$backend/quiet"
    "$CC" $flags -O2 -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_core_pcm.c src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
        "$out/$backend/sauti_pokey_dac.o" -lm -o "$out/$backend/core-pcm"
    "$out/$backend/core-pcm"
    "$CC" $flags tests/test_atari8_pokey_clock_kernel.c \
        "$out/$backend/sauti_pokey_dac.o" -o "$out/$backend/clock-kernel"
    "$out/$backend/clock-kernel"
    "$CC" $flags -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pokey_short_init.c \
        src/decoders/retro/atari8/atari8_pokey.c "$out/$backend/sauti_pokey_dac.o" \
        -o "$out/$backend/short-init"
    "$out/$backend/short-init"
    "$CC" $flags tests/test_atari8_pokey_receive_kernel.c \
        "$out/$backend/sauti_pokey_dac.o" -o "$out/$backend/receive-kernel"
    "$out/$backend/receive-kernel"
    "$CC" $flags -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pokey_receive.c \
        src/decoders/retro/atari8/atari8_pokey.c "$out/$backend/sauti_pokey_dac.o" \
        -o "$out/$backend/receive"
    "$out/$backend/receive"
    "$CC" $flags -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pokey_compound_join.c \
        src/decoders/retro/atari8/atari8_pokey.c "$out/$backend/sauti_pokey_dac.o" \
        -o "$out/$backend/compound_join"
    "$out/$backend/compound_join"
    "$CC" $flags -DSAUTI_POKEY_DAC_EXTERNAL tests/test_atari8_pokey_clock_filters.c \
        src/decoders/retro/atari8/atari8_pokey.c "$out/$backend/sauti_pokey_dac.o" \
        -o "$out/$backend/clock_filters"
    "$out/$backend/clock_filters"
done
