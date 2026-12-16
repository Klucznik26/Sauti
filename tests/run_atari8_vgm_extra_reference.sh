#!/bin/sh
# External test-only libvgm source; see generate_vgm_extra_reference.py.
set -eu
cd "$(dirname "$0")/.."
: "${VGM_LIBVGM_SOURCE_FILE:?Set to separately obtained pinned player/vgmplayer.cpp}"
out=${ATARI8_VGM_EXTRA_REF_OUT:-build/vgm-extra-reference}
mkdir -p "$out"
"${PYTHON:-python3}" tests/generate_vgm_extra_reference.py "$VGM_LIBVGM_SOURCE_FILE" "$out/libvgm-observer.cpp"
flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -no-pie"
"${CXX:-c++}" -std=c++11 -Wall -Wextra -Werror $flags -c "$out/libvgm-observer.cpp" -o "$out/libvgm-observer.o"
for name in vgm core pokey pcm; do
    "${CC:-cc}" -std=c99 -pedantic -Wall -Wextra -Werror $flags -c "src/decoders/retro/atari8/atari8_$name.c" -o "$out/$name.o"
done
"${CC:-cc}" -std=c99 -pedantic -Wall -Wextra -Werror $flags -DVGM_LIBVGM_REFERENCE -c tests/test_atari8_vgm_extra.c -o "$out/test.o"
"${CXX:-c++}" $flags "$out/test.o" "$out/libvgm-observer.o" "$out/vgm.o" "$out/core.o" "$out/pokey.o" "$out/pcm.o" -lm -o "$out/compare"
ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=1} "$out/compare" --metadata-only
