#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
if { [ -n "${MPT_MD2_RUN_MODULE:-}" ] || [ -n "${MPT_MD2_RUN_BANK:-}" ]; } && [ -z "${MPT_REFERENCE_DIR:-}" ]; then
    printf '%s\n' 'MPT_REFERENCE_DIR is required for the optional MD2 song oracle' >&2
    exit 1
fi
out=${ATARI8_MPT_MD2_RUN_OUT:-build/md2-run-regression-${PORTABLE:-0}}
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
common="src/decoders/retro/atari8/atari8_mpt_md2_run.c
src/decoders/retro/atari8/atari8_mpt_md2_stream.c
src/decoders/retro/atari8/atari8_mpt_load.c
src/decoders/retro/atari8/atari8_mpt_md2_resident.c
src/decoders/retro/atari8/atari8_mpt_md2_stack.c
src/decoders/retro/atari8/atari8_mpt_md2_memory.c
src/decoders/retro/atari8/atari8_mpt_md2_exec.c
src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.c
src/decoders/retro/atari8/atari8_mpt_md2_pcm.c
src/decoders/retro/atari8/atari8_mpt_md2_player.c
src/decoders/retro/atari8/atari8_mpt_md2_control.c
src/decoders/retro/atari8/atari8_mpt_md2_sampler.c
src/decoders/retro/atari8/atari8_mpt_md2_melody.c
src/decoders/retro/atari8/atari8_mpt_md2_drum.c
src/decoders/retro/atari8/atari8_mpt_control_clock.c
src/decoders/retro/atari8/atari8_mpt_instrument_clock.c
src/decoders/retro/atari8/atari8_mpt_sequence.c
src/decoders/retro/atari8/atari8_mpt_instrument.c
src/decoders/retro/atari8/atari8_mpt_envelope.c
src/decoders/retro/atari8/atari8_mpt_init.c
src/decoders/retro/atari8/atari8_mpt.c
src/decoders/retro/atari8/atari8_mpt_pcm.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c"
"$CC" $flags tests/test_atari8_mpt_md2_run.c $common $objects -lm -o "$out/unit"
"$out/unit"
"$CC" $flags tests/test_atari8_mpt_md2_stream.c $common $objects -lm -o "$out/stream"
"$out/stream"
if [ -n "${MPT_REFERENCE_DIR:-}" ]; then
    "$CC" $flags tests/probe_atari8_mpt_md2_run_reference.c $common \
        src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
        $objects -lm -o "$out/reference"
    "$out/reference" "$MPT_REFERENCE_DIR/mpt.obx" "$MPT_REFERENCE_DIR/mpt.labels"
    "$out/reference" "$MPT_REFERENCE_DIR/mpt.obx" "$MPT_REFERENCE_DIR/mpt.labels" --stream
    if [ -n "${MPT_MD2_RUN_MODULE:-}" ] || [ -n "${MPT_MD2_RUN_BANK:-}" ]; then
        : "${MPT_MD2_RUN_MODULE:?provide the MD2 module}" "${MPT_MD2_RUN_BANK:?provide its D8 bank}"
        song_mode=--song
        if [ "${MPT_MD2_RUN_STREAM:-0}" = 1 ]; then song_mode=--song-stream; fi
        "$out/reference" "$MPT_REFERENCE_DIR/mpt.obx" "$MPT_REFERENCE_DIR/mpt.labels" "$song_mode" \
            "$MPT_MD2_RUN_MODULE" "$MPT_MD2_RUN_BANK" "${MPT_MD2_RUN_MAX_CALLS:-10000}"
    fi
fi
printf '%s\n' 'PASS: focused automatic MD2 grid/PCM suite'
