#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
"${PYTHON:-python3}" tests/test_atari8_vgm_extra_playback.py
out=${ATARI8_VGM_OUT:-build/vgm-regression}
mkdir -p "$out"
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64) "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_vgz_match.asm -o "$out/vgz-match.o" ;;
    *) "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie -c src/portable/sauti_vgz_match_portable.c -o "$out/vgz-match.o" ;;
esac
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
common="src/decoders/retro/atari8/atari8_vgm.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c"
"$CC" $flags tests/test_atari8_vgm.c $common -lm -o "$out/native"
"$out/native"
"$CC" $flags tests/test_atari8_vgm_data_blocks.c $common -lm -o "$out/data-blocks"
"$out/data-blocks"
"$CC" $flags tests/test_atari8_vgm_header.c $common -lm -o "$out/header"
"$out/header"
"$CC" $flags tests/test_atari8_vgm_extra.c $common -lm -o "$out/extra"
"$out/extra"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_vgm_pokey.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_vgm_pokey.c src/decoders/retro/atari8/atari8_vgz.c "$out/vgz-match.o" $common -lm -o "$out/host"
"$CC" $flags tests/test_atari8_vgz.c src/decoders/retro/atari8/atari8_vgz.c "$out/vgz-match.o" -o "$out/vgz"
"${PYTHON:-python3}" tests/test_atari8_vgz.py "$out/vgz" "$out/host"
"${PYTHON:-python3}" tests/test_atari8_vgm_nop_vgz.py "$out/host"
"${PYTHON:-python3}" tests/test_atari8_vgm_compact_header.py "$out/host"
"$out/host"
if [ -n "${VGM_LIBVGM_SOURCE_FILE:-}" ]; then
    ATARI8_VGM_EXTRA_REF_OUT="$out/reference" sh tests/run_atari8_vgm_extra_reference.sh
fi
if [ -n "${VGM_LIBVGM_RENDERER:-}" ]; then
    pcm_parent=$(mktemp -d "$out/pcm-reference.XXXXXX")
    ATARI8_VGM_PCM_OUT="$pcm_parent/accepted" sh tests/run_atari8_vgm_pcm_reference.sh
fi
printf '%s\n' 'PASS: self-contained VGM POKEY regression suite'
