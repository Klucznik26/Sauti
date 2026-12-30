#!/bin/sh
# Full bounded v2 map/metadata lifecycle; v1 compatibility, not chip oracle.
set -eu
cd "$(dirname "$0")/.."
CC=${CC:-cc}
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
export ASAN_OPTIONS
out=${ATARI8_RMT_V2_OUT:-build/rmt-v2-regression}
mkdir -p "$out"
flags="-std=c99 -pedantic -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
sources="src/decoders/retro/atari8/atari8_rmt.c
src/decoders/retro/atari8/atari8_rmt_voice.c
src/decoders/retro/atari8/atari8_rmt_cycle.c
src/decoders/retro/atari8/atari8_rmt_player.c
src/decoders/retro/atari8/atari8_rmt_stream.c
src/decoders/retro/atari8/atari8_core.c
src/decoders/retro/atari8/atari8_pokey.c
src/decoders/retro/atari8/atari8_pcm.c
src/decoders/retro/atari8/maktabasauti_rmt.c
src/maktabasauti/mks_alloc.c
src/maktabasauti/mks_pcm.c
src/maktabasauti/mks_reader.c
src/maktabasauti/mks_io.c
src/maktabasauti/mks_core.c
src/maktabasauti/mks_nolegacy.c
src/maktabasauti/mks_registry.c
src/maktabasauti/mks_decoder.c"
for backend in portable nasm; do
    set --
    if [ "$backend" = nasm ]; then
        case "${PORTABLE:-0}:$(uname -m)" in
            0:x86_64) ;;
            *) continue ;;
        esac
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_pokey_dac.asm -o "$out/dac.o"
        "${NASM:-nasm}" -f elf64 src/decoders/retro/atari8/sauti_rmt_row.asm -o "$out/row.o"
        set -- -DSAUTI_POKEY_DAC_EXTERNAL -DSAUTI_RMT_ROW_EXTERNAL "$out/dac.o" "$out/row.o"
    fi
    # Fixed compiler flags/source list intentionally split; paths stay quoted.
    "$CC" $flags "$@" -Iinclude -Isrc/maktabasauti \
        tests/test_maktabasauti_rmt_v2_extensions.c $sources -lm -o "$out/$backend-extensions"
    "$out/$backend-extensions"
    "$CC" $flags "$@" -Iinclude -Isrc/maktabasauti \
        tests/test_maktabasauti_rmt_v2_map.c $sources -lm -o "$out/$backend"
    if "$out/$backend" > "$out/$backend.stdout" 2> "$out/$backend.stderr"; then
        printf '%s\n' 0 > "$out/$backend.exit"
    else
        status=$?
        printf '%s\n' "$status" > "$out/$backend.exit"
        cat "$out/$backend.stderr" >&2
        exit "$status"
    fi
    "$CC" $flags "$@" -Iinclude -Isrc/maktabasauti \
        tests/test_atari8_rmt_v2_resources.c $sources -lm -o "$out/$backend-resources"
    if "$out/$backend-resources" > "$out/$backend-resources.stdout" 2> "$out/$backend-resources.stderr"; then
        printf '%s\n' 0 > "$out/$backend-resources.exit"
    else
        status=$?
        printf '%s\n' "$status" > "$out/$backend-resources.exit"
        cat "$out/$backend-resources.stderr" >&2
        exit "$status"
    fi
    if [ "$backend" = nasm ]; then
        cmp "$out/portable.stdout" "$out/nasm.stdout"
        cmp "$out/portable-resources.stdout" "$out/nasm-resources.stdout"
        printf '%s\n' 'PASS: RMT v2 map PCM fingerprints match in NASM and portable builds'
    fi
done
tail -1 "$out/portable.stdout"
tail -1 "$out/portable-resources.stdout"
if [ -n "${RMT_V2_ASAP_DIR:-}" ]; then
    reference_root=$(mktemp -d "$out/reference-XXXXXX")
    "${PYTHON:-python3}" tests/probe_atari8_rmt_v2_map_reference.py \
        "$RMT_V2_ASAP_DIR" "$reference_root/results"
fi
