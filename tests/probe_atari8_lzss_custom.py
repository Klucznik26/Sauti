#!/usr/bin/env python3
"""Check every reversible custom bit layout against pinned lzss-sap output.

No external code/music bundled. SDK PCM uses uncompressed canonical rows
through Sauti SAP-R, not an independent analog POKEY waveform renderer.
"""
import argparse
from pathlib import Path
import random
import re
import subprocess
import tempfile
from probe_atari8_lzss16 import registers


def periodic_window(count):
    rng = random.Random(0x4096504f)
    rows = bytearray()
    for _ in range(4096):
        for reg in range(9):
            value = rng.randrange(256)
            if reg & 1:
                value = (0x10 | (value & 15)) if value & 15 else 0
            rows.append(value)
    return bytes((rows*((count+4095)//4096))[:count*9])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('encoder', type=Path)
    parser.add_argument('native', type=Path)
    parser.add_argument('--stream-test', type=Path)
    args = parser.parse_args()
    cases = pcm = layouts = pcm_frames = 0
    specs = []
    for offset in range(13):
        for length in range(2, 17):
            total = offset+length
            if total > 16 or (8 < total <= 12 and offset > 8):
                continue
            layouts += 1
            for minimum in range(1, 17):
                specs.append((offset, length, minimum, 33, 2, minimum == 1))
    specs += [(0, 16, 16, 257, 0, True), (12, 4, 2, 4300, 5, True),
              (9, 4, 1, 800, 1, True), (8, 3, 2, 257, 3, True),
              (6, 2, 16, 800, 0, True), (2, 7, 2, 800, 1, True),
              (0, 12, 2, 800, 0, True), (4, 4, 2, 800, 1, True)]
    with tempfile.TemporaryDirectory(prefix='sauti-lzss-custom-') as name:
        root = Path(name); raw = root/'registers.raw'; sap = root/'registers.sapr'; packed = root/'music.lzss'
        for offset, length, minimum, count, pattern, check_pcm in specs:
            data = periodic_window(count) if pattern == 5 else registers(count, pattern)
            assert len(data) == count*9
            raw.write_bytes(data); sap.write_bytes(b'SAP\r\nTYPE R\r\n\r\n'+data)
            for legacy in (False, True):
                for exact in (False, True):
                    context = f'off={offset} len={length} min={minimum} rows={count} pattern={pattern} legacy={legacy} exact={exact}'
                    commands = [[str(args.encoder.resolve()), '-q', '-o', str(offset), '-l', str(length), '-m', str(minimum)]+
                                (['-x'] if legacy else [])+(['-e'] if exact else [])+[str(sap), str(packed)],
                                [str(args.native.resolve()), str(packed), str(raw), str(offset), str(length), str(minimum),
                                 'legacy' if legacy else 'current', 'exact' if exact else 'normal']]
                    for command in commands:
                        result = subprocess.run(command, capture_output=True, text=True)
                        if result.returncode:
                            raise SystemExit(f'{context}:\n{result.stdout}{result.stderr}')
                    evidence = re.findall(r'PASS: custom registers offset=(\d+) length=(\d+) minimum=(\d+) legacy=(\d+) exact=(\d+) frames=(\d+)', result.stdout)
                    if [tuple(map(int, row)) for row in evidence] != [(offset, length, minimum, int(legacy), int(exact), count)]:
                        raise SystemExit(f'Missing complete register evidence: {context}: {result.stdout}')
                    if pattern == 2:
                        # Two nonconstant channels: a literal-only file would
                        # have 82 bytes (current) or 83 (legacy). Every layout
                        # must exercise actual matches, not just literals.
                        if packed.stat().st_size >= (83 if legacy else 82):
                            raise SystemExit(f'No compressed match evidence: {context}')
                    cases += 1
                    if args.stream_test and check_pcm:
                        command = [str(args.stream_test.resolve()), str(packed), str(raw), str(offset), str(length), str(minimum),
                                   'legacy' if legacy else 'current', 'exact' if exact else 'normal']
                        result = subprocess.run(command, capture_output=True, text=True)
                        if result.returncode:
                            raise SystemExit(f'SDK {context}:\n{result.stdout}{result.stderr}')
                        evidence = re.findall(r'PASS: custom SDK offset=(\d+) length=(\d+) minimum=(\d+) legacy=(\d+) rows=(\d+) clocks=(\d+) pcm=(\d+)', result.stdout)
                        if len(evidence) != 1 or tuple(map(int, evidence[0][:6])) != (offset, length, minimum, int(legacy), count, 2):
                            raise SystemExit(f'Missing complete PCM evidence: {context}: {result.stdout}')
                        pcm += 2
                        pcm_frames += int(evidence[0][6])
    print(f'PASS: custom LZSS external compressor: {layouts} layouts, {cases} exact register/EOF comparisons, '
          f'{pcm} PAL/NTSC SDK PCM/seek/rollback/WOULD_BLOCK/loop configurations, {pcm_frames} exact PCM frames; 4096-byte history, current/legacy, normal/exact tails')


if __name__ == '__main__':
    main()
