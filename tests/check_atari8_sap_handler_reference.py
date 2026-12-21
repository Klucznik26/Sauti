#!/usr/bin/env python3
"""Exercise one-shot timer handlers; optionally qualify IRQs with C012294.

Native register/stack/RTI and observer PCM checks are functional evidence.
Only the separate optional chip probe supplies an independent IRQ oracle;
its IRQs never drive the native CPU. Not a whole-CPU or PCM reference.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

from sap_irq_handler_fixture import fixtures


def sha(data):
    return hashlib.sha256(data).hexdigest()


def reference_valid(row, metadata):
    masks = metadata['timer_masks']
    if not isinstance(row, dict) or row.get('profile') != 'normal-push' or row.get('intervals') != 1:
        return False
    if row.get('clock_hz') != (1789773 if metadata['ntsc'] else 1773447):
        return False
    if row.get('cpu_irq_source_chip') != 0 or row.get('cpu_checks', 0) <= 0:
        return False
    if any(row.get(k) != 0 for k in ('status_bad', 'pad_bad', 'cpu_bad', 'first_bad')):
        return False
    if not row.get('reference_irq_observed') or not row.get('native_irq_observed'):
        return False
    chips = row.get('chips')
    if not isinstance(chips, list) or len(chips) != len(masks):
        return False
    for index, (chip, mask) in enumerate(zip(chips, masks)):
        if chip.get('index') != index or chip.get('enabled_timer_mask') != mask:
            return False
        if any(chip.get(k) != 0 for k in ('status_bad', 'pad_bad', 'first_bad')):
            return False
        if mask:
            if any(chip.get(k, 0) <= 0 for k in ('checks', 'writes', 'first_stimer', 'first_reference_irq_boundary', 'first_native_irq_boundary')):
                return False
            if chip['first_reference_irq_boundary'] != chip['first_native_irq_boundary']:
                return False
        else:
            # The preserving handler ACKs both chips. In base-only stereo
            # this writes IRQEN=0 once on the otherwise inactive chip.
            if chip.get('writes') != int(metadata['layout'] == 'base' and index == 1):
                return False
            if any(chip.get(k) != 0 for k in ('checks', 'first_stimer', 'first_reference_irq_boundary', 'first_native_irq_boundary')):
                return False
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('functional', type=Path)
    parser.add_argument('output', type=Path, help='new directory, retained on failures')
    parser.add_argument('--irq-reference', type=Path, help='existing SAP IRQ probe linked to pinned C012294')
    args = parser.parse_args()
    native = args.functional.resolve(strict=True)
    reference = args.irq_reference.resolve(strict=True) if args.irq_reference else None
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=False)
    (out/'programs').mkdir()
    report = {'functional': str(native), 'functional_sha256': sha(native.read_bytes()),
              'checker_sha256': sha(Path(__file__).read_bytes()),
              'generator_sha256': sha(Path(__file__).with_name('sap_irq_handler_fixture.py').read_bytes()),
              'reference': str(reference) if reference else None,
              'reference_sha256': sha(reference.read_bytes()) if reference else None,
              'scope': '100ms native authored one-shot handler/PCM/seek/reset/EOF; optional independent C012294 chip IRQ for one interval, no whole-CPU/PCM oracle',
              'rows': []}
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    failures = []
    for label, data, mask, metadata in fixtures():
        path = out/'programs'/(label+'.sap'); path.write_bytes(data)
        row = dict(metadata, label=label, program_sha256=sha(data), expected_handlers=int(mask != 0))
        valid = True
        for kind, binary, tail in [('functional', native, [str(mask)])]+([('reference', reference, ['1', 'normal-push'])] if reference else []):
            command = [str(binary), str(path), *tail]
            result = subprocess.run(command, env=env, capture_output=True)
            (out/(label+'-'+kind+'.stdout')).write_bytes(result.stdout)
            (out/(label+'-'+kind+'.stderr')).write_bytes(result.stderr)
            evidence = {'command': command, 'exit': result.returncode,
                        'stdout_sha256': sha(result.stdout), 'stderr_sha256': sha(result.stderr)}
            try:
                parsed = json.loads(result.stdout); evidence['result'] = parsed
                accepted = result.returncode == 0 and not result.stderr
                if kind == 'functional':
                    accepted = accepted and all(parsed[k] == row['expected_handlers'] for k in ('handlers', 'rti', 'returns'))
                    accepted = accepted and parsed['observer_pcm_identical'] is True and parsed['frames'] == 4800
                    accepted = accepted and parsed['stream_seek_reset_EOF'] is True and (parsed['nonzero_frames'] > 0) == bool(mask)
                    accepted = accepted and ((parsed['return_cycle'] > parsed['entry_cycle'] > 0) if mask else parsed['return_cycle'] == parsed['entry_cycle'] == 0)
                else:
                    accepted = accepted and reference_valid(parsed, metadata)
                    if mask:
                        accepted = accepted and row['functional']['result']['entry_cycle'] > parsed['chips'][0]['first_reference_irq_boundary']
            except (ValueError, KeyError, TypeError):
                accepted = False
            evidence['pass'] = accepted
            row[kind] = evidence; valid = valid and accepted
        row['pass'] = valid
        report['rows'].append(row)
        if not valid:
            failures.append(label)
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    report.update(cases=len(report['rows']), failures=failures,
                  independent_IRQ_qualified=bool(reference) and not failures)
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if failures or report['cases'] != 208:
        raise SystemExit('FAIL: SAP timer handler: '+', '.join(failures))
    print('PASS: 208 SAP timer handler cases: 156 IRQ/stack/preserving RTI, 52 secondary-only controls; '+
          ('independent C012294 IRQ qualified' if reference else 'native functional checks only'))


if __name__ == '__main__':
    main()
