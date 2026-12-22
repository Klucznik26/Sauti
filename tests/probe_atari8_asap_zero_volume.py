#!/usr/bin/env python3
"""Observe pinned ASAP raw output versus mixer on zero-to-nonzero volume.

Exit 1 retains a complete discrepancy report; this is reference diagnosis,
not a Sauti test failure or a hardware/analog PCM acceptance criterion.
External ASAP stays outside the repository. No phase/state fitting.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('asap', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    source = args.asap.resolve()
    helper = Path(__file__).with_suffix('.c')
    pins = {}
    for name, expected in {
        'asap.c': '08a7227cfd8d35ae2d508bde26b193049f54519838630071c389761d5863ab72',
        'asap.h': '5fccbfba765bb309a7d090f2d77a868398fbee2efc120b27c6399ee0aa12116f',
    }.items():
        path = source/name
        if sha(path) != expected:
            raise ValueError('unreviewed ASAP source: '+name)
        pins[str(path)] = expected
    pins.update({str(p.resolve()): sha(p) for p in (helper, Path(__file__))})
    out = args.output.resolve()
    out.mkdir(parents=True, exist_ok=False)
    combined = out/'reference.c'
    combined.write_bytes((source/'asap.c').read_bytes()+b'\n'+helper.read_bytes())
    commands = []
    for name, command in (
        ('build', [os.environ.get('CC', 'cc'), '-std=gnu99', '-O1', '-g',
                   '-fsanitize=address,undefined', '-fno-sanitize=shift-base',
                   '-fno-sanitize-recover=undefined', '-no-pie', '-I'+str(source),
                   str(combined), '-lm', '-o', str(out/'reference')]),
        ('observe', [str(out/'reference')]),
    ):
        with (out/(name+'.stdout')).open('wb') as stdout, (out/(name+'.stderr')).open('wb') as stderr:
            result = subprocess.run(command, stdout=stdout, stderr=stderr,
                                    env=dict(os.environ, ASAN_OPTIONS='detect_leaks=0'))
        commands.append({'command': command, 'exit': result.returncode})
        (out/'commands.json').write_text(json.dumps(commands, indent=2)+'\n')
        result.check_returncode()
    rows = []
    lines = (out/'observe.stdout').read_text().splitlines()
    if len(lines) != 225:
        raise ValueError('incomplete fixed-delay observation')
    for index, line in enumerate(lines[:-1]):
        fields = line.split()
        if fields[0] != 'ZERO' or len(fields) != 8:
            raise ValueError('unexpected observation schema')
        channel, delay, raw, before, after, dac, raw_dac = map(int, fields[1:])
        if ((channel, delay) != (index//56, index % 56+1) or raw not in (0, 1)
                or before != 0 or after != -3 or dac != 0 or raw_dac != raw*3):
            raise ValueError('changed pinned-reference behavior')
        rows.append({'channel': channel, 'delay': delay, 'raw': raw,
                     'old_delta': before, 'new_delta': after, 'mixer_input': dac,
                     'raw_volume_product': raw_dac, 'match': dac == raw_dac})
    if lines[-1] != 'TOTAL 112 112':
        raise ValueError('incomplete high/low controls')
    for path, digest in pins.items():
        if sha(Path(path)) != digest:
            raise ValueError('source changed during observation')
    mismatches = sum(not row['match'] for row in rows)
    report = {'scope': __doc__, 'finished': True, 'profiles': len(rows),
              'raw_vs_mixer_discrepancies': mismatches,
              'hardware_accepted': False, 'independent_PCM_accepted': False,
              'source_pins': pins, 'rows': rows,
              'artifacts': {p.name: sha(p) for p in out.iterdir() if p.is_file()}}
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(f'OBSERVED: {mismatches}/{len(rows)} raw/mixer differences; reference diagnosis only')
    return 1 if mismatches else 0


if __name__ == '__main__':
    raise SystemExit(main())
