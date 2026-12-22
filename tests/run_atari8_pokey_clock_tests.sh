#!/bin/sh
# Focused clock-boundary gate; optional independent reference stays external.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
export ASAN_OPTIONS
out=${ATARI8_POKEY_CLOCK_OUT:-build/pokey-clock-regression}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
"$CC" $flags tests/test_atari8_pokey_serial_clock_select.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/serial-clock-select"
"$out/serial-clock-select"
"$CC" $flags tests/test_atari8_core_reset.c src/decoders/retro/atari8/atari8_core.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/core-reset"
"$out/core-reset"
"$CC" $flags tests/test_atari8_pokey_irq_pin.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/irq-pin"
"$out/irq-pin"
"$CC" $flags tests/test_atari8_pokey_stimer_irq.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/stimer-irq"
"$out/stimer-irq"
"$CC" $flags tests/test_atari8_pokey_split_clock.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-clock"
"$CC" $flags tests/test_atari8_pokey_split_reload.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-reload"
"$CC" $flags tests/test_atari8_pokey_pending_high.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/pending-high"
"$out/pending-high"
"$CC" $flags tests/test_atari8_pokey_fast_filter.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/fast-filter"
"$out/fast-filter"
"$CC" $flags tests/test_atari8_pokey_wrap_edge.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/wrap-edge"
"$out/wrap-edge"
"$CC" $flags tests/test_atari8_pokey_fast_divider.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/fast-divider"
"$out/fast-divider"
"$CC" $flags tests/test_atari8_pokey_linked_divider.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/linked-divider"
"$out/linked-divider"
"$CC" $flags tests/test_atari8_pokey_compound_split.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/compound-split"
"$out/compound-split"
"$CC" $flags tests/test_atari8_pokey_split_stimer.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-stimer"
"$out/split-stimer"
"$CC" $flags tests/test_atari8_pokey_split_filter_toggle.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-filter-toggle"
"$out/split-filter-toggle"
"$CC" $flags tests/test_atari8_pokey_split_filter_history.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-filter-history"
"$out/split-filter-history"
"$CC" $flags tests/test_atari8_pokey_split_mux_pulse.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-mux-pulse"
"$out/split-mux-pulse"
"$CC" $flags tests/test_atari8_pokey_split_wrap.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-wrap"
"$out/split-wrap"
"$CC" $flags tests/test_atari8_pokey_split_pending_filter.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-pending-filter"
"$out/split-pending-filter"
"$CC" $flags tests/test_atari8_pokey_split_source_credit.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/split-source-credit"
"$out/split-source-credit"
"$CC" $flags tests/test_atari8_pokey_followup_stimer.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/followup-stimer"
"$CC" $flags tests/test_atari8_pokey_linked_reset.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/linked-reset"
"$out/linked-reset"
"$CC" $flags tests/test_atari8_pokey_join_raw_phase.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/join-raw-phase"
"$CC" $flags tests/test_atari8_pokey_unjoin_filter.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/unjoin-filter"
"$out/unjoin-filter"
"$CC" $flags tests/test_atari8_pokey_filter_enable.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/filter-enable"
"$out/filter-enable"
"$CC" $flags tests/test_atari8_pokey_link_inverse.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/link-inverse"
"$out/link-inverse"
"$CC" $flags tests/test_atari8_pokey_link_filter.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/link-filter"
"$out/link-filter"
"$CC" $flags tests/test_atari8_pokey_link_reset_replay.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/link-reset-replay"
"$out/link-reset-replay"
"$CC" $flags tests/test_atari8_pokey_link_delayed_reset.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/link-delayed-reset"
"$out/link-delayed-reset"
"$out/join-raw-phase"
"$out/followup-stimer"
"$CC" $flags tests/test_atari8_pokey_low_pending.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/low-pending"
"$out/low-pending"
"$CC" $flags tests/test_atari8_pokey_transition_deadlines.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/transition-deadlines"
"$out/transition-deadlines"
"$out/split-reload"
"$out/split-clock"
"$CC" $flags tests/test_atari8_pokey_clock.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/golden"
"$out/golden"
"$CC" $flags tests/test_atari8_pokey_linked_pulse.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/linked-pulse"
"$out/linked-pulse"
"$CC" $flags tests/test_atari8_pokey_joined_source.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/joined-source"
"$out/joined-source"
"$CC" $flags tests/test_atari8_pokey_linked_stimer.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/linked-stimer"
"$out/linked-stimer"
"$CC" $flags tests/test_atari8_pokey_linked_terminal.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/linked-terminal"
"$out/linked-terminal"
"$CC" $flags tests/test_atari8_pokey_clock_undo.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/clock-undo"
"$out/clock-undo"
"$CC" $flags tests/test_atari8_pokey_clock_return.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/clock-return"
"$out/clock-return"
"$CC" $flags tests/test_atari8_pokey_clock_stimer.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/clock-stimer"
"$out/clock-stimer"
"$CC" $flags tests/test_atari8_pokey_clock_stimer_irq.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/clock-stimer-irq"
"$out/clock-stimer-irq"
"$CC" $flags tests/test_atari8_pokey_slow_unjoin.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/slow-unjoin"
"$out/slow-unjoin"
"$CC" $flags tests/test_atari8_pokey_slow_join.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/slow-join"
"$out/slow-join"
"$CC" $flags tests/test_atari8_pokey_short_init.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/short-init"
"$out/short-init"
"$CC" $flags tests/test_atari8_pokey_receive.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/receive"
"$out/receive"
"$CC" $flags tests/test_atari8_pokey_compound_join.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/compound_join"
"$out/compound_join"
"$CC" $flags tests/test_atari8_pokey_clock_filters.c src/decoders/retro/atari8/atari8_pokey.c -o "$out/clock_filters"
"$out/clock_filters"
if [ -n "${RMT_POKEY_REFERENCE_DIR:-}" ]; then
    "$CC" -DPOKEY_SERIAL_SELECT_REFERENCE $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_serial_clock_select.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/serial-clock-select-reference"
    "$out/serial-clock-select-reference"
    "$CC" -DSAUTI_POKEY_EXTERNAL_REFERENCE $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_receive.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/receive-reference"
    "$out/receive-reference"
    "$CC" -DSAUTI_POKEY_EXTERNAL_REFERENCE $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_short_init.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/short-init-reference"
    "$out/short-init-reference"
    "$CC" -DSAUTI_POKEY_EXTERNAL_REFERENCE $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_slow_join.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/slow-join-reference"
    "$out/slow-join-reference" --full
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_irq_pin_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/irq-pin-reference"
    "$out/irq-pin-reference"
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_split_clock_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-clock-reference"
    "$out/split-clock-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_split_reload_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-reload-reference"
    "$out/split-reload-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_pending_high_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/pending-high-reference"
    "$out/pending-high-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_fast_filter_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/fast-filter-reference"
    "$out/fast-filter-reference" --strict
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_wrap_edge_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/wrap-edge-reference"
    "$out/wrap-edge-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_fast_divider_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/fast-divider-reference"
    "$out/fast-divider-reference" --regression
    "$CC" $flags -DPOKEY_LINKED_DIVIDER_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_linked_divider.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/linked-divider-reference"
    "$out/linked-divider-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_COMPOUND_SPLIT_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_compound_split.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/compound-split-reference"
    "$out/compound-split-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_STIMER_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_stimer.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-stimer-reference"
    "$out/split-stimer-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_FILTER_TOGGLE_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_filter_toggle.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-filter-toggle-reference"
    "$out/split-filter-toggle-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_FILTER_HISTORY_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_filter_history.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-filter-history-reference"
    "$out/split-filter-history-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_MUX_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_mux_pulse.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-mux-pulse-reference"
    "$out/split-mux-pulse-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_WRAP_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_wrap.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-wrap-reference"
    "$out/split-wrap-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_PENDING_FILTER_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_pending_filter.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-pending-filter-reference"
    "$out/split-pending-filter-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_SPLIT_SOURCE_CREDIT_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_split_source_credit.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/split-source-credit-reference"
    "$out/split-source-credit-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_FOLLOWUP_STIMER_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_followup_stimer.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/followup-stimer-reference"
    "$out/followup-stimer-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_LINKED_RESET_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_linked_reset.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/linked-reset-reference"
    "$out/linked-reset-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_JOIN_RAW_PHASE_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_join_raw_phase.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/join-raw-phase-reference"
    "$out/join-raw-phase-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_UNJOIN_FILTER_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_unjoin_filter.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/unjoin-filter-reference"
    "$out/unjoin-filter-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_FILTER_ENABLE_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_filter_enable.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/filter-enable-reference"
    "$out/filter-enable-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_LINK_INVERSE_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_link_inverse.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/link-inverse-reference"
    "$out/link-inverse-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_LINK_FILTER_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_link_filter.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/link-filter-reference"
    "$out/link-filter-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_LINK_RESET_REPLAY_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_link_reset_replay.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/link-reset-replay-reference"
    "$out/link-reset-replay-reference" --regression
    "$CC" $flags -std=c11 -DPOKEY_LINK_DELAYED_RESET_REFERENCE -I"$RMT_POKEY_REFERENCE_DIR" tests/test_atari8_pokey_link_delayed_reset.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c -lm -o "$out/link-delayed-reset-reference"
    "$out/link-delayed-reset-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_low_pending_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/low-pending-reference"
    "$out/low-pending-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_transition_deadlines_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/transition-deadlines-reference"
    "$out/transition-deadlines-reference" --regression
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_clock_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/reference"
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_slow_unjoin_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/slow-unjoin-reference"
    "$out/slow-unjoin-reference" --regression
    if [ "${RMT_POKEY_SLOW_UNJOIN_DIAGNOSTIC:-0}" = 1 ]; then
        "$out/slow-unjoin-reference" --diagnostic
    fi
    "$out/reference" --captured-audf
    "$out/reference" --mux-filter
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_linked_pulse_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/linked-pulse-reference"
    "$out/linked-pulse-reference"
    "$out/linked-pulse-reference" --joined-filter1-test
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_joined_source_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/joined-source-reference"
    "$out/joined-source-reference"
    "$out/joined-source-reference" --minimum-stimer-test
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_linked_stimer_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/linked-stimer-reference"
    "$out/linked-stimer-reference"
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_linked_terminal_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/linked-terminal-reference"
    "$out/linked-terminal-reference"
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_linked_capture_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/linked-capture-reference"
    "$out/linked-capture-reference"
    "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_clock_return_reference.c \
        "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
        -lm -o "$out/clock-return-reference"
    "$out/clock-return-reference" --strict
    if [ "${RMT_POKEY_CLOCK_STIMER_REFERENCE:-0}" = 1 ]; then
        "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_clock_stimer_reference.c \
            "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
            -lm -o "$out/clock-stimer-reference"
        "$out/clock-stimer-reference" --strict
    fi
    if [ "${RMT_POKEY_LONG_RETURN:-0}" = 1 ]; then
        "$out/clock-return-reference" --extended
        "$CC" $flags -std=c11 -I"$RMT_POKEY_REFERENCE_DIR" tests/probe_atari8_pokey_clock_return_tail_reference.c \
            "$RMT_POKEY_REFERENCE_DIR/c012294.c" src/decoders/retro/atari8/atari8_pokey.c \
            -lm -o "$out/clock-return-tail-reference"
        "$out/clock-return-tail-reference"
    fi
fi
printf '%s\n' 'PASS: focused POKEY clock-boundary regression suite'
