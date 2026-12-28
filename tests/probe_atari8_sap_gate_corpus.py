#!/usr/bin/env python3
"""Measure SAP B/C digital gates against C012294, one bounded window per song.

Default songs only unless --all-songs is specified. The restart retry is
explicit in the report. An inactive gate window can contain volume-only PCM.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess


def tasks(root, all_songs):
    for path in sorted(root.rglob('*')):
        if path.suffix.lower() != '.sap' or not path.is_file():
            continue
        data = path.read_bytes()
        fields = {}
        for line in data.split(b'\xff\xff', 1)[0].splitlines():
            parts = line.split()
            if len(parts) == 2:
                fields[parts[0]] = parts[1]
        kind = fields.get(b'TYPE')
        if kind not in (b'B', b'C'):
            continue
        count = int(fields.get(b'SONGS', b'1'))
        default = int(fields.get(b'DEFSONG', b'0'))
        if not 0 <= default < count <= 256:
            raise ValueError(f'invalid song range in {path}')
        digest = hashlib.sha256(data).hexdigest()
        for song in range(count) if all_songs else [default]:
            yield dict(file=str(path.relative_to(root)), song=song, type=kind.decode(), sha256=digest)


def classify(code, chips):
    if code not in (0, 1, 2) or len(chips) not in (1, 2):
        return 'error'
    if any(c['chip'] != i or c['checks'] <= 0 or c['checks'] != chips[0]['checks']
           for i, c in enumerate(chips)):
        return 'error'
    if not any(c['active'] for c in chips):
        return 'inactive' if code == 2 else 'error'
    if any(c['bad'] for c in chips):
        return 'active_diff' if code == 1 else 'error'
    if any(any(c['raw'] + c['gate']) for c in chips):
        return 'muted_diff' if code == 1 else 'error'
    return 'match' if code == 0 else 'error'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('probe', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--all-songs', action='store_true')
    parser.add_argument('--intervals', type=int, default=64)
    parser.add_argument('--workers', type=int, default=4)
    args = parser.parse_args()
    if not 1 <= args.intervals <= 100000 or not 1 <= args.workers <= 32:
        parser.error('expected 1..100000 intervals and 1..32 workers')
    probe = args.probe.resolve(strict=True)
    identity = hashlib.sha256(probe.read_bytes()).hexdigest()

    def run(row):
        path = args.archive / row['file']
        attempts = []
        for mode in (['standard', 'restart'] if row['type'] == 'B' else ['standard']):
            command = [probe, path, str(args.intervals), mode, str(row['song'])]
            result = subprocess.run(command, capture_output=True, text=True)
            chips = [json.loads(line) for line in result.stdout.splitlines()]
            status = classify(result.returncode, chips)
            attempts.append(dict(mode=mode, code=result.returncode, status=status,
                                 chips=chips, stderr=result.stderr))
            if result.returncode != 2 or chips:
                break
        return dict(**row, intervals=args.intervals, probe=identity, attempts=attempts, status=status)

    counts = Counter()
    with args.output.open('x') as out, ThreadPoolExecutor(args.workers) as pool:
        for row in pool.map(run, tasks(args.archive, args.all_songs)):
            print(json.dumps(row), file=out, flush=True)
            counts[row['type'], row['status']] += 1
    if not counts:
        parser.error('no SAP B/C entries')
    for key, n in sorted(counts.items()):
        print(*key, n)


if __name__ == '__main__':
    main()
