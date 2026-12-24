#!/bin/sh
# Chaos Music Composer engine, kernels and codec; self-contained, no external music.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_CMC_OUT:-build/cmc-regression}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
native=src/decoders/retro/atari8
"$CC" $flags -c src/portable/sauti_cmc_portable.c -o "$out/portable.o"
"$CC" $flags -Dsauti_cmc_note=reference_note -Dsauti_cmc_row=reference_row -Dsauti_cmc_voice=reference_voice \
    -Dsauti_cmc_chip=reference_chip -Dsauti_cmc_level=reference_level -c src/portable/sauti_cmc_portable.c -o "$out/reference.o"
kernels="$out/portable.o"
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64)
        "${NASM:-nasm}" -f elf64 "$native/sauti_cmc.asm" -o "$out/kernels.o"
        kernels="$kernels $out/kernels.o" ;;
esac
# A seek past ten minutes is too slow under the sanitizers.
"$CC" -std=c99 -O2 -Iinclude tests/test_maktabasauti_cmc.c "$native/maktabasauti_cmc.c" "$native/atari8_cmc.c" "$native/atari8_cmc_pitch.c" \
    "$native/atari8_core.c" "$native/atari8_pokey.c" "$native/atari8_pcm.c" src/portable/sauti_cmc_portable.c -lm -o "$out/codec-long"
"$out/codec-long" long > "$out/codec-long.log" 2>&1 &
long=$!
for object in $kernels; do
    printf 'CMC kernels: %s\n' "${object##*/}"
    "$CC" $flags tests/test_atari8_cmc_kernels.c "$native/atari8_cmc.c" "$object" "$out/reference.o" -o "$out/kernels"
    "$CC" $flags tests/test_atari8_cmc.c "$native/atari8_cmc.c" "$object" -o "$out/engine"
    "$CC" $flags -Iinclude tests/test_maktabasauti_cmc.c "$native/maktabasauti_cmc.c" "$native/atari8_cmc.c" "$native/atari8_cmc_pitch.c" \
        "$native/atari8_core.c" "$native/atari8_pokey.c" "$native/atari8_pcm.c" "$object" -o "$out/codec"
    "$out/kernels"
    "$out/engine"
    "$out/codec"
done
wait "$long" || { cat "$out/codec-long.log"; exit 1; }
echo "PASS: CMC codec, seek past ten minutes"
