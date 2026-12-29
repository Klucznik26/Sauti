#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=${1:-build/cmc-whole}
mkdir -p "$out"
native=src/decoders/retro/atari8
kernel=src/portable/sauti_cmc_portable.c
if [ "${PORTABLE:-0}:$(uname -m)" = 0:x86_64 ]; then
    kernel="$out/cmc.o"
    "${NASM:-nasm}" -f elf64 "$native/sauti_cmc.asm" -o "$kernel"
fi
"${CC:-cc}" -std=c99 -O3 -Wall -Wextra -Werror -Iinclude -I"$native" -Isrc/maktabasauti \
    tests/probe_atari8_cmc_whole.c "$native/maktabasauti_cmc.c" "$native/atari8_cmc.c" \
    "$native/atari8_cmc_pitch.c" "$native/atari8_core.c" "$native/atari8_pokey.c" \
    "$native/atari8_pcm.c" "$kernel" src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c \
    src/maktabasauti/mks_reader.c src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c \
    src/maktabasauti/mks_nolegacy.c src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    -lm -o "$out/probe"
