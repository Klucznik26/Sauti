#!/usr/bin/env python3
"""Exact PAL dispatch clocks against frozen original-ASAP store observations.

Offsets are relative to the end of PlaySong INIT, with no fitted shifts.
Independent real mono/stereo speed1..4 captures and seven CPU store forms
establish that both models count a write at the completed bus cycle.
"""
from pathlib import Path
import subprocess
import sys
import tempfile

MONO = (38, 42, 54, 58, 70, 74, 86, 90, 94)
STEREO = (38, 42, 54, 58, 70, 74, 86, 90, 102, 106, 127, 131, 143, 147, 159, 163, 169, 173)
STEREO_REGISTERS = (9, 0, 10, 1, 11, 2, 12, 3, 13, 4, 14, 5, 15, 6, 16, 7, 17, 8)


def main():
    if len(sys.argv) != 4:
        raise SystemExit('usage: test_atari8_rmt_write_cycles.py TRACE MONO.rmt STEREO.rmt')
    trace = Path(sys.argv[1]).resolve()
    cases = writes = 0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-write-cycle-') as name:
        module = Path(name) / 'fixture.rmt'
        for channels, path in zip((4, 8), sys.argv[2:]):
            data = bytearray(Path(path).read_bytes())
            if data[6:10] != b'RMT' + str(channels).encode():
                raise ValueError('unexpected fixture channel layout')
            for speed in range(1, 5):
                data[12] = speed
                module.write_bytes(data)
                proc = subprocess.run([str(trace), str(module), '2', '--timed-writes'],
                                      capture_output=True, text=True, check=True)
                actual = [(int(t), int(a, 16)) for t, a, _ in
                          (line.split() for line in proc.stdout.splitlines())]
                clocks = STEREO if channels == 8 else MONO
                registers = STEREO_REGISTERS if channels == 8 else range(9)
                expected = [(call * (35568 // speed) + clock, 0xd200 + reg // 9 * 16 + reg % 9)
                            for call in range(2) for clock, reg in zip(clocks, registers)]
                if actual != expected:
                    raise AssertionError(f'channels={channels} speed={speed}: actual {actual[:3]}, '
                                         f'expected {expected[:3]}; complete ordered trace differs')
                cases += 1
                writes += len(actual)
    print(f'PASS: original-ASAP RMT write clocks: {cases} PAL mono/stereo speed1..4 cases, '
          f'{writes} writes, two complete calls, exact addresses/order/timestamps without alignment')


if __name__ == '__main__':
    main()
