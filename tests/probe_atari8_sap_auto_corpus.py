#!/usr/bin/env python3
"""Full bounded auto preflight or public format routing of a SAP-D+PLAYER corpus.

No music is bundled. Every entry gets a separate log and source/tool hashes.
TIME limits remain explicit non-passes. PCM prefixes compare two Sauti
interfaces; this does not claim independent waveform or full PCM fidelity.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
from pathlib import Path
import re
import subprocess
import time


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('probe', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--workers', type=int, choices=range(1, 9), default=2)
    parser.add_argument('--max-ms', type=int, default=3600000)
    parser.add_argument('--public-format', action='store_true',
                        help='probe public default/format selection and PCM prefixes, without full preflight')
    parser.add_argument('--resume-snapshot', type=Path,
                        help='resume immutable per-entry records using a prior source/binary hash snapshot')
    args = parser.parse_args()
    if args.public_format and args.resume_snapshot:
        parser.error('public format routing requires fresh evidence, without resume')
    if not 0 <= args.max_ms <= 3600000:
        parser.error('max-ms must be 0..3600000')
    archive, probe = args.archive.resolve(strict=True), args.probe.resolve(strict=True)
    probe_hash = sha(probe)
    snapshot_hash = None
    if args.resume_snapshot:
        if args.max_ms != 3600000:
            parser.error('snapshot resume requires the unchanged one-hour corpus ceiling')
        snapshot = json.loads(args.resume_snapshot.read_text())
        if not any(Path(item['path']).resolve() == probe and item['sha256'] == probe_hash for item in snapshot):
            parser.error('probe identity missing from snapshot')
        for item in snapshot:
            path = Path(item['path'])
            if path.resolve() != Path(__file__).resolve() and sha(path) != item['sha256']:
                parser.error('source/binary changed: use a new output directory')
        snapshot_hash = sha(args.resume_snapshot)
    args.output.mkdir(parents=True, exist_ok=bool(args.resume_snapshot))
    tasks = []
    files = 0
    for path in sorted(archive.rglob('*')):
        if path.suffix.lower() != '.sap' or not path.is_file():
            continue
        if not path.resolve().is_relative_to(archive):
            raise ValueError('source escapes archive')
        header = path.read_bytes().split(b'\xff\xff', 1)[0].decode('ascii', 'replace').splitlines()
        if 'TYPE D' not in header or not any(line.startswith('PLAYER ') for line in header):
            continue
        songs = next((int(line[6:]) for line in header if line.startswith('SONGS ')), 1)
        if not 1 <= songs <= 256:
            raise ValueError(f'invalid song count: {path}')
        digest = sha(path)
        files += 1
        for song in range(songs):
            tasks.append((len(tasks), path, song, digest))
    if not tasks:
        raise ValueError('no SAP-D with PLAYER found')
    print(f'INPUT: {files} SAP-D files, {len(tasks)} entries', flush=True)

    def classify(code, output):
        status = 'pass' if code == 0 else 'limit' if code == 2 and not args.public_format else 'failure'
        details = {}
        if status == 'pass':
            if args.public_format:
                match = re.fullmatch(r'PASS: public format D frames=(\d+) prefix=(\d+) selections=2\n', output)
                if not match:
                    return 'failure', details
                frames, prefix = map(int, match.groups())
                if prefix != min(37, frames):
                    status = 'failure'
                details.update(frames=frames, prefix_frames=prefix, selections=2)
                return status, details
            match = re.fullmatch(r'PASS: auto D service duration_ms=(\d+) frames=(\d+) prefix=(\d+)\n', output)
            if not match:
                return 'failure', details
            ms, frames, prefix = map(int, match.groups())
            if ms > args.max_ms or frames != ms*8 or prefix != min(37, frames):
                status = 'failure'
            details.update(duration_ms=ms, frames=frames, prefix_frames=prefix)
        if status == 'limit' and not re.fullmatch(r'LIMIT: TIME status=\d+ duration_ms=\d+ max_ms='+str(args.max_ms)+r'\n', output):
            status = 'failure'
        return status, details

    def run(task):
        index, path, song, digest = task
        command = [str(probe), str(path), str(song)]
        if not args.public_format:
            command.append(str(args.max_ms))
        started = time.monotonic()
        try:
            result = subprocess.run(command, capture_output=True, text=True, timeout=300)
            output, code = result.stdout+result.stderr, result.returncode
        except subprocess.TimeoutExpired as exc:
            output = ((exc.stdout or b'')+(exc.stderr or b'')).decode('utf-8', 'replace')
            code = -1
        (args.output/f'{index:04d}.log').write_text(output)
        status, details = classify(code, output)
        row = {'index': index, 'file': str(path.relative_to(archive)), 'song': song,
               'sha256': digest, 'status': status, 'exit': code,
               'probe_sha256': probe_hash, 'elapsed_seconds': time.monotonic()-started}
        row.update(details)
        with (args.output/f'{index:04d}.json').open('x') as out:
            out.write(json.dumps(row, indent=2)+'\n')
        return row

    rows, pending, interrupted = [], [], []
    for task in tasks:
        index, path, song, digest = task
        record = args.output/f'{index:04d}.json'
        if not args.resume_snapshot or not record.exists():
            pending.append(task)
            continue
        try:
            row = json.loads(record.read_text())
        except json.JSONDecodeError:
            # A deliberately stopped controller can leave an unfinished write.
            # Preserve it; it is not a completed result eligible for reuse.
            record.rename(record.with_suffix('.json.interrupted'))
            log = args.output/f'{index:04d}.log'
            if log.exists():
                log.rename(log.with_suffix('.log.interrupted'))
            interrupted.append(index)
            pending.append(task)
            continue
        if (row['index'], row['file'], row['song'], row['sha256']) != (index, str(path.relative_to(archive)), song, digest):
            raise ValueError('record/input identity mismatch')
        if row.get('probe_sha256', probe_hash) != probe_hash:
            raise ValueError('record/probe identity mismatch')
        status, details = classify(row['exit'], (args.output/f'{index:04d}.log').read_text())
        if row['status'] != status or any(row.get(key) != value for key, value in details.items()):
            raise ValueError('record/log evidence mismatch')
        rows.append(row)
    reused = len(rows)
    if args.resume_snapshot:
        print(f'RESUME: {reused} verified records, {len(pending)} pending, {args.workers} workers', flush=True)
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = [pool.submit(run, task) for task in pending]
        for future in as_completed(futures):
            row = future.result()
            rows.append(row)
            if len(rows) % 20 == 0 or row['status'] == 'failure' or len(rows) == len(tasks):
                print(f'PROGRESS: {len(rows)}/{len(tasks)} {dict(Counter(r["status"] for r in rows))}', flush=True)
    report = {'scope': __doc__, 'archive': str(archive), 'files': files, 'entries': len(tasks),
              'mode': 'public-format-prefix' if args.public_format else 'full-auto-preflight',
              'max_ms': None if args.public_format else args.max_ms, 'probe_sha256': sha(probe), 'script_sha256': sha(Path(__file__)),
              'resumed_records': reused, 'resume_snapshot_sha256': snapshot_hash,
              'interrupted_records': interrupted,
              'summary': dict(Counter(r['status'] for r in rows)),
              'rows': sorted(rows, key=lambda row: row['index'])}
    (args.output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if report['summary'].get('failure'):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
