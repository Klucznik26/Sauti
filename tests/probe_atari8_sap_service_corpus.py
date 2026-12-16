#!/usr/bin/env python3
"""Run native diagnostic SAP-D stream/seek evidence for explicit subsongs.

Manifest CSV must contain file and song. Paths are relative to corpus root;
no external modules are bundled. This is native push/pull equivalence, not
an independent ASAP waveform comparison or a natural-end detector.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('probe', type=Path)
    p.add_argument('corpus', type=Path)
    p.add_argument('manifest', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--rates', default='8000,48000')
    args = p.parse_args()
    rates = [int(x) for x in args.rates.split(',')]
    if not rates or any(x < 8000 or x > 192000 for x in rates):
        p.error('rates must be between 8000 and 192000')
    root = args.corpus.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    rows = list(csv.DictReader(args.manifest.open()))
    if not rows:
        p.error('empty manifest')
    report = []
    for index, row in enumerate(rows):
        source = (root / row['file']).resolve()
        if not source.is_relative_to(root):
            p.error('module path outside corpus root')
        song = int(row['song'])
        if song < 0 or song > 255:
            p.error('explicit zero-based song required')
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        for rate in rates:
            result = subprocess.run([str(args.probe.resolve()), str(source), str(song), str(rate)],
                                    text=True, capture_output=True)
            log = args.output / f'{index:03d}-{rate}.log'
            log.write_text(result.stdout + result.stderr)
            match = re.search(r'song=(\d+) rate=(\d+), (\d+) exact PCM frames, (\d+) PLAYER calls, (\d+) missed deadlines, (\d+) unfinished services', result.stdout)
            if result.returncode or not match:
                raise SystemExit(f'failed {source.name} song {song} rate {rate}; see {log}')
            selected, actual_rate, frames, calls, missed, unfinished = map(int, match.groups())
            if (selected, actual_rate, frames) != (song, rate, 11*rate):
                raise SystemExit(f'invalid probe result: {log}')
            report.append({'file': row['file'], 'sha256': digest, 'song': song,
                           'rate': rate, 'frames': frames, 'calls': calls,
                           'missed_deadlines': missed, 'unfinished_services': unfinished})
            print(f'PASS: {source.name} song={song} rate={rate} frames={frames}', flush=True)
            (args.output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: {len(report)} explicit SAP-D stream/subsong cases, '
          f'{sum(x["frames"] for x in report)} PCM frames; native prefix only')


if __name__ == '__main__':
    main()
