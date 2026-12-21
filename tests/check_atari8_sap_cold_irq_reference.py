#!/usr/bin/env python3
"""Compare cold and guest-initialized SAP timer IRQs using the C012294 probe.

Cold reset contracts differ and remain diagnostic. Only the programs that
explicitly hold and release Init must agree. No reference state feeds the
CPU; no timer phases or counters are injected. Keep all programs/results.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess


def store(register, value):
    return [0xa9, value, 0x8d, register, 0xd2]


def programs():
    original = [0x78, 0xa9, 0, 0x8d, 14, 0xd2, 0x8d, 8, 0xd2,
                0xa9, 7, 0x8d, 0, 0xd2, 0xa9, 0, 0x8d, 9, 0xd2,
                0xa9, 1, 0x8d, 14, 0xd2]
    # Real guest writes: IRQEN=0, SKCTL=0, 16 NOPs, SKCTL=3.
    # At least 38 clocks under Init, irrespective of read stalls.
    prelude = [0x78]+store(14, 0)+[0x8d, 15, 0xd2]+[0xea]*16+store(15, 3)
    yield 'cold-original64-t1', original, False
    yield 'guest-init-original64-t1', prelude+original, True
    yield 'duplicate-run-original64-t1', store(15, 3)+original, False
    for divisor in (0, 1):
        for channel, mask in ((0, 1), (1, 2), (3, 4)):
            for value in (0, 1, 7, 31):
                body = [0x78]+store(14, 0)+store(8, divisor)+store(channel*2, value)+store(9, 0)+store(14, mask)
                for initialized in (False, True):
                    yield f'{"init" if initialized else "cold"}-{divisor}-{channel}-{value}', (prelude if initialized else [])+body, initialized
        for low, high, link, mask in ((0, 1, 0x10, 2), (2, 3, 8, 4)):
            for value in (0, 1, 7):
                body = [0x78]+store(14, 0)+store(8, divisor|link)+store(low*2, value)+store(high*2, 0)+store(9, 0)+store(14, mask)
                for initialized in (False, True):
                    yield f'{"init" if initialized else "cold"}-linked-{divisor}-{low}-{value}', (prelude if initialized else [])+body, initialized


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path, help='probe_atari8_sap_irq_reference linked to pinned C012294')
    parser.add_argument('output', type=Path, help='new directory; retained also on failure')
    args = parser.parse_args()
    probe, output = args.probe.resolve(strict=True), args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    inputs = output/'programs'; inputs.mkdir()
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    report = {'probe': str(probe), 'probe_sha256': hashlib.sha256(probe.read_bytes()).hexdigest(),
              'checker_sha256': hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
              'profile': 'normal-push', 'scope': 'one PAL interval; controlled guest Init IRQ only, cold phase diagnostic',
              'cold_phase_accepted': False, 'rows': []}
    failed = []
    for label, body, controlled in programs():
        target = 0x2000+len(body)
        code = bytes(body+[0x4c, target&255, target>>8])
        data = b'SAP\r\nTYPE D\r\nINIT 2000\r\n\xff\xff'+struct.pack('<HH', 0x2000, 0x2000+len(code)-1)+code
        path = inputs/(label+'.sap'); path.write_bytes(data)
        command = [str(probe), str(path), '1', 'normal-push']
        result = subprocess.run(command, env=env, capture_output=True, text=True)
        (output/(label+'.stdout')).write_text(result.stdout)
        (output/(label+'.stderr')).write_text(result.stderr)
        row = {'label': label, 'guest_init': controlled, 'command': command,
               'program_sha256': hashlib.sha256(data).hexdigest(), 'exit': result.returncode,
               'stdout_sha256': hashlib.sha256(result.stdout.encode()).hexdigest(),
               'stderr_sha256': hashlib.sha256(result.stderr.encode()).hexdigest()}
        try:
            parsed = json.loads(result.stdout)
            row['result'] = parsed
            meaningful = parsed['checks'] > 0 and parsed['enabled_timer_mask'] > 0 and parsed['first_stimer'] > 0 and parsed['reference_irq_observed'] and parsed['native_irq_observed']
            valid = meaningful and not result.stderr and result.returncode in ((0,) if controlled else (0, 1))
            if controlled:
                valid = valid and all(parsed[key] == 0 for key in ('status_bad', 'pad_bad', 'cpu_bad', 'first_bad'))
        except (ValueError, KeyError, TypeError):
            valid = False
        row['qualified_pass'] = valid if controlled else None
        row['diagnostic_valid'] = valid
        report['rows'].append(row)
        if not valid:
            failed.append(label)
        # A failed comparison or malformed output never loses its receipt.
        (output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    report.update(controlled_cases=sum(row['guest_init'] for row in report['rows']),
                  cold_cases=sum(not row['guest_init'] for row in report['rows']), failures=failed)
    (output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if failed:
        raise SystemExit('FAIL: '+', '.join(failed))
    print(f'PASS: {report["controlled_cases"]} guest-Init IRQ cases; {report["cold_cases"]} cold diagnostics retained, not phase acceptance')


if __name__ == '__main__':
    main()
