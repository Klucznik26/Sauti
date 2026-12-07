#!/usr/bin/env python3
"""Optional compatibility check against a local dmsc/lzss-sap compressor.

Generates canonical synthetic register dumps; no music or reference code is
bundled. The decoder executable is built from test_atari8_lzss16.c.
"""
import argparse
from pathlib import Path
import random
import subprocess
import tempfile


def registers(count, pattern):
    rng = random.Random(0x504f4b45 + pattern)
    result = bytearray()
    for frame in range(count):
        for reg in range(9):
            if pattern == 0:
                value = reg * 7
            elif pattern == 1:
                value = (frame % (reg + 2)) * 13 + reg
            elif pattern == 2:
                value = (frame // (reg * 31 + 1)) + reg
            elif pattern == 3:
                value = rng.randrange(256)
            else:
                value = frame % 256 if reg == 0 else (reg * 19 if frame < 300 else rng.randrange(256))
            # lzss-sap canonicalizes AUDC. Use volume-only values which are
            # already canonical so the compressor must preserve every byte.
            if reg & 1:
                volume = value & 15
                value = (0x10 | volume) if volume else 0
            result.append(value & 255)
    return bytes(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('encoder', type=Path)
    parser.add_argument('decoder_test', type=Path)
    args = parser.parse_args()
    encoder, decoder = args.encoder.resolve(), args.decoder_test.resolve()
    cases = 0
    with tempfile.TemporaryDirectory(prefix='sauti-lzss16-oracle-') as name:
        root = Path(name)
        for bits, flag in ((8, '-8'), (12, '-2'), (16, '-6')):
            for legacy in (False, True):
                for count in (1, 2, 9, 257, 800):
                    for pattern in range(5):
                        raw, sap, packed = (root / leaf for leaf in ('registers.raw', 'source.sapr', 'song.lz16'))
                        data = registers(count, pattern)
                        raw.write_bytes(data)
                        sap.write_bytes(b'SAP\r\nTYPE R\r\n\r\n' + data)
                        for exact in (False, True):
                            command_encoder = [encoder, flag, '-q'] + (['-x'] if legacy else []) + (['-e'] if exact else []) + [sap, packed]
                            command_decoder = [decoder, packed, raw, bits, 'legacy' if legacy else 'current'] + (['exact'] if exact else [])
                            for command in (command_encoder, command_decoder):
                                result = subprocess.run([str(x) for x in command], capture_output=True, text=True)
                                if result.returncode:
                                    raise SystemExit(f'bits={bits} legacy={legacy} exact={exact} count={count} pattern={pattern}: {result.stderr}')
                            cases += 1
    print(f'PASS: {cases} current/legacy LZSS8/12/16 compressor comparisons, exact registers and EOF')


if __name__ == '__main__':
    main()
