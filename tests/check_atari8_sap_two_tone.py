#!/usr/bin/env python3
"""Exercise fast timer 1 resync against the external SAP gate probe."""
import argparse
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from probe_atari8_sap_gate_corpus import classify


def fixture(ctl, fast, slow, stimer):
    code = bytearray()
    for reg, value in [(8, ctl), (1, 0xaf), (3, 0xa6), (0, fast), (2, slow), (15, 0x8b)]:
        code.extend((0xa9, value, 0x8d, reg, 0xd2))
    if stimer:
        code.extend((0xa9, 0, 0x8d, 9, 0xd2))
    code.extend((0x60, 0x60))
    player = 0x1fff + len(code)
    head = f'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER {player:04X}\r\n'
    return head.encode() + b'\xff\xff' + struct.pack('<HH', 0x2000, player) + code


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / 'two-tone.sap'
        cases = itertools.product((0x40, 0x41), range(32), (0, 1, 2, 5), (False, True))
        for index, case in enumerate(cases, 1):
            path.write_bytes(fixture(*case))
            result = subprocess.run([args.probe.resolve(), path, '1', 'standard', '0'],
                                    stdout=subprocess.PIPE, text=True)
            chips = [json.loads(line) for line in result.stdout.splitlines()]
            if classify(result.returncode, chips) != 'match' or len(chips) != 1:
                raise RuntimeError(f'two-tone case {case} failed: {result.returncode} {chips}')
        print(f'PASS: {index} SAP B two-tone timer combinations')


if __name__ == '__main__':
    main()
