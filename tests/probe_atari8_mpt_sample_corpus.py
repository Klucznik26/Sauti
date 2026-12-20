#!/usr/bin/env python3
"""Run owning public MD1/MD2 SDK oracles over an ASAP-extracted corpus.

MD1 checks a bounded PLAY prefix or STOP/track0 with an explicit budget;
MD2 checks through STOP/track0 or an explicit prefix, including seek/reset. Both execute original 6502 code on Sauti CPU,
so these are not independent analog PCM references. Conversion failures
remain visible separately and never count as playback passes.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
import os
import re
from pathlib import Path
import subprocess
import time


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def playback_boundaries(family, output):
    """Require complete public-oracle receipts, not an arbitrary PASS line."""
    text = output.decode('utf-8', 'replace')
    if family == 'md1':
        matches = re.findall(r'^PASS: real MD1 public boundary: end=(limit|track0|track0-reserved|stop) '
                             r'calls=(\d+) frames=(\d+), reset and tail seek$', text, re.M)
        if len(matches) != 1:
            return None
        reason, calls, frames = matches[0]
        if not int(calls) or not int(frames):
            return None
        return [{'reason': reason, 'finite': reason != 'limit',
                 'calls': int(calls), 'frames': int(frames), 'ntsc': False}]
    matches = re.findall(r'^PASS: original owning MD2 song '
                         r'(through STOP/finite EOF|bounded PLAY prefix): '
                         r'ntsc=([01]) refresh=([01]), (\d+) calls, (\d+) frames; '
                         r'opaque owning stream, independent CPU boundary, exact PCM/tell$', text, re.M)
    if len(matches) != 2 or {(m[1], m[2]) for m in matches} != {('0', '1'), ('1', '1')}:
        return None
    if text.count('PASS: real MD2 public reset/seek: 6 targets, failed-seek rollback, ') != 2:
        return None
    if any(not int(m[3]) or not int(m[4]) for m in matches):
        return None
    return [{'reason': 'finite' if kind == 'through STOP/finite EOF' else 'limit',
             'finite': kind == 'through STOP/finite EOF', 'ntsc': ntsc == '1',
             'calls': int(calls), 'frames': int(frames)}
            for kind, ntsc, refresh, calls, frames in matches]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('extraction', type=Path)
    parser.add_argument('reference_dir', type=Path)
    parser.add_argument('md1_probe', type=Path)
    parser.add_argument('md2_probe', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--family', choices=('md1', 'md2', 'both'), default='both')
    parser.add_argument('--md1-calls', type=int, default=128)
    parser.add_argument('--md1-end', choices=('strict', 'track0'), default='strict')
    parser.add_argument('--md2-calls', type=int, default=30000)
    parser.add_argument('--md2-prefix-calls', type=int, default=0,
                        help='check a bounded MD2 PLAY prefix instead of requiring a finite track0/STOP')
    parser.add_argument('--workers', type=int, choices=range(1, 5), default=2)
    parser.add_argument('--metadata-time', action='store_true',
                        help='cover ASAP native TIME and the longest source SAP TIME, with one extra PLAY for phase')
    parser.add_argument('--require-finite', action='store_true',
                        help='reject a successful bounded prefix that ends at a PLAY limit')
    parser.add_argument('--timeout', type=int, default=300,
                        help='per-process timeout in seconds (default: 300)')
    args = parser.parse_args()
    if not 1 <= args.timeout <= 86400:
        parser.error('timeout outside 1..86400 seconds')
    if not 1 <= args.md1_calls <= 100000 or not 1 <= args.md2_calls <= 1000000:
        parser.error('call budget outside oracle limits')
    if not 0 <= args.md2_prefix_calls <= args.md2_calls:
        parser.error('MD2 prefix must fit call budget')
    extraction = json.loads(args.extraction.read_text())
    args.output.mkdir(parents=True, exist_ok=False)
    probes = {'md1': args.md1_probe.resolve(strict=True), 'md2': args.md2_probe.resolve(strict=True)}
    obx, labels = (args.reference_dir/name for name in ('mpt.obx', 'mpt.labels'))
    tasks, conversion_failures = [], []
    for row in extraction['rows']:
        family = row['family']
        if family not in probes or args.family not in ('both', family):
            continue
        if row['status'] != 'extracted':
            conversion_failures.append({'index': row['index'], 'source': row['source']})
            continue
        for item in row['outputs']:
            if sha(Path(item['path'])) != item['sha256']:
                raise ValueError('extracted source identity mismatch')
        module = next(Path(item['path']) for item in row['outputs'] if Path(item['path']).suffix == '.'+family)
        bank = next(Path(item['path']) for item in row['outputs'] if Path(item['path']).suffix in ('.d8', '.d15'))
        for song in range(row['native_metadata']['songs']):
            window = None
            if args.metadata_time:
                metadata = row['native_metadata']
                if metadata['ntsc'] or metadata['scanlines'] != 312:
                    raise ValueError('metadata TIME requires the explicit PAL/312 reference profile')
                native_ms = metadata['duration_ms'][song]
                if not isinstance(native_ms, int) or native_ms <= 0:
                    raise ValueError('missing positive native reference TIME')
                source_ms = max([0]+[ms for ms in row['metadata']['duration_ms']
                                    if isinstance(ms, int) and ms > 0])
                duration = max(native_ms, source_ms)
                divisor = 312*114*1000
                calls = (duration*1773447+divisor-1)//divisor+1
                maximum = args.md1_calls if family == 'md1' else args.md2_calls
                if calls > maximum:
                    raise ValueError('reference TIME exceeds the admitted PLAY budget')
                window = {'native_duration_ms': native_ms, 'source_max_duration_ms': source_ms,
                          'duration_ms': duration, 'calls': calls, 'phase_padding_calls': 1}
            tasks.append((len(tasks), row, song, module, bank, window))

    def run(task):
        index, row, song, module, bank, window = task
        family = row['family']
        command = [str(probes[family]), str(obx), str(labels)]
        env = dict(os.environ)
        env.pop('MD2_ORACLE_CALL_LIMIT', None)
        env[family.upper()+'_ORACLE_SUBSONG'] = str(song)
        if family == 'md1':
            command += ['song', str(module), bank.suffix[1:], str(bank)]
            env['MD1_ORACLE_CALL_LIMIT'] = str(window['calls'] if window else args.md1_calls)
            env['MD1_ORACLE_END'] = args.md1_end
        else:
            command += ['--song-stream', str(module), str(bank), str(args.md2_calls)]
            if window or args.md2_prefix_calls:
                env['MD2_ORACLE_CALL_LIMIT'] = str(window['calls'] if window else args.md2_prefix_calls)
        started = time.monotonic()
        try:
            result = subprocess.run(command, env=env, capture_output=True, timeout=args.timeout)
            code, output = result.returncode, result.stdout+result.stderr
        except subprocess.TimeoutExpired as exc:
            code, output = -1, (exc.stdout or b'')+(exc.stderr or b'')
        (args.output/f'{index:04d}.log').write_bytes(output)
        boundary = playback_boundaries(family, output)
        time_covered = None
        if window and boundary:
            time_covered = True
            for item in boundary:
                # Preserve the same music-call window on the exact NTSC grid.
                lines, clock = (262, 1789773) if item['ntsc'] else (312, 1773447)
                required = window['duration_ms']*48000*lines*1773447//(1000*312*clock)
                item['required_time_frames'] = required
                if not item['finite'] and (item['calls'] < window['calls'] or item['frames'] < required):
                    time_covered = False
        passed = code == 0 and boundary is not None and (
            not args.require_finite or all(item['finite'] for item in boundary)) and (
            not window or time_covered is True)
        record = {'index': index, 'extraction_index': row['index'], 'family': family,
                  'source': row['source'], 'song': song, 'command': command,
                  'exit': code, 'status': 'pass' if passed else 'failure',
                  'boundary': boundary, 'reference_window': window,
                  'reference_time_or_finite_end_verified': time_covered,
                  'environment': {key: value for key, value in env.items()
                                  if key.startswith(('MD1_ORACLE_', 'MD2_ORACLE_'))},
                  'elapsed_seconds': time.monotonic()-started}
        (args.output/f'{index:04d}.json').write_text(json.dumps(record, indent=2)+'\n')
        return record

    rows = []
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        for future in as_completed([pool.submit(run, task) for task in tasks]):
            row = future.result()
            rows.append(row)
            if len(rows) % 10 == 0 or row['status'] != 'pass' or len(rows) == len(tasks):
                print(f'PROGRESS: {len(rows)}/{len(tasks)} {dict(Counter(r["status"] for r in rows))}', flush=True)
    report = {'scope': __doc__, 'extraction_sha256': sha(args.extraction),
              'script_sha256': sha(Path(__file__)), 'family': args.family,
              'md1_calls': args.md1_calls, 'md2_calls': args.md2_calls,
              'md1_end': args.md1_end,
              'metadata_time': args.metadata_time,
              'require_finite': args.require_finite, 'timeout_seconds': args.timeout,
              'boundary_summary': dict(Counter(
                  item['reason'] for row in rows for item in row['boundary'] or [])),
              'md2_prefix_calls': args.md2_prefix_calls,
              'tools': {str(p): sha(p) for p in list(probes.values())+[obx, labels]},
              'conversion_failures': conversion_failures,
              'entries': len(tasks), 'summary': dict(Counter(r['status'] for r in rows)),
              'rows': sorted(rows, key=lambda row: row['index'])}
    (args.output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if not rows or conversion_failures or any(row['status'] != 'pass' for row in rows):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
