#!/bin/sh
# Plays tests/data/atari8/POKEY_1999.mpd to its natural end and compares it with the recorded result (see README.md there).
# Usage: run_atari8_mpd_file_test.sh PLAYER
set -eu
cd "$(dirname "$0")/.."
file=tests/data/atari8/POKEY_1999.mpd
want_file=dd431fb62220a6a2454527e3f6acaa96cfb16df1a1fe240bfbea0d39c2aacb45
want_pcm=86e41933e251929137f02c309ce4aeb3dd24f43ff4806f17c6a32afa12a51060
want_info='codec=mpd rate=48000 channels=1 frames=20100818 peak=28802 end=MAKTABASAUTI_EOF'
work=$(mktemp -d "${TMPDIR:-/tmp}/sauti-mpd.XXXXXX"); trap 'rm -r "$work"' EXIT
check() { [ "$2" = "$3" ] || { printf 'FAIL: POKEY_1999.mpd %s\n  expected %s\n  got      %s\n' "$1" "$2" "$3"; exit 1; }; }
check 'file SHA-256' "$want_file" "$(sha256sum < "$file" | cut -d' ' -f1)"
{ "$1" "$file" 2> "$work/info" || echo failed > "$work/failed"; } | sha256sum | cut -d' ' -f1 > "$work/pcm"
[ ! -e "$work/failed" ] || { echo 'FAIL: POKEY_1999.mpd player error'; cat "$work/info"; exit 1; }
check 'stream' "$want_info" "$(cat "$work/info")"
check 'PCM SHA-256' "$want_pcm" "$(cat "$work/pcm")"
echo 'PASS: POKEY_1999.mpd: file, 20100818 frames to the natural end, exact PCM'
