#!/bin/sh
# Optional external model. Supply the directory containing c012294.c and .h.
set -eu
cd "$(dirname "$0")/.."
ref=${1:?missing C012294 directory}
out=${2:-build/lzss-reference}
mkdir -p "$out"
cc=${CC:-cc}
atari=src/decoders/retro/atari8
mks=src/maktabasauti
build() {
    "$cc" -std=c11 -O3 -Wall -Wextra -Werror "$@" \
        tests/atari8_lzss_init64.c -Wl,--wrap=atari8_core_reset \
        "$atari/atari8_core.c" "$atari/atari8_pokey.c" "$atari/atari8_sapr.c" "$atari/atari8_pcm.c" -lm
}
set --
match=src/portable/sauti_lzss_custom_match_portable.c
if [ "${LZSS_REFERENCE_NASM:-0}" = 1 ]; then
    match="$out/match.o"
    "${NASM:-nasm}" -f elf64 "$atari/sauti_lzss_custom_match.asm" -o "$match"
    "${NASM:-nasm}" -f elf64 "$atari/sauti_pokey_dac.asm" -o "$out/dac.o"
    set -- -DSAUTI_POKEY_DAC_EXTERNAL "$out/dac.o"
fi
build -I"$ref" tests/probe_atari8_lzss_reference.c "$ref/c012294.c" "$@" -o "$out/reference"
set -- "$@" "$match"
for name in alloc pcm reader io core nolegacy registry decoder; do
    set -- "$@" "$mks/mks_$name.c"
done
for name in maktabasauti_lzss_custom maktabasauti_lzss_stream maktabasauti_lzss_pokey maktabasauti_sap \
            atari8_lzss_custom atari8_lzss_pull atari8_lzss16 atari8_sap_stream atari8_sapb_stream \
            atari8_sapb atari8_machine atari8_cpu; do
    set -- "$@" "$atari/$name.c"
done
"$cc" -std=c11 -O3 -Wall -Wextra -Werror -Iinclude -I"$mks" tests/test_maktabasauti_lzss_custom.c "$@" \
    "$atari/atari8_core.c" "$atari/atari8_pokey.c" "$atari/atari8_sapr.c" "$atari/atari8_pcm.c" -lm -o "$out/default"
build -Iinclude -I"$mks" tests/test_maktabasauti_lzss_custom.c "$@" -o "$out/host"
build -Iinclude -I"$mks" -I"$ref" tests/probe_atari8_lzss_vu_pcm.c "$@" "$ref/c012294.c" -o "$out/vu"
