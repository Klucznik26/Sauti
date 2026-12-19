#!/usr/bin/env python3
"""Independent digital POKEY check for real RMT writes after register Init.

Uses verified entry/TIME evidence, clips every requested window to TIME,
and checks both native write schedules. The preamble is explicit, not the
SDK default or a claim about physical power-up. Not independent tracker
semantics, analog PCM, seek/reset or full-duration acceptance.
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
    parser.add_argument('evidence', type=Path, help='prior full-duration RMT/ASAP entry evidence')
    parser.add_argument('corpus', type=Path)
    parser.add_argument('probe', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--milliseconds', type=int, default=5000)
    parser.add_argument('--workers', type=int, choices=range(1, 9), default=4)
    args = parser.parse_args()
    if not 1 <= args.milliseconds <= 120000:
        parser.error('milliseconds must be 1..120000')
    prior = json.loads(args.evidence.read_text())
    corpus, probe = args.corpus.resolve(strict=True), args.probe.resolve(strict=True)
    args.output.mkdir(parents=True, exist_ok=False)
    tasks, unavailable = [], []
    for row in prior['modules']:
        path = (corpus/row['module']).resolve(strict=True)
        if not path.is_relative_to(corpus) or sha(path) != row['sha256']:
            raise ValueError('corpus/source identity mismatch')
        record = row['evidence']
        entries = record.get('pcm_entry_evidence', [])
        if record.get('pcm_status') != 'full-duration-compared' or not entries:
            unavailable.append({'module': row['module'], 'status': record.get('status')})
            continue
        for entry in entries:
            duration = min(args.milliseconds, entry['duration_ms'])
            cycles = 1773447*duration//1000
            if not cycles:
                unavailable.append({'module': row['module'], 'song': entry['song'], 'status': 'zero-time'})
                continue
            for timed in (False, True):
                tasks.append((len(tasks), path, row['sha256'], entry, cycles, timed))
    probe_hash, script_hash = sha(probe), sha(Path(__file__))

    def run(task):
        index, path, digest, entry, cycles, timed = task
        command = [str(probe), str(path), str(cycles), '--settled-init', '--strict',
                   '--start-line='+str(entry['start_line'])]+(['--timed-writes'] if timed else [])
        started = time.monotonic()
        try:
            result = subprocess.run(command, capture_output=True, timeout=300)
            code, output = result.returncode, result.stdout+result.stderr
        except subprocess.TimeoutExpired as exc:
            code, output = -1, (exc.stdout or b'')+(exc.stderr or b'')
        (args.output/f'{index:04d}.log').write_bytes(output)
        text = output.decode('utf-8', 'replace')
        header = re.search(r'^PAL cycles=(\d+) chips=(\d+) writes=(\d+) alignment=register Init64/STIMER4 schedule=(\w+)$', text, re.M)
        signals = re.findall(r'^chip=(\d+) (voice|filter|level)=(\d+) differing=(\d+)(?: first=\d+)?$', text, re.M)
        valid = code == 0 and header is not None
        if valid:
            n, chips, writes = map(int, header.groups()[:3])
            expected_chips = entry['channels']
            valid = (n == cycles and chips == expected_chips and
                     header.group(4) == ('timed' if timed else 'default') and
                     f'RMT start_line={entry["start_line"]}\n' in text and
                     len(signals) == chips*7 and all(int(x[3]) == 0 for x in signals))
            keys = {(int(chip), kind, int(signal)) for chip, kind, signal, _ in signals}
            expected = {(chip, kind, signal) for chip in range(chips)
                        for kind, count in [('voice', 4), ('filter', 2), ('level', 1)] for signal in range(count)}
            valid = valid and keys == expected
        else:
            writes = None
        row = {'index': index, 'module': str(path.relative_to(corpus)), 'sha256': digest,
               'song': entry['song'], 'start_line': entry['start_line'],
               'duration_ms': entry['duration_ms'], 'cycles': cycles,
               'channels': entry['channels'], 'timed_writes': timed, 'writes': writes,
               'exit': code, 'status': 'pass' if valid else 'failure',
               'elapsed_seconds': time.monotonic()-started}
        (args.output/f'{index:04d}.json').write_text(json.dumps(row, indent=2)+'\n')
        return row

    rows = []
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        for future in as_completed([pool.submit(run, task) for task in tasks]):
            row = future.result()
            rows.append(row)
            if len(rows) % 100 == 0 or row['status'] != 'pass' or len(rows) == len(tasks):
                print(f'PROGRESS: {len(rows)}/{len(tasks)} {dict(Counter(r["status"] for r in rows))}', flush=True)
    report = {'scope': __doc__, 'evidence_sha256': sha(args.evidence),
              'probe_sha256': probe_hash, 'script_sha256': script_hash,
              'requested_milliseconds': args.milliseconds, 'cases': len(tasks),
              'unavailable': unavailable, 'summary': dict(Counter(r['status'] for r in rows)),
              'rows': sorted(rows, key=lambda row: row['index'])}
    (args.output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    if not rows or unavailable or any(row['status'] != 'pass' for row in rows):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
