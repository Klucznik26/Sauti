#!/bin/sh
# Music ProTracker layout/control/envelope/frequency components, not PCM conformance.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
"${PYTHON:-python3}" tests/test_recover_atari8_mpt_bank.py
"${PYTHON:-python3}" tests/test_atari8_mpt_subsong_probe.py
"${PYTHON:-python3}" tests/test_atari8_mpt_duration_evidence.py
"${PYTHON:-python3}" tests/test_atari8_mpt_dispatch_admissions.py
"${PYTHON:-python3}" tests/test_atari8_mpt_stop_evidence.py
sh tests/run_atari8_mpt_load_tests.sh
sh tests/run_atari8_mpt_startup_tests.sh
sh tests/run_atari8_mpt_md1_exec_tests.sh
sh tests/run_atari8_mpt_md2_exec_tests.sh
sh tests/run_atari8_mpt_md2_run_tests.sh

out=${ATARI8_MPT_OUT:-build/mpt-regression}
mkdir -p "$out"
case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64)
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_mpt_modulate.asm -o "$out/modulate.o"
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_mpt_envelope.asm -o "$out/envelope-kernel.o"
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_mpt_pattern.asm -o "$out/pattern-kernel.o"
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_mpt_order.asm -o "$out/order-kernel.o"
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_atari8_cpu_clocks.asm -o "$out/bus-clock.o"
        printf '%s\n' 'MPT kernels: NASM x86-64'
        ;;
    *)
        "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
            -c src/portable/sauti_mpt_modulate_portable.c -o "$out/modulate.o"
        "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
            -c src/portable/sauti_mpt_envelope_portable.c -o "$out/envelope-kernel.o"
        "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
            -c src/portable/sauti_mpt_pattern_portable.c -o "$out/pattern-kernel.o"
        "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
            -c src/portable/sauti_mpt_order_portable.c -o "$out/order-kernel.o"
        "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
            -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
            -c src/portable/sauti_atari8_cpu_clocks_portable.c -o "$out/bus-clock.o"
        printf '%s\n' 'MPT kernels: portable C'
        ;;
esac
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Dsauti_atari8_cpu_clocks=sauti_atari8_cpu_clocks_reference \
    -c src/portable/sauti_atari8_cpu_clocks_portable.c -o "$out/bus-clock-reference.o"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_cpu_clock.c "$out/bus-clock.o" "$out/bus-clock-reference.o" -o "$out/bus-clock"
"$out/bus-clock"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Dsauti_mpt_modulate=sauti_mpt_modulate_reference \
    -Dsauti_mpt_random_jump=sauti_mpt_random_jump_reference \
    -Dsauti_mpt_action=sauti_mpt_action_reference \
    -Dsauti_mpt_note=sauti_mpt_note_reference \
    -Dsauti_mpt_transpose=sauti_mpt_transpose_reference \
    -Dsauti_mpt_filter=sauti_mpt_filter_reference \
    -c src/portable/sauti_mpt_modulate_portable.c -o "$out/modulate-reference.o"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_kernels.c "$out/modulate.o" "$out/modulate-reference.o" -o "$out/kernels"
"$out/kernels"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_random_clock.c src/decoders/retro/atari8/atari8_pokey.c \
    "$out/modulate.o" "$out/modulate-reference.o" -o "$out/random-clock"
"$out/random-clock"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Dsauti_mpt_envelope_step=sauti_mpt_envelope_reference \
    -c src/portable/sauti_mpt_envelope_portable.c -o "$out/envelope-reference.o"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_envelope_kernel.c "$out/envelope-kernel.o" \
    "$out/envelope-reference.o" -o "$out/envelope-kernel"
"$out/envelope-kernel"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Dsauti_mpt_pattern=sauti_mpt_pattern_reference \
    -c src/portable/sauti_mpt_pattern_portable.c -o "$out/pattern-reference.o"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_pattern_kernel.c "$out/pattern-kernel.o" \
    "$out/pattern-reference.o" -o "$out/pattern-kernel"
"$out/pattern-kernel"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Dsauti_mpt_order=sauti_mpt_order_reference \
    -c src/portable/sauti_mpt_order_portable.c -o "$out/order-reference.o"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_order_kernel.c "$out/order-kernel.o" \
    "$out/order-reference.o" -o "$out/order-kernel"
"$out/order-kernel"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt.c src/decoders/retro/atari8/atari8_mpt.c -o "$out/layout"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_instrument_memory.c src/decoders/retro/atari8/atari8_mpt.c -o "$out/instrument-memory"
"$out/instrument-memory"
"$out/layout"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c "$out/pattern-kernel.o" "$out/order-kernel.o" -o "$out/sequence"
"$out/sequence"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_control_cycle.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c "$out/pattern-kernel.o" "$out/order-kernel.o" -o "$out/control-cycle"
"$out/control-cycle"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_envelope.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c "$out/envelope-kernel.o" -o "$out/envelope"
"$out/envelope"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c "$out/modulate.o" "$out/envelope-kernel.o" -o "$out/instrument"
"$out/instrument"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_engine.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_engine_pcm.c src/decoders/retro/atari8/atari8_mpt_pcm.c \
    src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    src/decoders/retro/atari8/atari8_mpt_engine.c "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" -o "$out/engine"
"$out/engine"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_play_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt_engine.c \
    src/decoders/retro/atari8/atari8_mpt_play_pcm.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
    src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" -lm -o "$out/play-pcm"
"$out/play-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_player.c src/decoders/retro/atari8/atari8_mpt_player.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt_engine.c \
    src/decoders/retro/atari8/atari8_mpt_play_pcm.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
    src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" -lm -o "$out/player"
"$out/player"
"$CC" -Iinclude -Isrc/maktabasauti -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    tests/test_maktabasauti_mpt.c src/decoders/retro/atari8/maktabasauti_mpt.c src/decoders/retro/atari8/atari8_mpt_standard.c src/decoders/retro/atari8/atari8_mpt_player.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt_engine.c \
    src/decoders/retro/atari8/atari8_mpt_play_pcm.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
    src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" -lm -o "$out/host"
"$out/host"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c -o "$out/md1"
"$out/md1"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_player.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_player.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" \
    "$out/envelope-kernel.o" -o "$out/md1-player"
"$out/md1-player"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_clock.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_clock.c "$out/bus-clock.o" -o "$out/md1-clock"
"$out/md1-clock"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_clock.c \
    src/decoders/retro/atari8/atari8_mpt_md1_pcm.c \
    src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c -lm "$out/bus-clock.o" -o "$out/md1-pcm"
"$out/md1-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_resume.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_clock.c "$out/bus-clock.o" -o "$out/md1-resume"
"$out/md1-resume"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_half.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_clock.c "$out/bus-clock.o" -o "$out/md1-half"
"$out/md1-half"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_refresh_resume.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_clock.c "$out/bus-clock.o" -o "$out/md1-refresh-resume"
"$out/md1-refresh-resume"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_byte.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c \
    src/decoders/retro/atari8/atari8_mpt_md1_clock.c "$out/bus-clock.o" -o "$out/md1-byte"
"$out/md1-byte"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_melody.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c -o "$out/md2-melody"
"$out/md2-melody"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_drum.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c -o "$out/md2-drum"
"$out/md2-drum"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_sampler.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" -o "$out/md2-sampler"
"$out/md2-sampler"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_control.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_md2_control.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" -o "$out/md2-control"
"$out/md2-control"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_player.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_md2_control.c \
    src/decoders/retro/atari8/atari8_mpt_md2_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" \
    "$out/envelope-kernel.o" -o "$out/md2-player"
"$out/md2-player"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_pcm.c src/decoders/retro/atari8/atari8_mpt_md2_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_md2_control.c \
    src/decoders/retro/atari8/atari8_mpt_md2_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_init.c \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" \
    "$out/envelope-kernel.o" -lm -o "$out/md2-pcm"
"$out/md2-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_play_pcm.c src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.c src/decoders/retro/atari8/atari8_mpt_control_clock.c src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_md2_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_md2_control.c \
    src/decoders/retro/atari8/atari8_mpt_md2_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_init.c \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" \
    "$out/envelope-kernel.o" -lm -o "$out/md2-play-pcm"
"$out/md2-play-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_play_pcm.c src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.c \
    src/decoders/retro/atari8/atari8_mpt_control_clock.c src/decoders/retro/atari8/atari8_mpt_instrument_clock.c \
    src/decoders/retro/atari8/atari8_mpt.c src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c src/decoders/retro/atari8/atari8_mpt_md1_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" "$out/bus-clock.o" -lm -o "$out/md1-play-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_stream_pcm.c src/decoders/retro/atari8/atari8_mpt_md1_stream_pcm.c src/decoders/retro/atari8/atari8_mpt_init.c src/decoders/retro/atari8/atari8_mpt_md1_clock.c src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.c \
    src/decoders/retro/atari8/atari8_mpt_control_clock.c src/decoders/retro/atari8/atari8_mpt_instrument_clock.c \
    src/decoders/retro/atari8/atari8_mpt.c src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c src/decoders/retro/atari8/atari8_mpt_md1_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" "$out/bus-clock.o" -lm -o "$out/md1-stream-pcm"
"$out/md1-stream-pcm"
"$out/md1-play-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_split_pcm.c src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.c src/decoders/retro/atari8/atari8_mpt_control_clock.c src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_md2_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_md2_control.c \
    src/decoders/retro/atari8/atari8_mpt_md2_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c \
    src/decoders/retro/atari8/atari8_mpt_init.c \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" \
    "$out/envelope-kernel.o" -lm -o "$out/md2-split-pcm"
"$out/md2-split-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_pcm.c \
    src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
    src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
    src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/timed-pcm"
"$out/timed-pcm"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_init.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/init"
"$out/init"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_sampler_init.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
    src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/sampler-init"
"$out/sampler-init"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_control_clock.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" -o "$out/control-clock"
"$out/control-clock"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md2_control_clock.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" -o "$out/md2-control-clock"
"$out/md2-control-clock"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_md1_control_clock.c src/decoders/retro/atari8/atari8_mpt_md1_clock.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_sequence.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
    src/decoders/retro/atari8/atari8_mpt_md1.c src/decoders/retro/atari8/atari8_mpt_md1_player.c \
    src/decoders/retro/atari8/atari8_mpt_instrument.c src/decoders/retro/atari8/atari8_mpt_envelope.c \
    "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" "$out/bus-clock.o" -o "$out/md1-control-clock"
"$out/md1-control-clock"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt.c \
    src/decoders/retro/atari8/atari8_mpt_envelope.c src/decoders/retro/atari8/atari8_mpt_instrument.c \
    src/decoders/retro/atari8/atari8_mpt_instrument_clock.c \
    "$out/modulate.o" "$out/envelope-kernel.o" -o "$out/instrument-clock"
"$out/instrument-clock"
init_ref=${MPT_INIT_REFERENCE_DIR:-${MPT_SEQUENCE_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}}
if [ -n "$init_ref" ]; then
    "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_init_reference.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
        src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_machine.c \
        src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/init-reference"
    "$out/init-reference" "$init_ref/mpt.obx" "$init_ref/mpt.labels"
    "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_sampler_init_reference.c src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" \
        src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_machine.c \
        src/decoders/retro/atari8/atari8_cpu.c src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/sampler-init-reference"
    "$out/sampler-init-reference" "$init_ref/mpt.obx" "$init_ref/mpt.labels"
    "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_md2_pcm_reference.c src/decoders/retro/atari8/atari8_mpt_md2_pcm.c src/decoders/retro/atari8/atari8_mpt.c \
        src/decoders/retro/atari8/atari8_mpt_sequence.c \
        src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
        src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
        src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
        src/decoders/retro/atari8/atari8_mpt_md2_control.c \
        src/decoders/retro/atari8/atari8_mpt_md2_player.c \
        src/decoders/retro/atari8/atari8_mpt_instrument.c \
        src/decoders/retro/atari8/atari8_mpt_envelope.c \
        src/decoders/retro/atari8/atari8_machine.c src/decoders/retro/atari8/atari8_cpu.c \
        src/decoders/retro/atari8/atari8_mpt_init.c \
        src/decoders/retro/atari8/atari8_mpt_pcm.c src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
        "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" \
        "$out/envelope-kernel.o" -lm -o "$out/md2-init-pcm-reference"
    "$out/md2-init-pcm-reference" "$init_ref/mpt.obx" "$init_ref/mpt.labels"
fi
sequence_ref=${MPT_SEQUENCE_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}
if [ -n "$sequence_ref" ]; then
    "$CC" -Iinclude -Isrc/maktabasauti -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_sequence_reference.c \
        src/decoders/retro/atari8/maktabasauti_mpt.c src/decoders/retro/atari8/atari8_mpt_standard.c \
        src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
        src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
        src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
        src/decoders/retro/atari8/atari8_mpt_player.c \
        src/decoders/retro/atari8/atari8_mpt.c \
        src/decoders/retro/atari8/atari8_mpt_sequence.c \
        src/decoders/retro/atari8/atari8_mpt_envelope.c \
        src/decoders/retro/atari8/atari8_mpt_instrument.c \
        src/decoders/retro/atari8/atari8_mpt_init.c "$out/bus-clock.o" src/decoders/retro/atari8/atari8_mpt_control_clock.c \
        src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_play_pcm.c \
        src/decoders/retro/atari8/atari8_mpt_engine_pcm.c src/decoders/retro/atari8/atari8_mpt_pcm.c \
        src/decoders/retro/atari8/atari8_mpt_engine.c "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" \
        src/decoders/retro/atari8/atari8_cpu.c \
        src/decoders/retro/atari8/atari8_machine.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/reference"
    "${PYTHON:-python3}" tests/probe_atari8_mpt_sequence_reference.py \
        "$out/reference" "$sequence_ref/mpt.obx" "$sequence_ref/mpt.labels"
    "${PYTHON:-python3}" tests/probe_atari8_mpt_mode0_reference.py \
        "$out/reference" "$sequence_ref/mpt.obx" "$sequence_ref/mpt.labels"
    "${PYTHON:-python3}" tests/probe_atari8_mpt_player_reference.py \
        "$out/reference" "$sequence_ref/mpt.obx" "$sequence_ref/mpt.labels"
    "${PYTHON:-python3}" tests/probe_atari8_mpt_instrument_memory_reference.py \
        "$out/reference" "$sequence_ref/mpt.obx" "$sequence_ref/mpt.labels"
fi
md1_ref=${MPT_MD1_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}
if [ -n "$md1_ref" ]; then
    "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_md1_reference.c src/decoders/retro/atari8/atari8_mpt_md1_stream_pcm.c src/decoders/retro/atari8/atari8_mpt_init.c src/decoders/retro/atari8/atari8_mpt_md1_play_pcm.c src/decoders/retro/atari8/atari8_mpt_pcm.c "$out/bus-clock.o" src/decoders/retro/atari8/atari8_mpt_instrument_clock.c src/decoders/retro/atari8/atari8_mpt_control_clock.c \
        src/decoders/retro/atari8/atari8_mpt.c \
        src/decoders/retro/atari8/atari8_mpt_md1.c \
        src/decoders/retro/atari8/atari8_mpt_md1_clock.c \
        src/decoders/retro/atari8/atari8_mpt_md1_pcm.c \
        src/decoders/retro/atari8/atari8_mpt_md1_player.c \
        src/decoders/retro/atari8/atari8_mpt_sequence.c \
        src/decoders/retro/atari8/atari8_mpt_instrument.c \
        src/decoders/retro/atari8/atari8_mpt_envelope.c \
        "$out/order-kernel.o" "$out/pattern-kernel.o" "$out/modulate.o" "$out/envelope-kernel.o" \
        src/decoders/retro/atari8/atari8_cpu.c \
        src/decoders/retro/atari8/atari8_machine.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/md1-reference"
    "$out/md1-reference" "$md1_ref/mpt.obx" "$md1_ref/mpt.labels"
fi
md2_ref=${MPT_MD2_REFERENCE_DIR:-${MPT_REFERENCE_DIR:-}}
if [ -n "$md2_ref" ]; then
    "$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
        -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
        tests/probe_atari8_mpt_md2_melody_reference.c src/decoders/retro/atari8/atari8_mpt_md2_pcm.c src/decoders/retro/atari8/atari8_mpt_md2_play_pcm.c src/decoders/retro/atari8/atari8_mpt_init.c src/decoders/retro/atari8/atari8_mpt_control_clock.c src/decoders/retro/atari8/atari8_mpt_instrument_clock.c \
        src/decoders/retro/atari8/atari8_mpt_pcm.c \
        src/decoders/retro/atari8/atari8_mpt_sequence.c \
        src/decoders/retro/atari8/atari8_mpt_md2_control.c \
        src/decoders/retro/atari8/atari8_mpt_md2_player.c \
        src/decoders/retro/atari8/atari8_mpt_instrument.c \
        src/decoders/retro/atari8/atari8_mpt_envelope.c \
        "$out/modulate.o" "$out/envelope-kernel.o" \
        "$out/order-kernel.o" "$out/pattern-kernel.o" \
        src/decoders/retro/atari8/atari8_mpt_md2_sampler.c "$out/bus-clock.o" \
        src/decoders/retro/atari8/atari8_mpt_md2_drum.c \
        src/decoders/retro/atari8/atari8_mpt.c \
        src/decoders/retro/atari8/atari8_mpt_md2_melody.c \
        src/decoders/retro/atari8/atari8_cpu.c \
        src/decoders/retro/atari8/atari8_machine.c \
        src/decoders/retro/atari8/atari8_core.c \
        src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/md2-melody-reference"
    if [ "${MPT_MD2_HALF_PLAY_ONLY:-0}" = 1 ]; then
        "$out/md2-melody-reference" "$md2_ref/mpt.obx" "$md2_ref/mpt.labels" --half-play-only
    elif [ "${MPT_MD2_PAIR_TIMING_ONLY:-0}" = 1 ]; then
        "$out/md2-melody-reference" "$md2_ref/mpt.obx" "$md2_ref/mpt.labels" --pair-timing-only
    elif [ "${MPT_MD2_DRUM_ONLY:-0}" = 1 ]; then
        "$out/md2-melody-reference" "$md2_ref/mpt.obx" "$md2_ref/mpt.labels" --drum-only
    else
    "$out/md2-melody-reference" "$md2_ref/mpt.obx" "$md2_ref/mpt.labels"
    fi
fi
printf '%s\n' 'PASS: native MPT/MPD song player, MD1 audition and MD2 timed PCM (public family decoder pending)'
