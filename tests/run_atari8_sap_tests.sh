#!/bin/sh
# Native SAP B/C/D/S/R regressions over the shared Atari8 core.
# Synthetic programs only; no external music or reference emulator needed.
set -eu
cd "$(dirname "$0")/.."

if [ "${SAP_B_IRQ_FROM_RESET:-0}" = 1 ] && [ -z "${RMT_POKEY_REFERENCE_DIR:-}" ]; then
    echo "SAP_B_IRQ_FROM_RESET=1 requires RMT_POKEY_REFERENCE_DIR" >&2
    exit 2
fi
CC=${CC:-cc}
PYTHON=${PYTHON:-python3}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_SAP_OUT:-build/sap-regression}
mkdir -p "$out"
common="src/decoders/retro/atari8/atari8_cpu.c
src/decoders/retro/atari8/atari8_machine.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c
src/decoders/retro/atari8/atari8_sapb.c
src/decoders/retro/atari8/atari8_sapb_stream.c
src/decoders/retro/atari8/atari8_sap_stream.c
src/decoders/retro/atari8/atari8_sapr.c"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
"$CC" $flags tests/test_atari8_sap_default_stimer.c $common -lm -o "$out/default-stimer"
"$out/default-stimer"
"$CC" $flags tests/test_atari8_pokey_write_cycle.c $common -lm -o "$out/write-cycle"
"$out/write-cycle"

# Deliberate splitting of fixed source/flag lists, as in the RMT suite.
for test in atari8_cpu atari8_cpu_irq atari8_cpu_nmi atari8_machine atari8_sap_nmist atari8_sapb atari8_sapr atari8_sap_gtia atari8_sap_covox atari8_sap_service atari8_sap_skctl; do
    "$CC" $flags "tests/test_$test.c" $common -lm -o "$out/$test"
    "$out/$test"
done
# Optional real SAP-D push/pull/checkpoint oracle for the explicit model.
"$CC" $flags tests/probe_atari8_sap_service_stream.c $common -lm -o "$out/service-stream"
if [ -n "${SAP_SERVICE_STREAM_FILE:-}" ]; then
    "$out/service-stream" "$SAP_SERVICE_STREAM_FILE"
fi
# Optional instruction-local COVOX write-time oracle from external ASAP C.
if [ -n "${SAP_ASAP_SOURCE_DIR:-}" ]; then
    "$CC" $flags -Wno-unused-function -Wno-unused-parameter -D_POSIX_C_SOURCE=200809L \
        -c "$SAP_ASAP_SOURCE_DIR/asap.c" -o "$out/asap-header.o"
    "$CC" $flags -I"$SAP_ASAP_SOURCE_DIR" tests/probe_atari8_sap_header_reference.c \
        $common "$out/asap-header.o" -lm -o "$out/header-reference"
    "$out/header-reference"
    sh tests/run_atari8_covox_cpu_reference.sh
    sh tests/run_atari8_sap_service_reference.sh
fi
# Optional separately obtained AcidSAP binary; no upstream code is bundled.
if [ -n "${ACIDSAP_ASYNC_RECEIVE_FILE:-}" ]; then
    sh tests/run_atari8_pokey_receive_acid.sh
fi
if [ -n "${ACIDSAP_WSYNC_FILE:-}${ACIDSAP_VCOUNT_FILE:-}${ACIDSAP_CPU_TIMING_FILE:-}" ]; then
    "$CC" $flags tests/probe_atari8_wsync_acid.c $common -lm -o "$out/wsync-acid"
    if [ -n "${ACIDSAP_WSYNC_FILE:-}" ]; then "$out/wsync-acid" "$ACIDSAP_WSYNC_FILE"; fi
    if [ -n "${ACIDSAP_VCOUNT_FILE:-}" ]; then "$out/wsync-acid" "$ACIDSAP_VCOUNT_FILE" vcount; fi
    if [ -n "${ACIDSAP_CPU_TIMING_FILE:-}" ]; then "$out/wsync-acid" "$ACIDSAP_CPU_TIMING_FILE" cpu; fi
fi
if [ -n "${ACIDSAP_TIMER_IRQ_FILE:-}${ACIDSAP_TIMER_GRANULARITY_FILE:-}${ACIDSAP_FAST_IRQST_FILE:-}${ACIDSAP_SLOW_INIT_FILE:-}${ACIDSAP_FAST_DISPATCH_FILE:-}" ]; then
    "$CC" $flags tests/probe_atari8_pokey_irq_acid.c $common -lm -o "$out/timer-irq-acid"
    if [ -n "${ACIDSAP_TIMER_IRQ_FILE:-}" ]; then "$out/timer-irq-acid" "$ACIDSAP_TIMER_IRQ_FILE" timers; fi
    if [ -n "${ACIDSAP_TIMER_GRANULARITY_FILE:-}" ]; then "$out/timer-irq-acid" "$ACIDSAP_TIMER_GRANULARITY_FILE" granularity; fi
    if [ -n "${ACIDSAP_FAST_IRQST_FILE:-}" ]; then "$out/timer-irq-acid" "$ACIDSAP_FAST_IRQST_FILE" fastirqst; fi
    if [ -n "${ACIDSAP_SLOW_INIT_FILE:-}" ]; then "$out/timer-irq-acid" "$ACIDSAP_SLOW_INIT_FILE" slowinit; fi
    if [ -n "${ACIDSAP_FAST_DISPATCH_FILE:-}" ]; then "$out/timer-irq-acid" "$ACIDSAP_FAST_DISPATCH_FILE" fastdispatch; fi
fi
"$CC" $flags -pthread tests/test_atari8_sap_threads.c $common -lm -o "$out/threads"
"$out/threads"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_sap.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_sap.c $common -lm -o "$out/host"
"$out/host"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_sap_service.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_sap.c $common -lm -o "$out/service-host"
"$out/service-host"
"$CC" $flags -Iinclude -Isrc/maktabasauti tests/probe_maktabasauti_sap_service.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_sap.c $common -lm -o "$out/public-service-stream"
# SAP-R length follows complete register rows even with a conflicting TIME.
"$PYTHON" tests/check_atari8_sapr_public.py "$out/public-service-stream"
if [ -n "${SAP_PUBLIC_SERVICE_STREAM_FILE:-}" ]; then
    "$out/public-service-stream" "$SAP_PUBLIC_SERVICE_STREAM_FILE" "${SAP_PUBLIC_SERVICE_SONG:-0}" "${SAP_PUBLIC_SERVICE_RATE:-8000}" --declared-time
fi
"$PYTHON" tests/check_atari8_sap_short_time.py "$out/service-stream" "$out/public-service-stream"
"$CC" $flags tests/trace_atari8_sapb.c $common -lm -o "$out/sap-trace"
"$PYTHON" tests/test_atari8_sap_trace_format.py "$out/sap-trace"
"$CC" $flags tests/render_atari8_sapb.c $common -lm -o "$out/sap-render"
# Optional independent activity/routing oracle; ASAP stays external.
if [ -n "${SAP_ASAPCONV:-}" ]; then
    sap_stimer_reference=$(mktemp -d "$out/stimer-mix.XXXXXX")
    "$PYTHON" tests/probe_atari8_sap_stimer_mix.py --renderer "$out/sap-render" \
        --asapconv "$SAP_ASAPCONV" --out "$sap_stimer_reference/accepted"
    sap_skctl_reference=$(mktemp -d "$out/skctl-reference.XXXXXX")
    mkdir "$sap_skctl_reference/fixtures"
    "$out/atari8_sap_skctl" "$sap_skctl_reference/fixtures"
    "$PYTHON" tests/probe_atari8_sap_skctl_reference.py "$sap_skctl_reference/fixtures" \
        "$SAP_ASAPCONV" "$sap_skctl_reference/reference"
    mkdir -p "$out/covox-fixtures"
    "$out/atari8_sap_covox" "$out/covox-fixtures"
    "$PYTHON" tests/probe_atari8_sap_covox_reference.py "$out/covox-fixtures" \
        "$SAP_ASAPCONV" "$out/sap-render" "$out/covox-reference"
    mkdir -p "$out/gtia-fixtures"
    "$out/atari8_sap_gtia" "$out/gtia-fixtures"
    "$PYTHON" tests/probe_atari8_sap_gtia_reference.py "$out/gtia-fixtures" \
        "$SAP_ASAPCONV" "$out/sap-render" "$out/gtia-reference"
fi
# The native tracer includes core.c under a renamed write entry point.
"$CC" $flags tests/trace_atari8_rmt_writes.c \
    src/decoders/retro/atari8/atari8_rmt.c \
    src/decoders/retro/atari8/atari8_rmt_voice.c \
    src/decoders/retro/atari8/atari8_rmt_cycle.c \
    src/decoders/retro/atari8/atari8_rmt_player.c \
    src/decoders/retro/atari8/atari8_rmt_stream.c \
    src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/rmt-trace"
"$PYTHON" tests/test_atari8_write_replay.py --rmt-trace "$out/rmt-trace" \
    --sap-trace "$out/sap-trace" --sap-render "$out/sap-render"
"$PYTHON" tests/test_atari8_rmt_sap_pcm.py
"$CC" $flags tests/probe_atari8_sap_irq_handler.c $common -lm -o "$out/irq-handler"
handler_irq_root=$(mktemp -d "$out/irq-handler-XXXXXX")
if [ -n "${RMT_POKEY_REFERENCE_DIR:-}" ]; then
    # SAP B runs INIT during open. GNU ld wrapping can install the
    # reference before the first bus cycle without changing the decoder.
    irq_flags=
    irq_checks=
    if [ "${SAP_B_IRQ_FROM_RESET:-0}" = 1 ]; then
        irq_flags="-DSAP_B_IRQ_FROM_RESET -Wl,--wrap=atari8_machine_init,--wrap=atari8_cpu_set_irq,--wrap=atari8_cpu_step"
        irq_checks=--b-reset
        "$CC" $flags -std=c11 -Wl,--wrap=atari8_machine_init,--wrap=atari8_pcm_pokey_dac,--wrap=atari8_cpu_step \
            -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_sap_gate_reference.c \
            "$RMT_POKEY_REFERENCE_DIR/c012294.c" $common -lm -o "$out/gate-reference"
        "$PYTHON" tests/check_atari8_sap_two_tone.py "$out/gate-reference"
        "$PYTHON" tests/check_atari8_sap_irq_mask.py "$out/gate-reference"
    fi
    "$CC" $flags -std=c11 $irq_flags -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_sap_irq_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" $common -lm -o "$out/irq-reference"
    "$PYTHON" tests/check_atari8_sap_irq_reference.py "$out/irq-reference" $irq_checks
    cold_irq_root=$(mktemp -d "$out/irq-cold-XXXXXX")
    "$PYTHON" tests/check_atari8_sap_cold_irq_reference.py "$out/irq-reference" "$cold_irq_root/results"
    init_layout_root=$(mktemp -d "$out/irq-init-layout-XXXXXX")
    "$PYTHON" tests/check_atari8_sap_init_layout_reference.py "$out/irq-reference" "$init_layout_root/results"
    "$PYTHON" tests/check_atari8_sap_handler_reference.py "$out/irq-handler" "$handler_irq_root/results" --irq-reference "$out/irq-reference"
else
    "$PYTHON" tests/check_atari8_sap_handler_reference.py "$out/irq-handler" "$handler_irq_root/results"
fi
if [ -n "${SAP_ASAP_SOURCE_DIR:-}" ]; then
    handler_asap_root=$(mktemp -d "$out/irq-handler-asap-XXXXXX")
    "$PYTHON" tests/probe_atari8_sap_handler_asap.py "$SAP_ASAP_SOURCE_DIR" "$handler_asap_root/results"
fi
"$CC" $flags tests/probe_atari8_sap_nested_irq.c $common -lm -o "$out/nested-irq"
nested_irq_root=$(mktemp -d "$out/irq-nested-XXXXXX")
set -- "$out/nested-irq" "$nested_irq_root/results"
if [ -n "${SAP_ASAP_SOURCE_DIR:-}" ]; then
    set -- "$@" --asap "$SAP_ASAP_SOURCE_DIR"
fi
if [ -n "${RMT_POKEY_REFERENCE_DIR:-}" ]; then
    set -- "$@" --irq-reference "$out/irq-reference"
fi
"$PYTHON" tests/probe_atari8_sap_nested_irq.py "$@"
printf '%s\n' 'PASS: self-contained SAP regression suite'
