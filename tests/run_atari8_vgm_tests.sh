#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=build/vgm-regression
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
common="src/decoders/retro/atari8/atari8_vgm.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c"
"$CC" $flags tests/test_atari8_vgm.c $common -lm -o "$out/native"
"$out/native"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_vgm_pokey.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_vgm_pokey.c $common -lm -o "$out/host"
"$out/host"
printf '%s\n' 'PASS: self-contained VGM POKEY regression suite'
