#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
"${PYTHON:-python3}" tests/test_atari8_asapscan_sapr.py
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_LZSS_CUSTOM_OUT:-build/lzss-custom-regression/${PORTABLE:-0}}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64) "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_lzss_custom_match.asm -o "$out/match.o" ;;
    *) "$CC" $flags -c src/portable/sauti_lzss_custom_match_portable.c -o "$out/match.o" ;;
esac
"$CC" $flags -Dsauti_lzss_custom_match=sauti_lzss_custom_match_reference -c src/portable/sauti_lzss_custom_match_portable.c -o "$out/match-reference.o"
"$CC" $flags tests/test_atari8_lzss_custom.c src/decoders/retro/atari8/atari8_lzss_custom.c "$out/match.o" "$out/match-reference.o" -o "$out/native"
"$out/native"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_lzss_custom.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_lzss_custom.c src/decoders/retro/atari8/atari8_lzss_custom.c "$out/match.o" \
    src/decoders/retro/atari8/maktabasauti_lzss_stream.c src/decoders/retro/atari8/atari8_lzss_pull.c \
    src/decoders/retro/atari8/maktabasauti_lzss_pokey.c src/decoders/retro/atari8/maktabasauti_sap.c \
    src/decoders/retro/atari8/atari8_lzss16.c src/decoders/retro/atari8/atari8_sapr.c \
    src/decoders/retro/atari8/atari8_sap_stream.c src/decoders/retro/atari8/atari8_sapb_stream.c \
    src/decoders/retro/atari8/atari8_sapb.c src/decoders/retro/atari8/atari8_machine.c \
    src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/host"
"$out/host"
if [ -n "${LZSS_SAP_ENCODER:-}" ]; then
    "${PYTHON:-python3}" tests/probe_atari8_lzss_custom.py "$LZSS_SAP_ENCODER" "$out/native" --stream-test "$out/host"
fi
printf '%s\n' 'PASS: custom LZSS POKEY native/NASM/SDK regression suite'
