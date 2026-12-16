#!/usr/bin/env python3
"""Compare independently generated NOP-padded VGZ with plain VGM via SDK.

Uses Python gzip, no decoder helpers or external music. The supplied host
probe checks owned PCM, finite/infinite loops, reset, seek and GD3 tags.
"""
import argparse
import gzip
from pathlib import Path
import struct
import subprocess
import tempfile


def image(version, dual, nop):
    header = bytearray(256)
    header[:4] = b'Vgm '
    struct.pack_into('<I', header, 8, version)
    struct.pack_into('<I', header, 0x34, 256-0x34)
    struct.pack_into('<I', header, 0xb0, 1773447 | (0x40000000 if dual else 0))
    body = bytearray()

    def emit(command):
        if nop:
            body.extend(bytes(3))
        body.extend(command)

    emit(bytes([0xbb, 0, 71]))
    emit(bytes([0xbb, 1, 0xaf]))
    if dual:
        emit(bytes([0xbb, 0x80, 95]))
        emit(bytes([0xbb, 0x81, 0xa9]))
    loop = 256+len(body)  # Deliberately points at NOP in the padded image.
    emit(bytes([0x61, 17, 0]))
    emit(bytes([0xbb, 1, 0x1f]))
    emit(bytes([0x63]))
    emit(bytes([0x66]))
    result = header+body
    struct.pack_into('<I', result, 0x1c, loop-0x1c)
    struct.pack_into('<I', result, 0x18, 899)
    struct.pack_into('<I', result, 0x20, 899)
    gd3 = len(result)
    text = ('NOP VGM test'+'\0'*11).encode('utf-16le')
    result.extend(b'Gd3 '+struct.pack('<II', 0x100, len(text))+text)
    struct.pack_into('<I', result, 0x14, gd3-0x14)
    struct.pack_into('<I', result, 4, len(result)-4)
    return bytes(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('host', type=Path)
    args = parser.parse_args()
    count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-vgm-nop-') as name:
        root = Path(name)
        for version in (0x161, 0x170, 0x171):
            for dual in (False, True):
                plain, padded = image(version, dual, False), image(version, dual, True)
                original = root/'plain.vgm'
                original.write_bytes(plain)
                variants = [gzip.compress(padded, compresslevel=level, mtime=0) for level in (0, 6, 9)]
                # A NOP-only prefix ends the first member; command parsing
                # must continue in the expanded stream without adding time.
                variants.append(gzip.compress(padded[:259], mtime=0)+gzip.compress(padded[259:], mtime=0))
                for data in variants:
                    assert gzip.decompress(data) == padded
                    compressed = root/'padded.vgz'
                    compressed.write_bytes(data)
                    subprocess.run([str(args.host.resolve()), str(compressed), str(original)], check=True,
                                   stdout=subprocess.DEVNULL)
                    count += 1
    print(f'PASS: {count} NOP-padded VGZ/plain SDK comparisons, three versions, mono/dual, '
          'stored/compressed/multimember input, finite/infinite loops, GD3, reset/seek/EOF')


if __name__ == '__main__':
    main()
