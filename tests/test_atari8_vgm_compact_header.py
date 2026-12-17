#!/usr/bin/env python3
"""Check compact VGM/VGZ headers against an independent full-header image.

The wire fixture supplies loops and GD3. Moving its body changes only
relative pointers; no decoder or shared renderer is used to normalize it.
"""
import argparse
import gzip
from pathlib import Path
import struct
import subprocess
import tempfile
from test_atari8_vgm_nop_vgz import image


def compact(plain, start):
    result = bytearray(plain[:start]+plain[256:])
    delta = 256-start
    for offset in (0x14, 0x1c):
        value = struct.unpack_from('<I', plain, offset)[0]
        if value:
            struct.pack_into('<I', result, offset, value-delta)
    struct.pack_into('<I', result, 0x34, start-0x34)
    struct.pack_into('<I', result, 4, len(result)-4)
    return bytes(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('host', type=Path)
    args = parser.parse_args()
    count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-vgm-compact-') as name:
        root = Path(name)
        for version in (0x161, 0x170, 0x171):
            for dual in (False, True):
                plain = image(version, dual, False)
                original = root/'full.vgm'
                original.write_bytes(plain)
                for start in (0xb3, 0xb4, 0xb7, 0xbf, 0xc3, 0xe3):
                    if dual and start == 0xb3:
                        continue  # Bit 30 of the clock needs its fourth byte.
                    wire = compact(plain, start)
                    variants = [wire]+[gzip.compress(wire, compresslevel=level, mtime=0) for level in (0, 6, 9)]
                    variants.append(gzip.compress(wire[:start], mtime=0)+gzip.compress(wire[start:], mtime=0))
                    for i, data in enumerate(variants):
                        target = root/('compact.vgm' if i == 0 else 'compact.vgz')
                        target.write_bytes(data)
                        if i:
                            assert gzip.decompress(data) == wire
                        subprocess.run([str(args.host.resolve()), str(target), str(original)], check=True,
                                       stdout=subprocess.DEVNULL)
                        count += 1
    print(f'PASS: {count} compact/full SDK header comparisons: three versions, mono/dual, '
          'raw/stored/compressed/multimember input, loop/GD3 pointers, owned PCM, reset/seek/EOF')


if __name__ == '__main__':
    main()
