#!/usr/bin/env python3
"""Exercise the optional external-C012294 SAP IRQ probe with own tiny guests.

The optional second probe must flip only its first CPU IRQ comparison; it
checks that a discrepancy is retained even without any reference IRQ edge.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('--cpu-negative-probe', type=Path)
    args = parser.parse_args()
    probe = args.probe.resolve(strict=True)
    count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-irq-observer-') as name:
        out = Path(name)

        def guest(label, code, kind='D'):
            code = bytes(code)
            if kind == 'D':
                address = 0x2000 + len(code)
                code += bytes((0x4c, address & 255, address >> 8))
            header = f'SAP\r\nTYPE {kind}\r\nINIT 2000\r\n'
            if kind == 'B':
                header += 'PLAYER 2000\r\n'
            p = out / (label + '.sap')
            p.write_bytes(header.encode()+b'\xff\xff'+struct.pack('<HH', 0x2000, 0x2000+len(code)-1)+code)
            return p

        active = guest('active', [0x78, 0xa9, 0, 0x8d, 14, 0xd2, 0x8d, 15, 0xd2]
                       + [0xea]*40 + [0xa9, 0x40, 0x8d, 8, 0xd2, 0xa9, 31, 0x8d, 0, 0xd2,
                          0xa9, 0xaf, 0x8d, 1, 0xd2, 0xa9, 3, 0x8d, 15, 0xd2,
                          0xa9, 0, 0x8d, 9, 0xd2, 0xa9, 1, 0x8d, 14, 0xd2])
        inactive = guest('inactive', [0x78, 0xa9, 0, 0x8d, 14, 0xd2, 0xa9, 0x28, 0x8d, 8, 0xd2,
                         0xa9, 255, 0x8d, 4, 0xd2, 0x8d, 6, 0xd2, 0xa9, 3, 0x8d, 15, 0xd2,
                         0xa9, 0, 0x8d, 9, 0xd2, 0xa9, 4, 0x8d, 14, 0xd2])
        os_baseline = guest('os-baseline', [0x78, 0xa9, 0, 0x8d, 14, 0xd2,
                            0x8d, 8, 0xd2, 0xa9, 7, 0x8d, 0, 0xd2,
                            0xa9, 0, 0x8d, 9, 0xd2, 0xa9, 1, 0x8d, 14, 0xd2])
        silent = guest('silent', [0x78])
        other_type = guest('other-type', [0x60], 'B')
        external_irq = guest('external-irq', [0x78, 0xa9, 0x80, 0x8d, 14, 0xd2])

        def run(binary, command, expected):
            nonlocal count
            result = subprocess.run([str(binary), *map(str, command)], capture_output=True, text=True, timeout=30)
            assert result.returncode in ((expected,) if isinstance(expected, int) else expected), (command, result.returncode, result.stdout, result.stderr)
            assert 'runtime error:' not in result.stderr and 'AddressSanitizer' not in result.stderr, result.stderr
            count += 1
            return result

        r = run(probe, [active, 1, 'physical'], 0)
        row = json.loads(r.stdout)
        assert row['reference_irq_observed'] and row['native_irq_observed']
        assert row['status_bad'] == row['pad_bad'] == row['cpu_bad'] == 0 and row['checks'] > 0
        r = run(probe, [inactive, 1, 'physical'], 2)
        row = json.loads(r.stdout)
        assert not row['reference_irq_observed'] and not row['native_irq_observed']
        assert row['checks'] > 0 and row['enabled_timer_mask'] == 4
        assert row['status_bad'] == row['pad_bad'] == row['cpu_bad'] == 0
        # This guest inherits OS SKCTL=3. Raw power-on SKCTL=0 would stop
        # the reference's slow clock and hide a real reference IRQ forever.
        # Unspecified cold divider phase can still give verdict 1 here;
        # this case checks register initialization, not phase conformance.
        r = run(probe, [os_baseline, 1, 'physical'], (0, 1))
        row = json.loads(r.stdout)
        assert row['reference_irq_observed'] and row['native_irq_observed']
        for command in ([], [active, 0, 'physical'], [active, -1, 'physical'],
                        [active, 100001, 'physical'], [active, 'x', 'physical'],
                        [active, 1, 'unknown'], [silent, 1, 'physical'],
                        [other_type, 1, 'physical'], [external_irq, 1, 'physical']):
            assert not run(probe, command, 2).stdout
        if args.cpu_negative_probe:
            r = run(args.cpu_negative_probe.resolve(strict=True), [inactive, 1, 'physical'], 1)
            row = json.loads(r.stdout)
            assert not row['reference_irq_observed'] and not row['native_irq_observed']
            assert row['status_bad'] == row['pad_bad'] == 0 and row['cpu_bad'] == 1
    print(f'PASS: SAP IRQ observer: {count} active/inactive/invalid cases; inactive summaries retained, differences precede missing-edge refusal')


if __name__ == '__main__':
    main()
