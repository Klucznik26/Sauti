"""Verify full SDK TIME windows for ordinary PLAY entries, separating pinned original drivers."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess

from summarize_rmt_play import summarize

# Report recorded in docs/RMT_COMPLETENESS_PLAN.md on 2026-12-17.
HISTORICAL = '4a2b245b4beb0e961b3101315f57123be84bb81e85e40cc4ed9ef32a81341749'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus', 'full', 'original', 'probe', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--historical', type=Path, help='reuse matching 2026-12-17 evidence, labelled separately')
    parser.add_argument('--jobs', type=int, default=4, choices=range(1, 21))
    args = parser.parse_args()
    manifest = Path(__file__).with_name('rmt_original_drivers.json')
    paths = [args.full, args.original, args.probe, manifest, Path(__file__)]
    previous = {}
    if args.historical:
        if sha(args.historical) != HISTORICAL:
            raise ValueError('unknown historical report')
        paths.append(args.historical)
        for row in json.loads(args.historical.read_bytes())['modules']:
            evidence = row['evidence']
            if (not row['exit'] and evidence['status'] == 'reference-map-match'
                    and evidence['pcm_status'] == 'full-duration-compared' and not evidence['pcm_exit']):
                previous[row['module'].replace('.sap.rmt', '.rmt'), row['sha256']] = evidence
    pins = {str(p): sha(p) for p in paths}
    full = json.loads(args.full.read_bytes())
    original = json.loads(args.original.read_bytes())
    totals = summarize(full, original, manifest)
    separate = {k.replace('/', '__').replace('.sap', '.rmt') for k in json.loads(manifest.read_bytes())}

    def check(module):
        name = module['module']
        path = args.corpus/name
        data = path.read_bytes()
        if sha(path) != module['sha256'] or data[6:10] not in (b'RMT4', b'RMT8'):
            raise ValueError('wrong module: '+name)
        channels = 1 if data[9] == ord('4') else 2
        entries, expected = [], []
        for song in module['songs']:
            i, line, ms = song['song'], song['start_line'], song['duration_ms']
            entries.append(f'{line}:{ms}')
            tail = ('exact PCM/chunks/reset/seek/failed seek/explicit-duration EOF' if ms
                    else 'empty EOF/reset/seek')
            expected.append(f'PASS: default/auto public RMT entry: song={i} line={line} '
                            f'duration_ms={ms} frames={ms*8} channels={channels}; {tail}')
        expected.append(f'PASS: default/auto public RMT map: {len(entries)} entries, per-entry durations, '
                        'exact PCM/chunks/reset/seek/failed seek/explicit-duration EOF')
        prior = previous.get((name, module['sha256']))
        reused = bool(prior and prior['pcm_diagnostic'].splitlines() == expected)
        if not reused:
            run = subprocess.run([args.probe.resolve(), '--per-entry-duration', path, *entries],
                                 text=True, capture_output=True, timeout=3600)
            if run.returncode or run.stderr or run.stdout.splitlines() != expected or sha(path) != module['sha256']:
                raise ValueError(f'{name}: exit {run.returncode} {run.stderr[:300]} {run.stdout[-300:]}')
            print('PASS', name, len(entries), flush=True)
        return dict(module=name, sha256=module['sha256'], entries=entries, historical=reused,
                    frames=sum(s['duration_ms']*8 for s in module['songs']), channels=channels)

    with ThreadPoolExecutor(args.jobs) as pool:
        rows = list(pool.map(check, (m for m in full['modules'] if m['module'] not in separate)))
    if (sum(len(r['entries']) for r in rows)+len(original['entries']) != totals['entries']
            or any(sha(Path(p)) != h for p, h in pins.items())):
        raise ValueError('incomplete coverage or inputs changed')
    with args.output.open('x') as out:
        json.dump(dict(inputs=pins, rows=rows, excluded_original_drivers=sorted(separate)), out, indent=2)
    for old in (True, False):
        group = [r for r in rows if r['historical'] == old]
        print('historical' if old else 'fresh', len(group), 'modules',
              sum(len(r['entries']) for r in group), 'entries', sum(r['frames'] for r in group), 'frames')
    print('separate via probe_rmt_sap_sdk.py:', len(original['entries']), 'original driver entries')


if __name__ == '__main__':
    main()
