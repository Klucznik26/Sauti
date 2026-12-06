#!/usr/bin/env python3
"""EP CRC compared with arbitrary-precision GF(2) polynomial long division.

Exponents are transcribed from ISO 14496-3:2001 1.8.4.5, independently of
native hexadecimal taps. Cor.1:2002 corrects CRC5 and inverts wire CRC bits. These are CRC primitive tests, not EP frame conformance.
"""
import argparse
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT

EXPONENTS = {
    1: (1, 0), 2: (2, 1, 0), 3: (3, 1, 0), 4: (4, 3, 2, 0),
    5: (5, 4, 2, 0), 6: (6, 5, 3, 2, 1, 0), 7: (7, 6, 2, 0),
    8: (8, 2, 1, 0), 9: (9, 8, 5, 2, 1, 0), 10: (10, 9, 5, 4, 1, 0),
    11: (11, 10, 4, 3, 1, 0), 12: (12, 11, 3, 2, 1, 0),
    13: (13, 12, 7, 6, 5, 4, 2, 0), 14: (14, 13, 5, 3, 2, 0),
    15: (15, 14, 11, 10, 7, 6, 2, 0), 16: (16, 12, 5, 0),
    24: (24, 23, 6, 5, 1, 0), 32: (32, 26, 23, 22, 16, 12, 11, 10, 8, 7, 5, 4, 2, 1, 0),
}


def remainder(message, width):
    if not width:
        return 0
    polynomial = sum(1 << exponent for exponent in EXPONENTS[width])
    dividend = message << width
    while dividend.bit_length() > width:
        dividend ^= polynomial << (dividend.bit_length() - width - 1)
    return dividend


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_crc_cases')
    a = p.parse_args();rng = random.Random(1449632001)
    assert remainder(int.from_bytes(b'123456789', 'big'), 8) == 0xf4
    assert remainder(int.from_bytes(b'123456789', 'big'), 16) == 0x31c3
    count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-ep-crc-') as name:
        path = Path(name) / 'vectors.bin'
        with path.open('wb') as f:
            def case(width, message, length, offset):
                nonlocal count
                crc = remainder(message, width)
                suffix = rng.randrange(8)
                total = offset + length + width + suffix
                prefix = rng.getrandbits(offset)
                value = (((prefix << length | message) << width | (crc ^ ((1 << width) - 1))) << suffix) | rng.getrandbits(suffix)
                value <<= -total % 8
                data = value.to_bytes((total + 7) // 8, 'big')
                f.write(struct.pack('>IIIIII', width, offset, length, total, crc, len(data)));f.write(data);count += 1
            for width in (0, *EXPONENTS):
                for length in range(8):
                    for message in range(1 << length):
                        for offset in (0, 7):
                            case(width, message, length, offset)
                for offset in range(8):
                    for length in (0, 1, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257, 1023, 2047, 4096, 65536):
                        message = 0 if offset % 3 == 0 else (1 << length) - 1 if offset % 3 == 1 else rng.getrandbits(length)
                        case(width, message, length, offset)
                for offset in range(8):
                    case(width, int.from_bytes(b'123456789', 'big'), 72, offset)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=120)
        assert result.returncode == 0, result.stdout.decode(errors='replace') + result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP CRC oracle: {count} vectors, all 19 widths and eight bit offsets, max 65536 payload bits')


if __name__ == '__main__':
    main()
