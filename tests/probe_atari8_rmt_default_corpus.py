#!/usr/bin/env python3
"""Audit default SDK discovery against separately obtained ASAP INIT maps.

PCM checks use an explicit duration (16 ms by default; optional longer
checks): no natural-end or external PCM claim. Known ASAP differences remain explicit, never counted
as reference agreement. No reference bytes enter the production decoder.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
from probe_atari8_rmt_all_subsongs import reference_entries


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('corpus', type=Path)
    parser.add_argument('probe', type=Path)
    parser.add_argument('asapconv', type=Path)
    parser.add_argument('report', type=Path)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--duration-ms', type=int, default=16)
    args = parser.parse_args()
    if args.duration_ms != 16 and not 500 <= args.duration_ms <= 600000:
        parser.error('duration must be 16 or 500..600000 ms')
    if not 1 <= args.jobs <= 16:
        parser.error('jobs must be 1..16')
    files = sorted(args.corpus.rglob('*.rmt'))
    if not files:
        parser.error('empty corpus')
    probe, converter = str(args.probe.resolve()), str(args.asapconv.resolve())

    def check(path):
        data = path.read_bytes()
        record = {'module': str(path.relative_to(args.corpus)), 'sha256': digest(path)}
        listed = subprocess.run([probe, '--list', str(path.resolve())], capture_output=True, text=True)
        if listed.returncode:
            return dict(record, status='sdk-list-error', diagnostic=listed.stderr)
        values = [int(x) for x in listed.stdout.split()]
        if not values or values[0] != len(values)-1:
            return dict(record, status='sdk-list-error', diagnostic=listed.stdout)
        actual = values[1:]
        record['sdk_start_lines'] = actual
        with tempfile.TemporaryDirectory(prefix='sauti-default-rmt-') as tmp:
            sap = Path(tmp)/'reference.sap'
            converted = subprocess.run([converter, '-o', str(sap), str(path.resolve())], capture_output=True, text=True)
            if converted.returncode:
                record.update(reference_status='rejected', reference_diagnostic=converted.stderr)
                known = (path.name == 'Composers__Theissen_Hilton__Dimos_Quest_Ingame.sap.rmt'
                         and record['sha256'] == '47064a8e7c709e0ef5df1fcc77f4bf1d0410bb2d854f37505cf593952568f138'
                         and actual == [0])
                record['status'] = 'known-asap-rejection' if known else 'unexpected-asap-rejection'
            else:
                header = sap.read_bytes().split(b'\xff\xff', 1)[0]
                counts = re.findall(rb'(?m)^SONGS ([0-9]+)\r?$', header)
                count = int(counts[0]) if counts else 1
                try:
                    expected = reference_entries(sap.read_bytes(), data, count)
                except ValueError as exc:
                    return dict(record, status='unrecognized-reference-map', diagnostic=str(exc))
                record['asap_start_lines'] = expected
                if actual == expected:
                    record['status'] = 'reference-map-match'
                else:
                    # ASAP exposes the Koza Fighter title/instrument-name
                    # tail as entry 7. Native logical playback reaches its
                    # short physical suffix at tick 4000; it is not a complete
                    # independent sequence. Keep this disagreement explicit.
                    known = (path.name == 'Composers__Husak_Jakub__Koza_Fighter.sap.rmt'
                             and record['sha256'] == 'b847170923c8cbc225a251f36e3cf10e248b7051a112be97f62c95280f998833'
                             and actual == [0] and expected == [0, 7])
                    record['status'] = 'known-asap-data-tail-entry' if known else 'unexpected-map-difference'
        # Matching cases use the independent map. Exceptions intentionally
        # check SDK consistency only and retain the reference discrepancy.
        expected = record.get('asap_start_lines', actual)
        if record['status'] != 'reference-map-match':
            expected = actual
        record['pcm_map_basis'] = 'asap-init' if record['status'] == 'reference-map-match' else 'native-consistency-only'
        duration_args = ['--prefix'] if args.duration_ms == 16 else ['--duration-ms', str(args.duration_ms)]
        checked = subprocess.run([probe, *duration_args, str(path.resolve()), *map(str, expected)], capture_output=True, text=True)
        record.update(pcm_exit=checked.returncode, pcm_diagnostic=checked.stdout+checked.stderr)
        if checked.returncode:
            record['status'] = 'sdk-pcm-error'
        return record

    records = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for index, record in enumerate(pool.map(check, files), 1):
            records.append(record)
            if index % 100 == 0:
                print(f'Progress {index}/{len(files)} modules', flush=True)
    summary = {}
    for record in records:
        key = record['status']
        summary[key] = summary.get(key, 0)+1
    summary['modules'] = len(records)
    summary['sdk_entries'] = sum(len(r.get('sdk_start_lines', [])) for r in records)
    summary['reference_matching_entries'] = sum(len(r['asap_start_lines']) for r in records if r['status'] == 'reference-map-match')
    summary['pcm_frames_per_entry'] = args.duration_ms*8
    report = {'summary': summary, 'explicit_duration_ms': args.duration_ms, 'sample_rate': 8000,
              'tools': {str(p): digest(p) for p in (args.probe, args.asapconv, Path(__file__))}, 'modules': records}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(summary, sort_keys=True), flush=True)
    allowed = {'reference-map-match', 'known-asap-rejection', 'known-asap-data-tail-entry'}
    return int(any(r['status'] not in allowed for r in records))


if __name__ == '__main__':
    raise SystemExit(main())
