#!/bin/sh
# Music ProTracker layout/control/envelope components, not PCM conformance.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=build/mpt-regression
mkdir -p "$out"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt.c src/decoders/retro/atari8/atari8_mpt.c -o "$out/layout"
"$out/layout"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c -o "$out/sequence"
"$out/sequence"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_envelope.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c -o "$out/envelope"
"$out/envelope"
if [ -n "${MPT_REFERENCE_DIR:-}" ]; then
    "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_sequence_reference.c \
        src/decoders/retro/atari8/atari8_mpt.c \
        src/decoders/retro/atari8/atari8_mpt_sequence.c \
        src/decoders/retro/atari8/atari8_mpt_envelope.c \
        src/decoders/retro/atari8/atari8_cpu.c \
        src/decoders/retro/atari8/atari8_machine.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/reference"
    "${PYTHON:-python3}" tests/probe_atari8_mpt_sequence_reference.py \
        "$out/reference" "$MPT_REFERENCE_DIR/mpt.obx" "$MPT_REFERENCE_DIR/mpt.labels"
fi
printf '%s\n' 'PASS: self-contained MPT layout/control/envelope suite (no PCM player yet)'
