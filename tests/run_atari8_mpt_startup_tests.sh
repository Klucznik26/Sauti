#!/bin/sh
# Cold mode-0 -> sampler handoff, not a full ASAP dispatcher test.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
if [ -n "${MPT_FRAMED_SONG_DIR:-}" ] && [ -z "${MPT_STARTUP_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}" ]; then
    printf '%s\n' 'MPT_STARTUP_REFERENCE_DIR is required for the optional framed song oracle' >&2
    exit 1
fi
out=${ATARI8_MPT_STARTUP_OUT:-build/mpt-startup-regression/${PORTABLE:-0}}
mkdir -p "$out"
flags="-Iinclude -Isrc/maktabasauti -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
objects=""
for name in mpt_order mpt_pattern mpt_modulate mpt_envelope mpt_relocate atari8_cpu_clocks; do
    case "${PORTABLE:-0}:$(uname -m)" in
        0:x86_64) "${NASM:-nasm}" -f elf64 "src/decoders/retro/atari8/sauti_$name.asm" -o "$out/$name.o" ;;
        *) "$CC" $flags -c "src/portable/sauti_${name}_portable.c" -o "$out/$name.o" ;;
    esac
    objects="$objects $out/$name.o"
done
sources=""
for name in mpt mpt_sequence mpt_envelope mpt_instrument mpt_engine mpt_control_clock \
    mpt_resident mpt_instrument_clock mpt_play_pcm mpt_init mpt_pcm mpt_md1 mpt_md1_player \
    mpt_md1_play_pcm mpt_md2_melody mpt_md2_drum mpt_md2_sampler mpt_md2_control \
    mpt_md2_player mpt_md2_play_pcm mpt_md1_exec mpt_md1_run mpt_md1_stack \
    mpt_md1_resident mpt_md1_stream mpt_md2_stream mpt_load mpt_md2_pcm mpt_md2_exec mpt_md2_run mpt_md2_memory mpt_md2_stack mpt_md2_resident core pokey pcm; do
    sources="$sources src/decoders/retro/atari8/atari8_$name.c"
done
sources="$sources src/decoders/retro/atari8/maktabasauti_md1.c src/decoders/retro/atari8/maktabasauti_md2.c"
sources="$sources src/decoders/retro/atari8/atari8_mpt_standard.c src/decoders/retro/atari8/maktabasauti_mpt_samples.c"
for name in mks_alloc mks_pcm mks_reader mks_io mks_core mks_nolegacy mks_registry mks_decoder; do
    sources="$sources src/maktabasauti/$name.c"
done
"$CC" $flags tests/test_atari8_mpt_startup.c $sources $objects -lm -o "$out/startup"
"$out/startup"
"$CC" $flags tests/test_maktabasauti_mpt_samples.c $sources $objects -lm -o "$out/samples"
"$out/samples" "$out"
reference=${MPT_STARTUP_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}
if [ -n "$reference" ]; then
    "$CC" $flags tests/probe_atari8_mpt_startup_reference.c $sources $objects \
        src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_machine.c \
        -lm -o "$out/reference"
    "$out/reference" "$reference/mpt.obx" "$reference/mpt.labels"
    "$CC" $flags tests/probe_atari8_mpt_startup_stack_reference.c $sources $objects \
        src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_machine.c \
        -lm -o "$out/stack-reference"
    "$out/stack-reference" "$reference/mpt.obx" "$reference/mpt.labels"
    "$CC" $flags tests/probe_atari8_mpt_framed_reference.c $sources $objects \
        src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_machine.c \
        -lm -o "$out/framed-reference"
    "$out/framed-reference" "$reference/mpt.obx" "$reference/mpt.labels"
    "$out/framed-reference" "$reference/mpt.obx" "$reference/mpt.labels" --periodic
    "$out/framed-reference" "$reference/mpt.obx" "$reference/mpt.labels" --stop
    "$out/framed-reference" "$reference/mpt.obx" "$reference/mpt.labels" --owned
    "$out/framed-reference" "$reference/mpt.obx" "$reference/mpt.labels" --public-owned
    if [ -n "${MPT_FRAMED_SONG_DIR:-}" ]; then
        "$CC" $flags tests/probe_atari8_mpt_framed_song.c $sources $objects \
            src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_machine.c \
            -lm -o "$out/framed-song"
        "$out/framed-song" "$reference/mpt.obx" "$reference/mpt.labels" md1 \
            "$MPT_FRAMED_SONG_DIR/barymag.md1" d15 "$MPT_FRAMED_SONG_DIR/barymag.d15" "${MPT_FRAMED_SONG_CALLS:-128}"
        "$out/framed-song" "$reference/mpt.obx" "$reference/mpt.labels" md2 \
            "$MPT_FRAMED_SONG_DIR/spirit1.md2" d8 "$MPT_FRAMED_SONG_DIR/spirit1.d8" "${MPT_FRAMED_SONG_CALLS:-128}"
        "$out/framed-song" "$reference/mpt.obx" "$reference/mpt.labels" md1 \
            "$MPT_FRAMED_SONG_DIR/barymag.md1" d15 "$MPT_FRAMED_SONG_DIR/barymag.d15" "${MPT_FRAMED_SONG_CALLS:-128}" --public
        "$out/framed-song" "$reference/mpt.obx" "$reference/mpt.labels" md2 \
            "$MPT_FRAMED_SONG_DIR/spirit1.md2" d8 "$MPT_FRAMED_SONG_DIR/spirit1.d8" "${MPT_FRAMED_SONG_CALLS:-128}" --public
    fi

fi
