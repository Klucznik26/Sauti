#!/usr/bin/env python3
"""Count full PLAY comparisons once per entry, keeping conversion failures visible."""
import hashlib
import json
from pathlib import Path
import sys


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_trace(text, rows, label):
    """Check actual mono/stereo PLAY coverage, including SKCTL on every chip."""
    lines = text.splitlines()
    require(rows > 0 and len(lines) in (11, 21), 'incomplete register trace: '+label)
    require(lines[0] == f'compared {rows}/{rows} rows; Sauti exit=0',
            'incomplete PLAY trace: '+label)
    for index, line in enumerate(lines[1:]):
        require(line == f'reg {index}: {rows}/{rows} exact',
                f'incomplete register {index}: '+label)


def summarize(full, original, manifest):
    cases = json.loads(manifest.read_bytes())
    require(all(full[key] for key in ('full_duration','include_single','asap_entry_map',
                                       'recover_discovery','skctl')), 'incomplete comparison settings')
    fingerprints = set(original['tools'].values())
    require(hashlib.sha256(manifest.read_bytes()).hexdigest() in fingerprints, 'different manifest')
    for key in ('registers','list_subsongs','stepper','comparator'):
        require(full['tools'][key]['sha256'] in fingerprints, 'different tool: '+key)
    expected = {name.replace('/','__').replace('.sap','.rmt'): case['rmt_sha256']
                for name,case in cases.items()}
    summary = full['summary']
    require(len(full['modules'])==summary['checked_modules']+summary['unknown_modules']
            and not summary['playback_failures'] and not summary['unknown_durations'],
            'incomplete conversion report')
    seen = set()
    count = ticks = compared = requested = 0
    for module in full['modules']:
        name = module['module']
        require(name not in seen, 'duplicate module: '+name)
        seen.add(name)
        require(all(s['status']=='pass' for s in module['songs']), 'failed playback: '+name)
        for song in module['songs']:
            check_trace(song['diagnostic'], song['requested_rows'], name)
            compared += 1
            requested += song['requested_rows']
        if name in expected:
            require(module['sha256']==expected.pop(name), 'different module: '+name)
            continue
        lines = module['start_lines']
        require(module['status']=='compared' and module['playback_basis']=='checked-asap-init'
                and lines and lines==module['reference_start_lines']
                and len(lines)==module['asap_song_count']
                and list(enumerate(lines))==[(s['song'],s['start_line']) for s in module['songs']],
                'incomplete song map: '+name)
        for song in module['songs']:
            require(song['requested_rows']>0, 'empty trace: '+name)
            count += 1
            ticks += song['requested_rows']
    require(compared == summary['entries'] and requested == summary['requested_rows'],
            'conversion totals differ from traces')
    require(not expected, 'missing original modules')
    entries = original['entries']
    pairs = sorted((name,i,*pair) for name,case in cases.items()
                   for i,pair in enumerate(case['entries']))
    require(pairs==sorted((e['name'],e['song'],e['base'],e['line']) for e in entries)
            and all(e['exit']==0 and e['ticks']>0 for e in entries), 'original SAP trace mismatch')
    for entry in entries:
        check_trace(entry['result'], entry['ticks'], entry['name'])
    require(sum(e['ticks'] for e in entries) == original['ticks'], 'original PLAY total mismatch')
    return dict(conversion_summary=full['summary'], modules=len(seen), original_modules=len(cases),
                entries=count+len(entries), play=ticks+sum(e['ticks'] for e in entries))


if __name__=='__main__':
    if len(sys.argv)!=3:
        raise SystemExit('usage: summarize_rmt_play.py ALL-SKCTL.json ORIGINAL.json')
    print(json.dumps(summarize(json.loads(Path(sys.argv[1]).read_bytes()),
                               json.loads(Path(sys.argv[2]).read_bytes()),
                               Path(__file__).with_name('rmt_original_drivers.json')),indent=2))
