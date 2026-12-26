#!/bin/sh
# Self-contained native RMT regression suite; no external music or emulators.
set -eu
cd "$(dirname "$0")/.."

CC=${CC:-cc}
PYTHON=${PYTHON:-python3}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
export ASAN_OPTIONS
out=${ATARI8_RMT_OUT:-build/rmt-regression}
mkdir -p "$out"

common="src/decoders/retro/atari8/atari8_rmt.c
src/decoders/retro/atari8/atari8_rmt_voice.c
src/decoders/retro/atari8/atari8_rmt_cycle.c
src/decoders/retro/atari8/atari8_rmt_player.c
src/decoders/retro/atari8/atari8_rmt_stream.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"

case "${PORTABLE:-0}:$(uname -m)" in
    0:x86_64)
        asm=src/decoders/retro/atari8/sauti_rmt_row.asm
        "${NASM:-nasm}" -f elf64 -Datari8_rmt_track_next_row=rmt_row_nasm -Datari8_rmt_envelope_next=rmt_envelope_nasm \
            -Datari8_rmt_modulate=rmt_modulate_nasm "$asm" -o "$out/row-compare.o"
        "$CC" $flags tests/test_rmt_row_asm.c src/decoders/retro/atari8/atari8_rmt.c \
            src/decoders/retro/atari8/atari8_rmt_voice.c "$out/row-compare.o" -o "$out/row-compare"
        "$out/row-compare"
        "${NASM:-nasm}" -f elf64 "$asm" -o "$out/row.o"
        common="-DSAUTI_RMT_ROW_EXTERNAL $common $out/row.o"
        ;;
esac

"$PYTHON" tests/test_atari8_rmt_full_duration_probe.py

"$CC" $flags tests/test_rmt_reference_pcm.c src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/reference-pcm"
"$out/reference-pcm"

sh tests/run_atari8_pokey_clock_tests.sh

"$CC" $flags tests/test_atari8_pcm.c src/decoders/retro/atari8/atari8_pcm.c \
    src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/pcm"
"$CC" $flags tests/test_atari8_pokey.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/pokey"
"$out/pokey"
"$out/pcm"
if [ -n "${RMT_POKEY_REFERENCE_DIR:-}" ]; then
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_poly_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/pokey-poly-reference"
    "$out/pokey-poly-reference"
    "$out/pokey-poly-reference" --linked-clock-preservation-test
    "$out/pokey-poly-reference" --linked-clock-preservation-write-test
    "$out/pokey-poly-reference" --linked-clock-pending-test
    "$out/pokey-poly-reference" --linked-clock-pending-stimer-test
    "$out/pokey-poly-reference" --linked-clock-pending-filter-test
    "$out/pokey-poly-reference" --linked-switch-stimer-test
    "$out/pokey-poly-reference" --stimer-pending-mode-test
    "$out/pokey-poly-reference" --repeated-stimer-test
    "$out/pokey-poly-reference" --gated-silent-start-test
    "$out/pokey-poly-reference" --simultaneous-filter-test
    "$out/pokey-poly-reference" --fast-source-filter-test
    "$out/pokey-poly-reference" --fast-first-filter-test
    "$out/pokey-poly-reference" --fast-first-filter-stimer-phase-test
    "$out/pokey-poly-reference" --independent-filter-stimer-test
    "$out/pokey-poly-reference" --independent-filter-stimer-phase-test
    "$out/pokey-poly-reference" --slow-filter-random-test
    "$out/pokey-poly-reference" --fast-simultaneous-filter-test
    "$out/pokey-poly-reference" --fast-filter-random-test
    "$out/pokey-poly-reference" --fast-filter-mode-diagnostic
    "$out/pokey-poly-reference" --fast-filter-mode-frequent-diagnostic
    "$out/pokey-poly-reference" --fast-filter-mode-test
    "$out/pokey-poly-reference" --slow-divider-switch-test
    "$out/pokey-poly-reference" --slow-divider-rapid-test
    "$out/pokey-poly-reference" --slow-divider-single-test
    "$out/pokey-poly-reference" --slow-divider-stimer-test
    "$out/pokey-poly-reference" --slow-divider-init-test
    "$out/pokey-poly-reference" --slow-divider-init-stimer-test
    "$out/pokey-poly-reference" --short-init-phase-test
    "$out/pokey-poly-reference" --repeated-short-init-test
    "$out/pokey-poly-reference" --short-selector-init-test
    "$out/pokey-poly-reference" --linked-slow-divider-diagnostic
    "$out/pokey-poly-reference" --linked-slow-reload-test
    "$out/pokey-poly-reference" --linked-slow-reload-filter-test
    "$out/pokey-poly-reference" --linked-slow-reload-switch-test
    "$out/pokey-poly-reference" --linked-slow-reload-filter-switch-test
    "$out/pokey-poly-reference" --linked-slow-reload-rmt-test
    "$out/pokey-poly-reference" --linked-slow-reload-rmt-switch-test
    "$out/pokey-poly-reference" --linked-slow-filter-diagnostic
    "$out/pokey-poly-reference" --linked-slow-filter-switch-diagnostic
    "$out/pokey-poly-reference" --linked-fast-filter-test
    "$out/pokey-poly-reference" --linked-fast-filter-switch-test
    "$out/pokey-poly-reference" --linked-fast-filter-stimer-test
    "$out/pokey-poly-reference" --linked-fast-filter-frequent-stimer-test
    "$out/pokey-poly-reference" --linked-slow-irq-test
    "$out/pokey-poly-reference" --linked-slow-pending-unjoin-test
    "$out/pokey-poly-reference" --linked-slow-early-unjoin-diagnostic
    "$out/pokey-poly-reference" --linked-slow-early-unjoin-stimer-diagnostic
    "$out/pokey-poly-reference" --linked-slow-early-unjoin-mode-diagnostic
    "$out/pokey-poly-reference" --linked-slow-fast-pending-test
    "$out/pokey-poly-reference" --linked-slow-fast-pending-write-test
    "$out/pokey-poly-reference" --linked-slow-fast-filter-pending-test
    "$out/pokey-poly-reference" --linked-slow-fast-filter-pending-write-test
    "$out/pokey-poly-reference" --rmt-reset-linked-clock-test
    "$out/pokey-poly-reference" --rmt-reset-silent-start-test
    "$out/pokey-poly-reference" --rmt-reset-start-modes-test
    "$out/pokey-poly-reference" --rmt-reset-fast-join-test
    "$out/pokey-poly-reference" --rmt-reset-fast-join-timed-test
    "$out/pokey-poly-reference" --fast-join-phase-test
    "$out/pokey-poly-reference" --fast-join-pending-test
    "$out/pokey-poly-reference" --fast-join-after-edge-test
    "$out/pokey-poly-reference" --fast-join-pending-filter-test
    "$out/pokey-poly-reference" --fast-join-one-pending-test
    "$out/pokey-poly-reference" --fast-join-one-pending-filter-test
    "$out/pokey-poly-reference" --fast-join-no-pending-test
    "$out/pokey-poly-reference" --fast-join-no-pending-filter-test
    "$out/pokey-poly-reference" --fast-join-edge1-test
    "$out/pokey-poly-reference" --fast-join-edge1-filter-test
    "$out/pokey-poly-reference" --fast-join-edge1-prior-write-test
    "$out/pokey-poly-reference" --fast-join-same-clock-return-test
    "$out/pokey-poly-reference" --fast-join-same-clock-return-filter-test
    "$out/pokey-poly-reference" --fast-join-rapid-return-test
    "$out/pokey-poly-reference" --fast-join-rapid-return-write-test
    "$out/pokey-poly-reference" --fast-join-rapid-return-high-test
    "$out/pokey-poly-reference" --fast-join-rapid-return-high-write-test
    "$out/pokey-poly-reference" --fast-join-rapid-split-test
    "$out/pokey-poly-reference" --fast-join-rapid-split-write-test
    "$out/pokey-poly-reference" --fast-join-wrap-long-test
    "$out/pokey-poly-reference" --fast-join-wrap-long-write-test
    "$out/pokey-poly-reference" --fast-join-wrap-high-long-test
    "$out/pokey-poly-reference" --fast-join-wrap-high-long-write-test
    "$out/pokey-poly-reference" --fast-join-wrap-edge5-long-test
    "$out/pokey-poly-reference" --fast-join-wrap-edge5-long-write-test
    "$out/pokey-poly-reference" --fast-join-wrap-filter-long-test
    "$out/pokey-poly-reference" --fast-join-wrap-filter-long-write-test
    "$out/pokey-poly-reference" --fast-join-wrap-filter-enable-after-test
    "$out/pokey-poly-reference" --fast-join-wrap-filter-enable-before-test
    "$out/pokey-poly-reference" --fast-join-wrap-filter-reenable-test
    "$out/pokey-poly-reference" --fast-join-pending-slow-return-test
    "$out/pokey-poly-reference" --fast-join-pending-slow-return-write-test
    "$out/pokey-poly-reference" --simultaneous-fast-divider-pending-test
    "$out/pokey-poly-reference" --simultaneous-fast-divider-pending-filter-test
    "$out/pokey-poly-reference" --rmt-reset-join-diagnostic
    "$out/pokey-poly-reference" --rmt-reset-join-init-diagnostic
    "$out/pokey-poly-reference" --long-init-waveform-test
    "$out/pokey-poly-reference" --init-pending-waveform-test
    "$out/pokey-poly-reference" --repeated-settled-init-test
    "$out/pokey-poly-reference" --filter-disable-test
fi

# Deliberate word splitting supplies the fixed source and compiler flag lists.
for test in atari8_rmt atari8_rmt_voice atari8_rmt_cycle atari8_rmt_player atari8_rmt_stream; do
    "$CC" $flags -Iinclude -Isrc/maktabasauti "tests/test_$test.c" $common -o "$out/$test"
    "$out/$test"
done

"$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_atari8_rmt_control_cycle.c $common -o "$out/control-cycle-probe"
"$PYTHON" tests/test_atari8_rmt_control_cycle.py "$out/control-cycle-probe"

"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_rmt.c \
    src/decoders/retro/atari8/maktabasauti_rmt.c $common -o "$out/adapter"
"$out/adapter"
if [ -n "${RMT_DURATION_FILE:-}" ]; then
    : "${RMT_DURATION_LINE:?set RMT_DURATION_LINE}"
    : "${RMT_DURATION_MS:?set RMT_DURATION_MS}"
    "$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_atari8_rmt_duration.c \
        src/decoders/retro/atari8/maktabasauti_rmt.c $common -o "$out/duration-reference"
    "$out/duration-reference" "$RMT_DURATION_FILE" "$RMT_DURATION_LINE" "$RMT_DURATION_MS" "${RMT_DURATION_RATE:-8000}"
fi

"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_rmt_host.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_rmt.c $common -lm -o "$out/host"
"$out/host"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_rmt_module_range.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_rmt.c $common -lm -o "$out/module-range"
"$out/module-range"
ATARI8_RMT_V2_OUT="${ATARI8_RMT_V2_OUT:-$out/v2-map}" sh tests/run_atari8_rmt_v2_tests.sh
# Optional external map probe: recovery-host MODULE LINE [LINE ...].
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_atari8_rmt_recovered_host.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_rmt.c $common -lm -o "$out/recovery-host"
if [ -n "${RMT_HOST_CORPUS:-}" ]; then
    find "$RMT_HOST_CORPUS" -type f \( -iname '*.rmt' \) -exec "$out/host" {} +
fi

"$CC" $flags -Iinclude -Isrc/maktabasauti tests/dump_atari8_rmt_registers.c $common -o "$out/registers"
"$out/atari8_rmt_player" "$out/stereo.rmt" --stereo
"$out/atari8_rmt_player" "$out/mono.rmt"
# The trace includes core.c with a write wrapper; do not link it twice.
"$CC" $flags tests/trace_atari8_rmt_writes.c \
    src/decoders/retro/atari8/atari8_rmt.c src/decoders/retro/atari8/atari8_rmt_voice.c \
    src/decoders/retro/atari8/atari8_rmt_cycle.c src/decoders/retro/atari8/atari8_rmt_player.c \
    src/decoders/retro/atari8/atari8_pokey.c src/decoders/retro/atari8/atari8_pcm.c \
    -lm -o "$out/write-trace"
"$PYTHON" tests/test_atari8_rmt_write_cycles.py "$out/write-trace" "$out/mono.rmt" "$out/stereo.rmt"
"$PYTHON" tests/test_rmt_dispatch.py "$out/write-trace" "$out/mono.rmt"
if [ -n "${RMT_POKEY_REFERENCE_DIR:-}" ]; then
    # The probe includes the production core with a write-capture wrapper.
    "$CC" $flags -std=c11 -DRMT_REFERENCE_SDK -Iinclude -Isrc/maktabasauti \
        src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
        src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
        src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
        src/decoders/retro/atari8/maktabasauti_rmt.c \
        -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_rmt_pokey_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
        src/decoders/retro/atari8/atari8_rmt.c src/decoders/retro/atari8/atari8_rmt_voice.c \
        src/decoders/retro/atari8/atari8_rmt_cycle.c src/decoders/retro/atari8/atari8_rmt_player.c \
        src/decoders/retro/atari8/atari8_rmt_stream.c src/decoders/retro/atari8/atari8_pokey.c \
        src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/rmt-pokey-reference"
    "$PYTHON" tests/test_rmt_reference_versions.py "$out/rmt-pokey-reference" --sdk
    "$CC" $flags -std=c11 -Iinclude -Isrc/maktabasauti -I"$RMT_POKEY_REFERENCE_DIR" \
        tests/probe_rmt_sap_pcm_sdk.c "$RMT_POKEY_REFERENCE_DIR/c012294.c" \
        src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
        src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
        src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
        src/decoders/retro/atari8/maktabasauti_rmt.c $common -lm -o "$out/sap-pcm-sdk"
    "$PYTHON" tests/test_rmt_sap_pcm_sdk.py "$out/sap-pcm-sdk" "$out/write-trace" "$out/mono.rmt" "$out/stereo.rmt"
    for module in mono stereo; do
        "$out/rmt-pokey-reference" "$out/$module.rmt" 50000 --skctl-init --strict --pcm
        "$out/rmt-pokey-reference" "$out/$module.rmt" 50000 --skctl-init --strict --pcm --timed-writes
        "$out/rmt-pokey-reference" "$out/$module.rmt" 50000 --align --strict
        "$out/rmt-pokey-reference" "$out/$module.rmt" 50000 --align --timed-writes --strict
    done
fi
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_atari8_rmt_control_redundancy.c $common -o "$out/control-redundancy"
"$PYTHON" tests/test_atari8_rmt_control_redundancy.py "$out/mono.rmt" "$out/control-redundancy"
for module in mono stereo; do
    "$out/registers" "$out/$module.rmt" 128 > "$out/$module-registers.txt"
    "$out/registers" "$out/$module.rmt" 128 --logical > "$out/$module-logical-registers.txt"
    cmp "$out/$module-registers.txt" "$out/$module-logical-registers.txt"
done
"$PYTHON" tests/test_atari8_rmt_register_dump.py "$out/registers" "$out/mono.rmt" "$out/stereo.rmt"
"$PYTHON" tests/test_atari8_rmt_clock_corpus.py
if [ -n "${RMT_CLOCK_CORPUS:-}" ]; then
    "$PYTHON" tests/probe_atari8_rmt_clock_corpus.py "$RMT_CLOCK_CORPUS" "$out/registers" --frames "${RMT_CLOCK_CORPUS_FRAMES:-1000}"
fi
discovery_asap=${RMT_DISCOVERY_ASAPSCAN:-${RMT_ASAPSCAN:-}}
"$CC" $flags tests/list_atari8_rmt_subsongs.c src/decoders/retro/atari8/atari8_rmt.c -o "$out/list-early-end-subsongs"
if [ -n "$discovery_asap" ]; then
    "$PYTHON" tests/probe_atari8_rmt_early_end_discovery.py "$out/list-early-end-subsongs" "$out/registers" --host "$out/recovery-host" --asapscan "$discovery_asap"
else
    "$PYTHON" tests/probe_atari8_rmt_early_end_discovery.py "$out/list-early-end-subsongs" "$out/registers" --host "$out/recovery-host"
fi
if [ -n "$discovery_asap" ]; then
    "$PYTHON" tests/test_atari8_rmt_null_tracks.py "$out/registers" --host "$out/host" --asapscan "$discovery_asap"
else
    "$PYTHON" tests/test_atari8_rmt_null_tracks.py "$out/registers" --host "$out/host"
fi
if [ -n "$discovery_asap" ]; then
    "$PYTHON" tests/probe_atari8_rmt_silent_channels.py "$out/atari8_rmt" "$out/registers" "$discovery_asap"
fi
"$PYTHON" tests/test_atari8_rmt_empty_resume.py "$out/mono.rmt" "$out/atari8_rmt_cycle" "$out/registers"
"$PYTHON" tests/test_atari8_rmt_initial_empty.py "$out/registers" "$out/stereo.rmt"
"$PYTHON" tests/test_atari8_rmt_tables.py "$out/mono.rmt"
"$PYTHON" tests/test_atari8_rmt_driver_tuning.py
"$PYTHON" tests/test_atari8_rmt_v0_equivalence.py
"$PYTHON" tests/test_atari8_rmt_effect_matrix.py "$out/mono.rmt"
"$PYTHON" tests/test_atari8_rmt_two_tone_fixture.py
"$PYTHON" tests/test_atari8_rmt_two_tone_pcm_fixture.py
"$PYTHON" tests/test_atari8_rmt_linked_slide_fixture.py
"$PYTHON" tests/test_atari8_rmt_early_end.py "$out/mono.rmt"
"$PYTHON" tests/test_atari8_rmt_patterns.py
"$PYTHON" tests/test_atari8_rmt_diagnostic_tuning.py "$out/stereo.rmt" "$out/registers"
"$CC" $flags tests/test_atari8_startup_events.c \
    src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c \
    -lm -o "$out/startup-events"
"$out/startup-events"
"$CC" $flags tests/probe_rmt_init_frame.c src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/init-frame"
"$PYTHON" tests/test_rmt_init_frame.py "$out/init-frame"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/render_atari8_rmt_pcm.c $common -o "$out/render"
"$PYTHON" tests/test_atari8_rmt_pcm_renderer.py "$out/render" "$out/mono.rmt" "$out/stereo.rmt"
"$PYTHON" tests/test_atari8_rmt_audctl_phase.py "$out/render"
# v0/v1 data transplants above check layout only. Historical v0 uses a
# different startup pipeline; require original-player goldens instead of
# the former (incorrect) byte-identical v0/v1 PCM assumption.
"$CC" $flags tests/test_atari8_rmt_v0_stream.c $common -lm -o "$out/v0-stream"
"$PYTHON" tests/test_atari8_rmt_v0_playback.py "$out/registers" "$out/v0-stream"
"$out/render" "$out/mono.rmt" "$out/mono.raw" 1
"$out/render" "$out/stereo.rmt" "$out/stereo.raw" 1
"$out/render" "$out/stereo.rmt" "$out/stereo-modern.raw" 1 --command7-audctl
cmp "$out/stereo.raw" "$out/stereo-modern.raw"
test "$(wc -c < "$out/mono.raw")" -eq 96000
test "$(wc -c < "$out/stereo.raw")" -eq 192000
"$PYTHON" tests/test_atari8_rmt_pcm_transition.py
"$PYTHON" tests/test_atari8_rmt_pcm_alignment.py
"$PYTHON" tests/test_atari8_rmt_pcm_ab.py
"$PYTHON" tests/test_atari8_rmt_pcm_voices.py
"$PYTHON" tests/test_atari8_rmt_stereo_multispeed.py
"$PYTHON" tests/test_atari8_rmt_stereo_filters.py
"$PYTHON" tests/test_atari8_rmt_polyphonic_effects.py
"$PYTHON" tests/test_compare_atari8_rmt_pcm.py
"$PYTHON" tests/test_compare_atari8_rmt_registers.py
"$PYTHON" tests/test_atari8_rmt_write_timing.py
"$PYTHON" tests/test_atari8_bridge_audio_phase.py
if [ -n "${RMT_ASAPSCAN:-}" ]; then
    "$(dirname "$RMT_ASAPSCAN")/asapconv" -o "$out/driver-mono-reference.sap" "$out/mono.rmt"
    "$PYTHON" tests/probe_atari8_rmt_driver_tuning.py "$out/mono.rmt" "$out/driver-mono-reference.sap" "$out/mono.rmt" "$RMT_ASAPSCAN" "$out/registers" --frames 200 --strict --fastplay 312 --measure-overflow --options-json "$out/driver-mono-options.json"
    if [ "${RMT_REFERENCE_PCM:-0}" = 1 ]; then
        "$PYTHON" tests/probe_atari8_rmt_pcm_alignment.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" "$out/registers" "$RMT_ASAPSCAN"
        "$PYTHON" tests/probe_atari8_rmt_pcm_transition.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" --dump "$out/registers" --asapscan "$RMT_ASAPSCAN" --timed-writes --max-phase-error 2
        "$PYTHON" tests/probe_atari8_rmt_audctl_switch_phase.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" --dump "$out/registers" --asapscan "$RMT_ASAPSCAN"
        "$PYTHON" tests/probe_atari8_rmt_audctl_switch_phase.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" --dump "$out/registers" --asapscan "$RMT_ASAPSCAN" --base-clock
        "$PYTHON" tests/probe_atari8_rmt_audctl_switch_phase.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" --dump "$out/registers" --asapscan "$RMT_ASAPSCAN" --linked-clock
        "$PYTHON" tests/probe_atari8_rmt_audctl_switch_phase.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" --dump "$out/registers" --asapscan "$RMT_ASAPSCAN" --linked-clock --timed-writes --check-write-timing
        "$PYTHON" tests/probe_atari8_rmt_audctl_switch_phase.py "$out/render" "$(dirname "$RMT_ASAPSCAN")/asapconv" --dump "$out/registers" --asapscan "$RMT_ASAPSCAN" --link-switch
    fi
    "$PYTHON" tests/test_atari8_rmt_audctl_phase.py "$out/render" --asapconv "$(dirname "$RMT_ASAPSCAN")/asapconv"
    for command in 0 1 2 3 4 5 6 7; do
        "$PYTHON" tests/probe_atari8_rmt_bass16.py "$out/mono.rmt" "$RMT_ASAPSCAN" --sauti "$out/registers" --strict --all-registers --frames 32 --command "$command" --parameter 17
    done
    "$PYTHON" tests/probe_atari8_rmt_high_track.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_high_track.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --entries 256
    "$PYTHON" tests/probe_atari8_rmt_channel_jumps.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_unaligned_jump.py "$out/mono.rmt" "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_extended_subsongs.py "$out/mono.rmt" "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_shared_instruments.py "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_shared_instruments.py "$out/registers" "$RMT_ASAPSCAN" --sequence
    "$PYTHON" tests/probe_atari8_rmt_shared_instruments.py "$out/registers" "$RMT_ASAPSCAN" --start-in-sequence
    "$PYTHON" tests/probe_atari8_rmt_shared_tracks.py "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_shared_tracks.py "$out/registers" "$RMT_ASAPSCAN" --jump
    "$PYTHON" tests/probe_atari8_rmt_shared_tracks.py "$out/registers" "$RMT_ASAPSCAN" --sequence
    "$PYTHON" tests/probe_atari8_rmt_shared_tracks.py "$out/registers" "$RMT_ASAPSCAN" --start-in-sequence
    "$PYTHON" tests/probe_atari8_rmt_shared_tracks.py "$out/registers" "$RMT_ASAPSCAN" --inside-sequence
    "$PYTHON" tests/probe_atari8_rmt_command7_audctl.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_command7_audctl.py "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_command7_audctl.py "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN" --polyphonic
    "$PYTHON" tests/probe_atari8_rmt_command7_audctl.py "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN" --polyphonic --filter
    for distortion in 0 2 4 6 8 12 14; do
        "$PYTHON" tests/probe_atari8_rmt_command7_audctl.py "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN" --distortion "$distortion"
    done
    "$PYTHON" tests/probe_atari8_rmt_track_wrap.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_track_wrap.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cross-byte
    "$PYTHON" tests/probe_atari8_rmt_track_wrap.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --stereo
    "$PYTHON" tests/probe_atari8_rmt_track_wrap.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cross-byte --stereo
    "$PYTHON" tests/probe_atari8_rmt_subsongs.py "$out/atari8_rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_extended_pause.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_extended_pause.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --empty-track --frames 4500
    "$PYTHON" tests/probe_atari8_rmt_empty_resume.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --matrix
    "$PYTHON" tests/probe_atari8_rmt_empty_resume.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --matrix --stereo
    "$PYTHON" tests/probe_atari8_rmt_empty_resume.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --matrix --same-channel --stereo
    "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 105 --start-case 104 --frames 300 --seed 902103 --tracks 8 --instruments 8 --track-jumps --switch-instruments --long-pauses --multi-tables
    "$PYTHON" tests/probe_atari8_rmt_multispeed.py "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_high_speed.py "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_stereo_multispeed.py "$out/registers" "$RMT_ASAPSCAN"
    "$PYTHON" tests/probe_atari8_rmt_stereo_multispeed.py "$out/registers" "$RMT_ASAPSCAN" --retrigger
    if [ -n "${RMT_REFERENCE_CORPUS:-}" ]; then
        "$PYTHON" tests/probe_atari8_rmt_corpus.py "$RMT_REFERENCE_CORPUS" "$RMT_ASAPSCAN" "$out/registers" --auto-start
        if [ "${RMT_REFERENCE_ALL_SUBSONGS:-0}" = 1 ] || [ "${RMT_REFERENCE_FULL_DURATION:-0}" = 1 ]; then
            "$CC" $flags tests/list_atari8_rmt_subsongs.c src/decoders/retro/atari8/atari8_rmt.c -o "$out/list-subsongs"
            set --
            if [ "${RMT_REFERENCE_FULL_DURATION:-0}" = 1 ]; then
                set -- --full-duration --include-single --strict-discovery --asap-entry-map
            fi
            "$PYTHON" tests/probe_atari8_rmt_all_subsongs.py "$RMT_REFERENCE_CORPUS" "$RMT_ASAPSCAN" "$out/registers" "$out/list-subsongs" \
                --report-json "$out/asap-subsongs.json" "$@"
        fi
    fi
    if [ "${RMT_ASAP_EFFECTS:-0}" = 1 ]; then
        for speed in 5 6 7 8; do
            "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 10 --frames 100 --seed 20261201 --wide --wide-notes --tempo --tables --engine-speed "$speed" --fastplay 312
            "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 10 --frames 100 --seed 20261202 --wide --wide-notes --tempo --tables --engine-speed "$speed" --fastplay 262 --ntsc
        done
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 10 --frames 100 --seed 20261201 --wide --wide-notes --tempo --tables --engine-speed 5 --fastplay 312 --timed-writes
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 30 --frames 100 --seed 771203 --wide --wide-notes --tempo --tables --fastplay 157 --timed-writes
        for fastplay in 155 156 158 159; do
            "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 40 --frames 200 --seed 771203 --wide --wide-notes --tempo --tables --fastplay "$fastplay" --timed-writes
        done
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN"
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --active --frames 150
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --active-note --frames 150
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --active --chain --frames 150
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --stereo --active --chain --frames 100
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --stereo --active-note --replacement volume --frames 100
        "$PYTHON" tests/probe_atari8_rmt_early_end.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --stereo --active-note --chain --replacement note --frames 200
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 200 --frames 150 --seed 20261228
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 276 --frames 60 --seed 20261229
        for tracks in 4 8; do
            "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 160 --seed 20270103 --tracks "$tracks"
        done
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 180 --seed 20270107 --tracks 8 --track-jumps
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 160 --seed 20270110 --tracks 8 --instruments 8 --track-jumps
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 200 --seed 20270113 --tracks 8 --instruments 8 --track-jumps --switch-instruments
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 240 --seed 20270117 --tracks 8 --instruments 8 --track-jumps --switch-instruments --multi-tables
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 50 --frames 500 --seed 20270115 --tracks 8 --instruments 8 --track-jumps --switch-instruments --long-pauses
        "$PYTHON" tests/probe_atari8_rmt_patterns.py "$out/registers" "$RMT_ASAPSCAN" --cases 20 --frames 1000 --seed 20261203 --tracks 8 --instruments 8 --track-jumps --switch-instruments --long-pauses --multi-tables
        "$PYTHON" tests/probe_atari8_rmt_effect_matrix.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cases 1000 --frames 6 --seed 42
        "$PYTHON" tests/probe_atari8_rmt_effect_matrix.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cases 500 --frames 6 --seed 1
        "$PYTHON" tests/probe_atari8_rmt_effect_matrix.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cases 500 --frames 6 --seed 999
        "$PYTHON" tests/probe_atari8_rmt_effect_matrix.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --wide --cases 200 --frames 150 --seed 20261213
        "$PYTHON" tests/probe_atari8_rmt_effect_matrix.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --wide --cases 20 --frames 500 --seed 81319
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 300 --frames 16
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --switch --clear-audctl --cases 100 --frames 100 --seed 20261214
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --switch --force-audctl 2 --channel-map ff00ffffff00ffff --cases 100 --frames 100 --seed 20261215
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --switch --cases 500 --frames 100 --seed 20261214
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --switch --tables --cases 100 --frames 120 --seed 20261219
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --tempo --tables --cases 100 --frames 120 --seed 20261220
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --wide-notes --switch --cases 100 --frames 100 --seed 20261223
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --wide-notes --tempo --tables --cases 100 --frames 100 --seed 20261224
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --switch --force-audctl 0x2c --channel-map 00ffff0100ffff01 --cases 100 --frames 100 --seed 20261217
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 50 --retrigger
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 50 --switch
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 100 --tempo
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 50
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 50 --retrigger
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --long --cases 100 --frames 150 --seed 20261206
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --crossing --cases 100 --frames 200 --seed 20261207
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --long --wide --cases 100 --frames 150 --seed 20261208
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --zero-speed --retrigger --cases 10 --frames 1000 --seed 20261209
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --zero-command --retrigger --cases 10 --frames 1000 --seed 20261210
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --song-speed 255 --retrigger --cases 10 --frames 1000 --seed 20261230
        "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --command-speed 255 --retrigger --cases 10 --frames 1000 --seed 20261231
        for fastplay in 78 100 157 312 500 1000; do
            "$PYTHON" tests/probe_atari8_rmt_tables.py "$out/mono.rmt" "$out/registers" "$RMT_ASAPSCAN" --fastplay "$fastplay" --cases 20 --frames 80 --seed 20261225
        done
        # FASTPLAY 157 can place a snapshot in the middle of the reference
        # driver's register writes; the high-level player updates atomically.
        for fastplay in 78 100 312 500 1000; do
            "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --wide-notes --tempo --tables --fastplay "$fastplay" --cases 30 --frames 100 --seed 20261226
        done
        for fastplay in 131 262 524; do
            "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --wide --wide-notes --tempo --tables --ntsc --fastplay "$fastplay" --cases 50 --frames 100 --seed 20261227
        done
        "$PYTHON" tests/probe_atari8_rmt_polyphonic_effects.py "$out/registers" "$RMT_ASAPSCAN" --cases 100 --frames 50 --switch --tables
    fi
    if [ -n "${RMT_REFERENCE_SAP:-}" ]; then
        "$PYTHON" tests/probe_atari8_rmt_stereo_filters.py "$out/registers" "$RMT_ASAPSCAN" --reference-sap "$RMT_REFERENCE_SAP"
    fi
    if [ -n "${RMT_MODERN_REFERENCE_SAP:-}" ]; then
        "$PYTHON" tests/probe_atari8_rmt_two_tone.py "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP"
        for speed in 1 2 3 4; do
            "$PYTHON" tests/probe_atari8_rmt_two_tone.py "$out/stereo.rmt" "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --random 10 --random-only --switch --frames 32 --speed "$speed"
        done
        "$PYTHON" tests/probe_atari8_rmt_linked_slide.py "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --profile hold --speed 4 --start-delay 4
        "$PYTHON" tests/probe_atari8_rmt_linked_slide.py "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --profile hold --speed 4 --start-delay 4 --low-dac
        "$PYTHON" tests/probe_atari8_rmt_linked_slide.py "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --profile hold --speed 4 --start-delay 4 --alternating-two-tone
        "$PYTHON" tests/probe_atari8_rmt_linked_slide.py "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --profile hold --speed 4 --start-delay 4 --alternating-audctl
        "$PYTHON" tests/probe_atari8_rmt_linked_slide.py "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --profile hold --speed 4 --start-delay 4 --low-filter --high-filter
        "$PYTHON" tests/probe_atari8_rmt_linked_slide.py "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --profile hold --speed 4 --start-delay 4 --low-retrigger --alternating-envelope
        if [ "${RMT_REFERENCE_PCM:-0}" = 1 ]; then
            "$PYTHON" tests/probe_atari8_rmt_two_tone_pcm.py "$out/render" "$out/registers" "$RMT_ASAPSCAN" "$RMT_MODERN_REFERENCE_SAP" --seconds 2
        fi
    fi
fi
if [ -n "${RMT_ASAP_SOURCE_DIR:-}" ]; then
    instrument_matrix_root=$(mktemp -d "$out/instrument-matrix-XXXXXX")
    "$PYTHON" tests/probe_atari8_rmt_instrument_matrix.py "$RMT_ASAP_SOURCE_DIR" "$instrument_matrix_root/results" --native "$out/registers"
fi
printf '%s\n' 'PASS: self-contained RMT regression suite'
