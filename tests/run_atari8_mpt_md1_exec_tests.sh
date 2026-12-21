#!/bin/sh
# Focused full-instruction MD1 sampler and automatic host-callback PCM gate.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_MPT_MD1_EXEC_OUT:-build/md1-exec-regression-${PORTABLE:-0}}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
objects=""
for kernel in atari8_cpu_clocks mpt_order mpt_pattern mpt_modulate mpt_envelope mpt_relocate; do
    case "${PORTABLE:-0}:$(uname -m)" in
        0:x86_64) "${NASM:-nasm}" -f elf64 "src/decoders/retro/atari8/sauti_$kernel.asm" -o "$out/$kernel.o" ;;
        *) "$CC" $flags -c "src/portable/sauti_${kernel}_portable.c" -o "$out/$kernel.o" ;;
    esac
    objects="$objects $out/$kernel.o"
done
common="src/decoders/retro/atari8/atari8_mpt_engine.c
src/decoders/retro/atari8/atari8_mpt_play_pcm.c
src/decoders/retro/atari8/atari8_mpt_resident.c
src/decoders/retro/atari8/atari8_mpt_md1_resident.c
src/decoders/retro/atari8/atari8_mpt_md1_stack.c
src/decoders/retro/atari8/atari8_mpt_md1_stream.c
src/decoders/retro/atari8/atari8_mpt_load.c
src/decoders/retro/atari8/atari8_mpt_md1_exec.c
src/decoders/retro/atari8/atari8_mpt_md1_run.c
src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.c
src/decoders/retro/atari8/atari8_mpt_md1_player.c
src/decoders/retro/atari8/atari8_mpt_control_clock.c
src/decoders/retro/atari8/atari8_mpt_instrument_clock.c
src/decoders/retro/atari8/atari8_mpt_sequence.c
src/decoders/retro/atari8/atari8_mpt_instrument.c
src/decoders/retro/atari8/atari8_mpt_envelope.c
src/decoders/retro/atari8/atari8_mpt_md1.c
src/decoders/retro/atari8/atari8_mpt_init.c
src/decoders/retro/atari8/atari8_mpt.c
src/decoders/retro/atari8/atari8_mpt_pcm.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c"
# Intentional splitting supplies fixed source/object/flag lists.
"$CC" $flags tests/test_atari8_mpt_md1_exec.c $common src/decoders/retro/atari8/atari8_mpt_md1_clock.c $objects -lm -o "$out/unit"
"$out/unit"
"$CC" $flags tests/test_atari8_mpt_md1_wsync_admission.c $common \
    src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
    $objects -lm -o "$out/wsync-admission"
"$out/wsync-admission"
"$CC" $flags tests/test_atari8_mpt_md1_stack.c $common $objects -lm -o "$out/stack"
"$out/stack"
"$CC" $flags tests/test_atari8_mpt_md1_resident.c $common $objects -lm -o "$out/resident"
"$out/resident"
"$CC" $flags tests/test_atari8_mpt_md1_run.c $common $objects -lm -o "$out/run"
"$out/run"
"$CC" $flags tests/test_atari8_mpt_md1_stream.c $common $objects -lm -o "$out/stream"
"$out/stream"
sdk="src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c
src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c
src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c"
adapter=src/decoders/retro/atari8/maktabasauti_md1.c
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_md1.c $adapter $common $sdk $objects -lm -o "$out/host"
"$out/host"
reference=${MPT_MD1_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}
if [ -n "$reference" ]; then
    "$CC" $flags tests/probe_atari8_mpt_md1_exec_reference.c $common \
        src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
        $objects -lm -o "$out/reference"
    "$out/reference" "$reference/mpt.obx" "$reference/mpt.labels"
    "$out/reference" "$reference/mpt.obx" "$reference/mpt.labels" run
    "$out/reference" "$reference/mpt.obx" "$reference/mpt.labels" run-memory
    "$CC" $flags tests/probe_atari8_mpt_md1_stack_actions.c $common \
        src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
        $objects -lm -o "$out/stack-actions-reference"
    "$out/stack-actions-reference" "$reference/mpt.obx" "$reference/mpt.labels"
    "$CC" $flags -DMD1_PUBLIC_ORACLE -Iinclude -Isrc/maktabasauti \
        tests/probe_atari8_mpt_md1_exec_reference.c $adapter $common $sdk \
        src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
        $objects -lm -o "$out/public-reference"
    "$out/public-reference" "$reference/mpt.obx" "$reference/mpt.labels" run
    "$out/public-reference" "$reference/mpt.obx" "$reference/mpt.labels" run-memory
    if [ -n "${MPT_MD1_EXEC_MODULE:-}${MPT_MD1_EXEC_BANK:-}" ]; then
        : "${MPT_MD1_EXEC_MODULE:?MD1 module required}" "${MPT_MD1_EXEC_BANK:?D8/D15 bank required}"
        "$out/reference" "$reference/mpt.obx" "$reference/mpt.labels" song \
            "$MPT_MD1_EXEC_MODULE" "${MPT_MD1_EXEC_BANK_VARIANT:-${MPT_MD1_EXEC_BANK##*.}}" "$MPT_MD1_EXEC_BANK"
        "$out/public-reference" "$reference/mpt.obx" "$reference/mpt.labels" song \
            "$MPT_MD1_EXEC_MODULE" "${MPT_MD1_EXEC_BANK_VARIANT:-${MPT_MD1_EXEC_BANK##*.}}" "$MPT_MD1_EXEC_BANK"
    fi
fi
printf '%s\n' 'PASS: focused native MD1 instruction/grid/PCM regression suite'
