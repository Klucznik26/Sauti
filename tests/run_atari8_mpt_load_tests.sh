#!/bin/sh
# Private canonical MPT-family images, standard placement and pointer kernel.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_MPT_LOAD_OUT:-build/mpt-load-regression-${PORTABLE:-0}}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64) "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_mpt_relocate.asm -o "$out/kernel.o" ;;
    *) "$CC" $flags -c src/portable/sauti_mpt_relocate_portable.c -o "$out/kernel.o" ;;
esac
"$CC" $flags -Dsauti_mpt_relocate_words=sauti_mpt_relocate_words_reference \
    -c src/portable/sauti_mpt_relocate_portable.c -o "$out/reference.o"
"$CC" $flags tests/test_atari8_mpt_load.c src/decoders/retro/atari8/atari8_mpt_load.c \
    src/decoders/retro/atari8/atari8_mpt.c "$out/kernel.o" "$out/reference.o" -o "$out/unit"
"$out/unit"
if [ -n "${MPT_ASAP_REFERENCE_DIR:-}" ]; then
    # The external generated source uses POSIX strdup. Its private serializer
    # is test-only; strict project compilation above stays independent of it.
    "$CC" -std=c99 -D_POSIX_C_SOURCE=200809L -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        "-DASAP_REFERENCE_C=\"$MPT_ASAP_REFERENCE_DIR/asap.c\"" -I"$MPT_ASAP_REFERENCE_DIR" \
        tests/probe_atari8_mpt_load_reference.c src/decoders/retro/atari8/atari8_mpt_load.c \
        src/decoders/retro/atari8/atari8_mpt.c "$out/kernel.o" -lm -o "$out/asap-reference"
    "$out/asap-reference"
fi
printf '%s\n' 'PASS: MPT-family canonical image and placement regression suite'
