#!/bin/sh
# External libvgm stays outside the product. A fresh output directory prevents
# replacing previously accepted PCM, executable hashes or diagnostic reports.
set -eu
cd "$(dirname "$0")/.."
out=${ATARI8_VGM_PCM_OUT:-build/vgm-pcm-reference}
mkdir "$out"
mkdir "$out/tmp"
TMPDIR=$(cd "$out/tmp" && pwd)
export TMPDIR
CC=${CC:-cc}
flags='-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie'
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64) "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_vgz_match.asm -o "$out/match.o" ;;
    *) "$CC" $flags -c src/portable/sauti_vgz_match_portable.c -o "$out/match.o" ;;
esac
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_maktabasauti_vgm_pcm.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_vgm_pokey.c src/decoders/retro/atari8/atari8_vgz.c \
    src/decoders/retro/atari8/atari8_vgm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/match.o" -lm -o "$out/probe"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
if [ -n "${VGM_LIBVGM_RENDERER:-}" ]; then
    "${PYTHON:-python3}" tests/probe_atari8_vgm_pcm.py --probe "$out/probe" --out "$out/results" --reference "$VGM_LIBVGM_RENDERER"
else
    "${PYTHON:-python3}" tests/probe_atari8_vgm_pcm.py --probe "$out/probe" --out "$out/results"
fi
