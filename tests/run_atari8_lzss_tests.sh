#!/bin/sh
# Explicit current LZSS16 profile and shared SAP-R playback controls.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1}
export ASAN_OPTIONS
out=${ATARI8_LZSS_OUT:-build/lzss-regression}
mkdir -p "$out"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    tests/test_atari8_lzss16.c \
    src/decoders/retro/atari8/atari8_lzss16.c src/decoders/retro/atari8/atari8_lzss_pull.c \
    src/decoders/retro/atari8/atari8_sapr.c \
    src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/lzss16"
"$out/lzss16"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_lzss_pokey.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_lzss_pokey.c \
    src/decoders/retro/atari8/maktabasauti_sap.c \
    src/decoders/retro/atari8/atari8_lzss16.c src/decoders/retro/atari8/atari8_lzss_pull.c \
    src/decoders/retro/atari8/atari8_sap_stream.c \
    src/decoders/retro/atari8/atari8_sapb_stream.c \
    src/decoders/retro/atari8/atari8_sapb.c \
    src/decoders/retro/atari8/atari8_sapr.c \
    src/decoders/retro/atari8/atari8_machine.c \
    src/decoders/retro/atari8/atari8_cpu.c \
    src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/host"
"$CC" -std=c99 -pedantic -Wall -Wextra -Werror -O1 -g \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie \
    -Iinclude -Isrc/maktabasauti tests/test_maktabasauti_lzss_stream.c \
    src/maktabasauti/mks_alloc.c src/maktabasauti/mks_pcm.c src/maktabasauti/mks_reader.c \
    src/maktabasauti/mks_io.c src/maktabasauti/mks_core.c src/maktabasauti/mks_nolegacy.c \
    src/maktabasauti/mks_registry.c src/maktabasauti/mks_decoder.c \
    src/decoders/retro/atari8/maktabasauti_lzss_pokey.c \
    src/decoders/retro/atari8/maktabasauti_sap.c \
    src/decoders/retro/atari8/maktabasauti_lzss_stream.c src/decoders/retro/atari8/atari8_lzss16.c src/decoders/retro/atari8/atari8_lzss_pull.c \
    src/decoders/retro/atari8/atari8_sap_stream.c \
    src/decoders/retro/atari8/atari8_sapb_stream.c \
    src/decoders/retro/atari8/atari8_sapb.c \
    src/decoders/retro/atari8/atari8_sapr.c \
    src/decoders/retro/atari8/atari8_machine.c \
    src/decoders/retro/atari8/atari8_cpu.c \
    src/decoders/retro/atari8/atari8_core.c \
    src/decoders/retro/atari8/atari8_pokey.c \
    src/decoders/retro/atari8/atari8_pcm.c -lm -o "$out/stream"
"$out/host"
"$out/stream"
sh tests/run_atari8_lzss_custom_tests.sh
if [ -n "${LZSS_SAP_ENCODER:-}" ]; then
    "${PYTHON:-python3}" tests/probe_atari8_lzss16.py "$LZSS_SAP_ENCODER" "$out/lzss16" --stream-test "$out/stream"
fi
if [ -n "${LZSS_VUPLAYER_DIR:-}" ]; then
    "${PYTHON:-python3}" -I tests/probe_atari8_lzss_vuplayer.py "$out/lzss16" "$LZSS_VUPLAYER_DIR"
fi
if [ -n "${LZSS_ORIGINAL_SOURCE_DIR:-}" ]; then
    : "${LZSS_SAP_ENCODER:?original 6502 comparison requires the external compressor}"
    original_player_root=$(mktemp -d "$out/original-player-XXXXXX")
    set --
    if [ -n "${LZSS_ORIGINAL_ASAP_DIR:-}" ]; then
        set -- --asap "$LZSS_ORIGINAL_ASAP_DIR"
    fi
    "${PYTHON:-python3}" tests/probe_atari8_lzss_player.py \
        "$LZSS_ORIGINAL_SOURCE_DIR" "$LZSS_SAP_ENCODER" "$original_player_root/results" --mads "${MADS:-mads}" \
        --version "${LZSS_ORIGINAL_VERSION:-current}" "$@"
fi
printf '%s\n' 'PASS: self-contained LZSS POKEY regression suite'
