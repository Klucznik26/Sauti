#!/usr/bin/env python3
"""Exercise all independently checked instrument fixtures through public SDK.

Two caller-built probes use NASM and portable DAC. All three SDK selection
paths are checked inside each probe; exported baseline PCM is compared in
full between backends. This is native PCM/lifecycle evidence, not a new
independent analog renderer, natural TIME or subsong discovery corpus.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time

from rmt_v1_instrument_fixture import COUNTS, control_fixtures


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('matrix', type=Path, help='completed instrument-matrix output with report.json')
    parser.add_argument('nasm', type=Path, help='public recovered-host probe built with external NASM DAC')
    parser.add_argument('portable', type=Path, help='same probe built with portable DAC')
    parser.add_argument('output', type=Path, help='new directory; retained on failure')
    parser.add_argument('--controls', action='store_true', help='require all 2048 envelope control fixtures')
    parser.add_argument('--jobs', type=int, default=2, choices=range(1, 21))
    args = parser.parse_args()
    matrix = args.matrix.resolve(strict=True)
    manifest = json.loads((matrix/'report.json').read_text())
    counts = {'controls': 2048} if args.controls else COUNTS
    expected = {(kind, index) for kind, count in counts.items() for index in range(count)}
    rows = {(r['matrix'], r['index']): r for r in manifest['rows']}
    if (not manifest.get('finished') or manifest.get('failures') or manifest.get('cases') != len(expected) or
            len(manifest['rows']) != len(expected) or set(rows) != expected or not all(r['equal'] for r in rows.values())):
        raise SystemExit(f'A complete successful {len(expected)}-case reference matrix is required')
    if args.controls:
        for i, data, metadata in control_fixtures():
            row = rows['controls', i]
            if (row['module_sha256'] != hashlib.sha256(data).hexdigest() or row['count'] != 64
                    or any(row[k] != v for k, v in metadata.items())):
                raise SystemExit(f'Control input differs at {i}')
    binaries = {'nasm': args.nasm.resolve(strict=True), 'portable': args.portable.resolve(strict=True)}
    pins = {name: sha(path) for name, path in binaries.items()}
    if len(set(pins.values())) != 2:
        raise SystemExit('Supply two distinct backend builds')
    out = args.output.resolve(); out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, ASAN_OPTIONS=os.environ.get('ASAN_OPTIONS', 'detect_leaks=0'))
    report = {'tool_sha256': sha(Path(__file__)), 'matrix': str(matrix),
              'matrix_report_sha256': sha(matrix/'report.json'), 'binary_sha256': pins,
              'binaries': {k: str(v) for k, v in binaries.items()},
              'scope': 'public SDK 500ms plus selected 11s, 8kHz, 3 native selections and byte-equal NASM/portable PCM; not independent analog PCM or natural ends',
              'rows': []}

    def save():
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')

    def execute(binary, module, directory, milliseconds):
        directory.mkdir()
        pcm = directory/'pcm'; pcm.mkdir()
        command = [str(binary), '--pcm-output', str(pcm), '--duration-ms', str(milliseconds), str(module), '0']
        start = time.monotonic()
        p = subprocess.run(command, env=env, capture_output=True)
        (directory/'stdout').write_bytes(p.stdout); (directory/'stderr').write_bytes(p.stderr)
        return {'command': command, 'exit': p.returncode, 'seconds': time.monotonic()-start,
                'stdout_sha256': sha(directory/'stdout'), 'stderr_sha256': sha(directory/'stderr')}

    long_cases = ([('single', i) for i in [*range(15), 168]]+
                  [('multi', i) for i in range(16)]+[('wrap', i) for i in range(16)])
    if args.controls:
        # Each command, layout and table mode, with filter and portamento set.
        long_cases = [('controls', ((0x8f | cmd << 4) << 3) | low)
                      for cmd in range(8) for low in range(8)]
    tasks = [('short', 500, kind, index) for kind in counts for index in range(counts[kind])]
    tasks += [('long', 11000, kind, index) for kind, index in long_cases]
    def compare(task):
        stage, milliseconds, kind, index = task
        source = rows[kind, index]
        module = matrix/kind/f'{index:04d}'/'test.rmt'
        if sha(module) != source['module_sha256']:
            raise SystemExit('Reference-qualified input changed: '+str(module))
        directory = out/stage/kind/f'{index:04d}'; directory.mkdir(parents=True)
        row = {'stage': stage, 'matrix': kind, 'index': index, 'duration_ms': milliseconds,
               'module_sha256': source['module_sha256'], 'channels': 2 if source['stereo'] else 1,
               'frames': milliseconds*8}
        for name, binary in binaries.items():
            row[name] = execute(binary, module, directory/name, milliseconds)
        passed = all(row[name]['exit'] == 0 and not (directory/name/'stderr').read_bytes() for name in binaries)
        outputs = []
        for name in binaries:
            path = directory/name/'pcm/entry-0.s16'
            if path.exists():
                row[name]['pcm_sha256'] = sha(path)
                row[name]['pcm_bytes'] = path.stat().st_size
                passed = passed and path.stat().st_size == row['frames']*row['channels']*2
                outputs.append(path.read_bytes())
        row['passed'] = passed and len(outputs) == 2 and outputs[0] == outputs[1]
        if row['passed']:
            row['pcm_nonzero'] = any(outputs[0])
            text = (directory/'nasm/stdout').read_text()
            row['passed'] = ((directory/'portable/stdout').read_text() == text and
                             f'duration_ms={milliseconds} frames={row["frames"]} channels={row["channels"]};' in text and
                             'PASS: default/auto public RMT map: 1 entries,' in text)
        (directory/'report.json').write_text(json.dumps(row, indent=2)+'\n')
        return row

    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for row in pool.map(compare, tasks):
            report['rows'].append(row)
            if len(report['rows']) % 64 == 0 or not row['passed']:
                save()
            print(('PASS' if row['passed'] else 'FAIL'), row['stage'], row['matrix'], row['index'], flush=True)
            if not row['passed']:
                raise SystemExit('SDK instrument case failed; full evidence retained at '+str(out))
    if sha(matrix/'report.json') != report['matrix_report_sha256']:
        raise SystemExit('Reference report changed during execution')
    if any(sha(binaries[name]) != pins[name] for name in binaries):
        raise SystemExit('A backend program changed during execution')
    report.update(finished=True, short_cases=len(expected), long_cases=len(long_cases),
                  frames_per_complete_path=sum(r['frames'] for r in report['rows']))
    save()
    print(f'PASS: {len(expected)} short and {len(long_cases)} long public SDK instrument cases; {report["frames_per_complete_path"]} PCM frames per complete backend/selection path')


if __name__ == '__main__':
    main()
