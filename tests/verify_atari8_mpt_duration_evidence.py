#!/usr/bin/env python3
"""Combine a complete duration audit with a separately retained corrected retry.

Every failed module needs a complete retry. Original successful entries must
remain identical in coverage. This verifies evidence, not analog PCM fidelity.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re


def require(value, message):
    if not value:
        raise ValueError(message)


def indexed(rows):
    result = {}
    for row in rows:
        name = row['module']
        require(name not in result, 'duplicate module')
        result[name] = row
    return result


def verify_module(row, rate, maximum):
    require(row['status'] == 'compared', 'unverified module')
    starts = row['reference_start_positions']
    require(starts and len(starts) == len(row['entries']), 'incomplete entry map')
    frames = 0
    for song, (start, entry) in enumerate(zip(starts, row['entries'])):
        require(entry['song'] == song and entry['start_position'] == start, 'entry map mismatch')
        require(entry['status'] == 'compared' and entry['exit'] == 0, 'unverified entry')
        require(entry['duration_ms'] > 0 and entry['required_pcm_frames'] == entry['duration_ms']*rate//1000,
                'incorrect required PCM duration')
        lines = 156 if row['module'].lower().endswith('.mpd') else 312
        divisor = lines*114*1000
        expected_calls = (entry['duration_ms']*1773447+divisor-1)//divisor
        require(entry['requested_calls'] == expected_calls and expected_calls <= maximum, 'incorrect requested duration')
        require(0 < entry['calls'] <= entry['requested_calls'], 'invalid call count')
        require(entry['stopped'] or entry['track0_boundary'] or entry['calls'] == entry['requested_calls'],
                'short nonterminal window')
        require(entry['frames'] >= entry['required_pcm_frames'], 'short PCM window')
        text = entry['diagnostic']
        require(text.splitlines().count(f'Native subsong {song}/{len(starts)} start={start}') == 1,
                'missing SDK entry evidence')
        require(text.splitlines().count(f'PASS: public subsong PCM frames={entry["frames"]}') == 1,
                'missing SDK PCM evidence')
        native = re.findall(r'whole-song MPT/MPD oracle: (\d+) frames', text)
        require(native == [str(entry['frames'])] and 'original CPU writes/PCM/state, seek/reset' in text,
                'missing original-player PCM evidence')
        control = re.findall(r'control state, calls=(\d+).*stopped=([01]) boundary=([01])', text)
        require(control == [(str(entry['calls']), str(int(entry['stopped'])), str(int(entry['track0_boundary'])))],
                'inconsistent terminal evidence')
        frames += entry['frames']
    return frames


def combine(original, retry):
    for key in ('calls', 'rate', 'native_subsongs', 'declared_time'):
        require(original[key] == retry[key], 'different run configuration')
    require(1 <= original['calls'] <= 100000 and 8000 <= original['rate'] <= 192000, 'invalid run bounds')
    require(original['native_subsongs'] and original['declared_time'], 'not a complete SDK duration audit')
    for tool in ('player', 'labels', 'asapconv', 'runner'):
        require(original['tools'][tool]['sha256'] == retry['tools'][tool]['sha256'], 'different reference tools')
    base, corrections = indexed(original['modules']), indexed(retry['modules'])
    require(base, 'empty original corpus')
    failed = {name for name, row in base.items() if row['status'] != 'compared'}
    require(set(corrections) == failed, 'retry does not cover exactly the failed modules')
    merged, frames = [], 0
    identity = ('sha256', 'reference_sha256', 'reference_start_positions')
    entry_identity = ('song', 'start_position', 'duration_ms', 'declared_loop', 'requested_calls', 'required_pcm_frames')
    for name in sorted(base):
        before = base[name]
        row = corrections.get(name, before)
        if name in corrections:
            require(all(before[k] == row[k] for k in identity), 'changed module or reference identity')
            require(len(before['entries']) == len(row['entries']), 'changed entry count')
            for old, new in zip(before['entries'], row['entries']):
                require(all(old[k] == new[k] for k in entry_identity), 'changed entry coverage')
                if old['status'] == 'compared':
                    require(old['frames'] == new['frames'] and old['calls'] == new['calls'], 'changed successful prefix')
        frames += verify_module(row, original['rate'], original['calls'])
        merged.append({'source': 'retry' if name in corrections else 'original', 'evidence': row})
    return {'summary': {'modules': len(merged), 'entries': sum(len(x['evidence']['entries']) for x in merged),
                        'pcm_frames': frames, 'retried_modules': len(corrections)}, 'modules': merged}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('original', 'retry', 'manifest', 'corpus', 'output'):
        parser.add_argument(name, type=Path)
    parser.add_argument("--instrument-memory", type=Path, help="verify the explicit external instrument resource if used")
    args = parser.parse_args()
    try:
        require(args.output.resolve() not in {p.resolve() for p in (args.original,args.retry,args.manifest)},
                'output would overwrite input evidence')
        original, retry, manifest = [json.loads(p.read_text()) for p in (args.original, args.retry, args.manifest)]
        result = combine(original, retry)
        require(set(indexed(original['modules'])) == set(manifest['modules']), 'incomplete corpus')
        root = args.corpus.resolve()
        for item in result['modules']:
            row = item['evidence']
            path = (root/row['module']).resolve()
            require(path.is_relative_to(root), 'module path outside corpus')
            require(digest(path) == row['sha256'] == manifest['modules'][row['module']], 'changed corpus bytes')
        for report in (original, retry):
            for name, tool in report['tools'].items():
                if 'path' in tool:
                    require(digest(Path(tool['path'])) == tool['sha256'], 'changed tool')
                else:
                    require(name == 'instrument_memory' and args.instrument_memory,
                            'missing explicit instrument resource')
                    require(digest(args.instrument_memory) == tool['sha256'], 'changed instrument resource')
        result['reports'] = {str(p): digest(p) for p in (args.original, args.retry, args.manifest)}
        result['external_analog_pcm_reference'] = False
        args.output.write_text(json.dumps(result, indent=2)+'\n')
        print(json.dumps(result['summary']))
    except (ValueError, KeyError, OSError, TypeError) as error:
        parser.exit(1, f'Unverified duration evidence: {error}\n')


if __name__ == '__main__':
    main()
