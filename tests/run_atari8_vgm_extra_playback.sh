#!/bin/sh
# Full external libvgm execution, not just extracted metadata functions.
set -eu
cd "$(dirname "$0")/.."
: "${VGM_LIBVGM_RENDERER:?Set to separately obtained pinned vgm2wav}"
out=${ATARI8_VGM_EXTRA_PLAYBACK_OUT:-build/vgm-extra-playback}
mkdir "$out"
mkdir "$out/tmp"
TMPDIR=$(cd "$out/tmp" && pwd)
export TMPDIR
CC=${CC:-cc}
flags='-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie -DSAUTI_POKEY_DAC_EXTERNAL'
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64)
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_vgz_match.asm -o "$out/match.o"
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_pokey_dac.asm -o "$out/dac.o"
        ;;
    *)
        "$CC" $flags -c src/portable/sauti_vgz_match_portable.c -o "$out/match.o"
        "$CC" $flags -c src/portable/sauti_pokey_dac_portable.c -o "$out/dac.o"
        ;;
esac
common='src/decoders/retro/atari8/atari8_vgm.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c'
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_maktabasauti_vgm_pcm.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_vgm_pokey.c src/decoders/retro/atari8/atari8_vgz.c \
    $common "$out/match.o" "$out/dac.o" -lm -o "$out/probe"
"$CC" $flags tests/probe_atari8_vgm_metadata.c $common "$out/dac.o" -lm -o "$out/metadata"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
"${PYTHON:-python3}" tests/test_atari8_vgm_extra_playback.py
"${PYTHON:-python3}" tests/probe_atari8_vgm_extra_playback.py \
    --probe "$out/probe" --metadata "$out/metadata" \
    --reference "$VGM_LIBVGM_RENDERER" --out "$out/results"
