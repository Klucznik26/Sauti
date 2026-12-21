#!/usr/bin/env python3
"""Run authored timer handlers through unchanged pinned ASAP CPU/POKEY.

Checks final registers, saved IRQ frame and acknowledgement after 100ms.
Does not compare IRQ timing or analog PCM to Sauti. No external code is
bundled; own bridge reads state only after normal bounded playback ends.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess

from sap_irq_handler_fixture import fixtures

PINS = {'asap.c': '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72',
        'asap.h': '5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f'}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('asap', type=Path, help='directory containing pinned asap.c and asap.h')
    parser.add_argument('output', type=Path, help='new directory, retained on failure')
    args = parser.parse_args()
    external = args.asap.resolve(strict=True)
    for name, digest in PINS.items():
        if sha((external/name).read_bytes()) != digest:
            raise SystemExit('Unreviewed ASAP source: '+name)
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=False)
    (out/'programs').mkdir()
    bridge = Path(__file__).with_suffix('.inc').read_bytes()
    source = (external/'asap.c').read_bytes()+b'\n'+bridge
    (out/'reference.c').write_bytes(source)
    binary = out/'reference'
    command = [os.environ.get('CC', 'cc'), '-std=c99', '-D_POSIX_C_SOURCE=200809L', '-O1', '-g',
               '-fsanitize=address,undefined', '-fno-sanitize=shift-base',
               '-fno-sanitize-recover=undefined', '-no-pie', '-I'+str(external),
               str(out/'reference.c'), '-lm', '-o', str(binary)]
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    report = {'source_pins': PINS, 'combined_source_sha256': sha(source),
              'bridge_sha256': sha(bridge), 'checker_sha256': sha(Path(__file__).read_bytes()),
              'generator_sha256': sha(Path(__file__).with_name('sap_irq_handler_fixture.py').read_bytes()),
              'scope': '100ms original ASAP CPU/POKEY functional handler state; no IRQ timing/PCM equality to Sauti',
              'build_command': command, 'rows': []}
    with (out/'build.log').open('wb') as log:
        process = subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT)
    report['build_exit'] = process.returncode
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if process.returncode:
        raise SystemExit('ASAP bridge build failed; see retained build.log')
    report['binary_sha256'] = sha(binary.read_bytes())
    failures = []
    for label, data, mask, metadata in fixtures():
        path = out/'programs'/(label+'.sap'); path.write_bytes(data)
        command = [str(binary), str(path)]
        process = subprocess.run(command, env=env, capture_output=True)
        (out/(label+'.stdout')).write_bytes(process.stdout)
        (out/(label+'.stderr')).write_bytes(process.stderr)
        marker = data.index(b'SAPIRQ1\0')
        loop = int.from_bytes(data[marker+8:marker+10], 'little')
        expected = [1, 0x20, loop & 255, loop >> 8, 0x5a, 0x33, 0xcc, 255 ^ mask] if mask else [0]*8
        row = dict(metadata, label=label, program_sha256=sha(data), command=command,
                   exit=process.returncode, stdout_sha256=sha(process.stdout),
                   stderr_sha256=sha(process.stderr), expected_ram=expected)
        accepted = False
        try:
            r = json.loads(process.stdout); row['result'] = r
            accepted = process.returncode == 0 and not process.stderr
            accepted = accepted and r['ram'] == expected and r['pc'] == loop
            accepted = accepted and [r[k] for k in ('a', 'x', 'y', 'p', 'sp')] == [0x5a, 0x33, 0xcc, 0x20, 0xff]
            accepted = accepted and r['frames'] == 4410 and r['channels'] == (1 if metadata['layout'] == 'mono' else 2)
            accepted = accepted and r['ntsc'] == metadata['ntsc']
            accepted = accepted and r['nonzero'] == bool(mask)
        except (ValueError, KeyError, TypeError):
            pass
        row['pass'] = accepted; report['rows'].append(row)
        if not accepted:
            failures.append(label)
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    report.update(cases=len(report['rows']), failures=failures)
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if failures or report['cases'] != 208:
        raise SystemExit('FAIL: original ASAP handler: '+', '.join(failures))
    print('PASS: 208 original ASAP CPU handler programs, 156 saved IRQ frames/RTI results and 52 secondary-only controls; 917280 PCM frames generated, no cross-engine PCM/timing claim')


if __name__ == '__main__':
    main()
