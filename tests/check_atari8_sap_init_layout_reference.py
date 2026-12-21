#!/usr/bin/env python3
"""Check guest-initialized SAP IRQs in NTSC and stereo against C012294.

Uses the existing external probe; does not inject counter/phase state or
feed reference IRQs into the native CPU. Programs and receipts survive
failures. This checks one interval, not PCM or an independent whole CPU.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess

from check_atari8_sap_cold_irq_reference import programs


def secondary(body):
    result = body[:]
    for i in range(len(result)-2):
        if result[i] == 0x8d and result[i+2] == 0xd2:
            assert result[i+1] < 16
            result[i+1] += 16
    return result


def fixtures():
    controlled = [(label, body) for label, body, active in programs() if active]
    assert len(controlled) == 37
    for label, body in controlled:
        mask = body[-4]
        assert body[-5:] == [0xa9, mask, 0x8d, 14, 0xd2] and mask in (1, 2, 4)
        yield 'ntsc-mono-'+label, body, True, False, [mask], 'long-init'
        for ntsc in (False, True):
            region = 'ntsc' if ntsc else 'pal'
            yield region+'-both-'+label, body+secondary(body), ntsc, True, [mask, mask], 'long-init'
            yield region+'-secondary-'+label, secondary(body), ntsc, True, [0, mask], 'long-init'
    original = controlled[0][1]
    assert original[9:25] == [0xea]*16
    for nops in (0, 1, 2, 4, 8, 15):
        body = original[:9]+[0xea]*nops+original[25:]
        for ntsc in (False, True):
            for stereo in (False, True):
                yield (f'short-{nops}-{int(ntsc)}-{int(stereo)}',
                       body+secondary(body) if stereo else body,
                       ntsc, stereo, [1, 1] if stereo else [1], 'short-init')


def valid_result(result, ntsc, masks):
    """Require meaningful, matching observations for every enabled chip."""
    if not isinstance(result, dict):
        return False
    if (result.get('clock_hz') != (1789773 if ntsc else 1773447) or
            result.get('profile') != 'normal-push' or result.get('intervals') != 1 or
            result.get('song') != 0 or result.get('cpu_irq_source_chip') != 0 or
            result.get('enabled_timer_mask') != (masks[0] | masks[-1]) or
            not result.get('reference_irq_observed') or not result.get('native_irq_observed')):
        return False
    if any(result.get(key) != 0 for key in ('status_bad', 'pad_bad', 'cpu_bad', 'first_bad')):
        return False
    if any(not isinstance(result.get(key), int) or result[key] <= 0
           for key in ('checks', 'cpu_checks', 'writes', 'master_cycles', 'pcm_frames', 'first_stimer')):
        return False
    chips = result.get('chips')
    if not isinstance(chips, list) or len(chips) != len(masks):
        return False
    for index, (chip, mask) in enumerate(zip(chips, masks)):
        if not isinstance(chip, dict) or chip.get('index') != index or chip.get('enabled_timer_mask') != mask:
            return False
        if any(chip.get(key) != 0 for key in ('status_bad', 'pad_bad', 'first_bad')):
            return False
        if mask:
            if any(not isinstance(chip.get(key), int) or chip[key] <= 0
                   for key in ('checks', 'writes', 'first_stimer', 'first_reference_irq_boundary', 'first_native_irq_boundary')):
                return False
            if chip['first_reference_irq_boundary'] != chip['first_native_irq_boundary']:
                return False
        elif any(chip.get(key) != 0 for key in ('writes', 'checks', 'first_stimer', 'first_reference_irq_boundary', 'first_native_irq_boundary')):
            return False
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path, help='existing SAP IRQ probe linked to pinned C012294')
    parser.add_argument('output', type=Path, help='new directory; retained on failure')
    args = parser.parse_args()
    probe, output = args.probe.resolve(strict=True), args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    inputs = output/'programs'; inputs.mkdir()
    sha = lambda data: hashlib.sha256(data).hexdigest()
    report = {'probe': str(probe), 'probe_sha256': sha(probe.read_bytes()),
              'checker_sha256': sha(Path(__file__).read_bytes()),
              'generator_sha256': sha(Path(__file__).with_name('check_atari8_sap_cold_irq_reference.py').read_bytes()),
              'scope': 'one interval, authored guest Init IRQ: NTSC, stereo and selected short Init; not cold phase/PCM/whole CPU',
              'rows': []}
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    failures = []
    for label, body, ntsc, stereo, masks, group in fixtures():
        target = 0x2000+len(body)
        code = bytes(body+[0x4c, target&255, target>>8])
        header = b'SAP\r\nTYPE D\r\nINIT 2000\r\n'
        if ntsc:
            header += b'NTSC\r\n'
        if stereo:
            header += b'STEREO\r\n'
        data = header+b'\xff\xff'+struct.pack('<HH', 0x2000, target+2)+code
        path = inputs/(label+'.sap'); path.write_bytes(data)
        command = [str(probe), str(path), '1', 'normal-push']
        process = subprocess.run(command, env=env, capture_output=True)
        (output/(label+'.stdout')).write_bytes(process.stdout)
        (output/(label+'.stderr')).write_bytes(process.stderr)
        row = {'label': label, 'group': group, 'ntsc': ntsc, 'stereo': stereo,
               'timer_masks': masks, 'command': command, 'program_sha256': sha(data),
               'exit': process.returncode, 'stdout_sha256': sha(process.stdout),
               'stderr_sha256': sha(process.stderr), 'qualified_pass': False}
        try:
            result = json.loads(process.stdout)
            row['result'] = result
            row['qualified_pass'] = process.returncode == 0 and not process.stderr and valid_result(result, ntsc, masks)
        except (ValueError, KeyError, TypeError):
            pass
        report['rows'].append(row)
        if not row['qualified_pass']:
            failures.append(label)
        (output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    report.update(cases=len(report['rows']), failures=failures)
    (output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if failures or report['cases'] != 209:
        raise SystemExit('FAIL: SAP Init/layout IRQ: '+', '.join(failures))
    print('PASS: 209 guest-Init IRQ cases: NTSC mono, PAL/NTSC stereo both/secondary, selected short Init')


if __name__ == '__main__':
    main()
