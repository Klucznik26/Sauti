#!/usr/bin/env python3
"""Audit every checked ASAP INIT entry against the original MPT 2.4 player.

External assets are supplied by the caller. A bounded call window is not
song duration, natural EOF, native discovery, or independent analog PCM.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from probe_atari8_rmt_driver_tuning import segments


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def reference_entries(sap, module):
    """Accept only the pinned ASAP MPT writer's two instruction layouts."""
    if len(module) < 0x1d0 or module[:2] not in (b'\xff\xff', b'\0\0'):
        raise ValueError('invalid native module')
    base = int.from_bytes(module[2:4], 'little')
    end = int.from_bytes(module[4:6], 'little')
    if end < base or len(module) != end-base+7:
        raise ValueError('reference image requires a normalized single segment')
    blocks = segments(sap)
    if not blocks:
        raise ValueError('missing reference segments')
    header = sap[:blocks[0][1]].removesuffix(b'\xff\xff')

    def tag(name, default=None):
        values = re.findall(rb'(?m)^'+name+rb' ([^\r\n]+)\r?$', header)
        if len(values) != 1:
            if not values and default is not None:
                return default
            raise ValueError('missing or duplicate reference tag '+name.decode())
        return values[0]

    if not header.startswith(b'SAP\r\n') or tag(b'TYPE') != b'B' or tag(b'PLAYER') != b'0503':
        raise ValueError('unrecognized reference player')
    songs = tag(b'SONGS', b'1')
    if not re.fullmatch(rb'[0-9]+', songs) or not 1 <= int(songs) <= 32:
        raise ValueError('invalid reference song count')
    count = int(songs)
    start = 0x500-(13 if count == 1 else 17+count)
    init = 0x4f3 if count == 1 else 0x4ef
    if tag(b'INIT') != f'{init:04X}'.encode():
        raise ValueError('unrecognized reference INIT')
    images = {}
    ranges = []
    for address, offset, finish in blocks:
        image = sap[offset+4:finish]
        if any(address < last and address+len(image) > first for first, last in ranges):
            raise ValueError('overlapping reference segments')
        ranges.append((address, address+len(image)))
        images[address] = image
    if len(images) != 2 or images.get(base) != module[6:] or start not in images:
        raise ValueError('reference module image/layout differs')
    code = images[start]
    init_music = bytes((0xa0, base & 255, 0xa2, base >> 8, 0xa9, 0, 0x20, 0, 5))
    if count == 1:
        expected = init_music+b'\xa2\0\xa9\x02'
        entries = [0]
    else:
        expected = b'\x48'+init_music+b'\x68\xa8\xbe'+start.to_bytes(2, 'little')+b'\xa9\x02'
        entries = list(code[:count])
    prefix = 0 if count == 1 else count
    if code[prefix:0x500-start] != expected or code[0x500-start:0x503-start] != b'\x4c\xcd\x0b':
        raise ValueError('unrecognized reference INIT instructions')
    if len(entries) != count or len(set(entries)) != count or any(x >= 128 for x in entries):
        raise ValueError('ambiguous or unrepresentable reference entry map')
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('corpus', 'probe', 'player', 'labels', 'asapconv', 'report'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--calls', type=int, default=128)
    parser.add_argument('--rate', type=int, default=8000)
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--native-subsongs', action='store_true', help='also select every entry by its index through the SDK')
    parser.add_argument('--instrument-memory', nargs=3, metavar=('RELATIVE_MODULE','ADDRESS','FILE'))
    args = parser.parse_args()
    if not 1 <= args.calls <= 100000 or not 8000 <= args.rate <= 192000 or not 1 <= args.jobs <= 16:
        parser.error('invalid call/rate/job limit')
    files = sorted(p for p in args.corpus.rglob('*') if p.is_file() and p.suffix.lower() in ('.mpt', '.mpd'))
    if not files:
        parser.error('no MPT/MPD modules')
    tools = {name: {'path': str(path.resolve()), 'sha256': digest(path)} for name, path in
             [('probe', args.probe), ('player', args.player), ('labels', args.labels),
              ('asapconv', args.asapconv), ('runner', Path(__file__))]}

    if args.instrument_memory:
        module, address, image = args.instrument_memory
        if module not in {str(p.relative_to(args.corpus)) for p in files}:
            parser.error('instrument memory target absent from corpus')
        tools['instrument_memory'] = {'module': module, 'address': address, 'sha256': digest(Path(image))}

    def check(path):
        record = {'module': str(path.relative_to(args.corpus)), 'sha256': digest(path), 'entries': []}
        with tempfile.TemporaryDirectory(prefix='sauti-mpt-entries-') as name:
            target = Path(name)/'reference.sap'
            converted = subprocess.run([str(args.asapconv.resolve()), '-o', str(target), str(path.resolve())],
                                       capture_output=True, text=True)
            if converted.returncode:
                return dict(record, status='reference-conversion-error', diagnostic=converted.stdout+converted.stderr)
            sap = target.read_bytes()
            record['reference_sha256'] = hashlib.sha256(sap).hexdigest()
            try:
                starts = reference_entries(sap, path.read_bytes())
            except ValueError as error:
                return dict(record, status='unverified-reference-map', diagnostic=str(error))
        record['reference_start_positions'] = starts
        env = os.environ.copy()
        env.update(MPT_AUTOMATIC_PLAYER='1', MPT_ENGINE_PCM_REFRESH='1', MPT_ENGINE_PCM_RATE=str(args.rate))
        for key in ('MPT_AUTOMATIC_SCANLINES', 'MPT_ENGINE_PCM_NTSC', 'MPT_MODE0_STARTUP', 'MPT_PUBLIC_SUBSONG', 'MPT_PUBLIC_INSTRUMENT_MEMORY'):
            env.pop(key, None)
        for song, start in enumerate(starts):
            command = [str(args.probe.resolve()), str(args.player.resolve()), str(args.labels.resolve()),
                       path.suffix[1:].lower(), str(path.resolve()), str(args.calls), str(start), '--track-end']
            if args.native_subsongs:
                env['MPT_PUBLIC_SUBSONG'] = str(song)
            if args.instrument_memory and record['module'] == module:
                command.extend(['--instrument-memory', address, str(Path(image).resolve())])
            run = subprocess.run(command, env=env, capture_output=True, text=True)
            text = run.stdout+run.stderr
            pcm = re.findall(r'whole-song MPT/MPD oracle: (\d+) frames', run.stdout)
            control = re.findall(r'control state, calls=(\d+).*stopped=([01]) boundary=([01])', run.stdout)
            good = (not run.returncode and len(pcm) == len(control) == 1 and
                    'original CPU writes/PCM/state, seek/reset' in run.stdout)
            if good and args.native_subsongs:
                good = (run.stdout.splitlines().count(f'Native subsong {song}/{len(starts)} start={start}') == 1
                        and run.stdout.splitlines().count(f'PASS: public subsong PCM frames={pcm[0]}') == 1)
            if good:
                calls, stopped, boundary = map(int, control[0])
                good = 0 < calls <= args.calls and (stopped or boundary or calls == args.calls)
            item = {'song': song, 'start_position': start, 'exit': run.returncode,
                    'status': 'compared' if good else 'playback-or-evidence-error', 'diagnostic': text}
            if good:
                item.update(calls=calls, frames=int(pcm[0]), stopped=bool(stopped), track0_boundary=bool(boundary))
            record['entries'].append(item)
        record['status'] = 'compared' if all(x['status'] == 'compared' for x in record['entries']) else 'playback-or-evidence-error'
        return record

    records = []
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        for i, record in enumerate(pool.map(check, files), 1):
            records.append(record)
            if i % 25 == 0:
                print(f'{i}/{len(files)} modules', flush=True)
    summary = {'modules': len(files), 'verified_modules': sum(r['status'] == 'compared' for r in records),
               'reference_entries': sum(len(r.get('reference_start_positions', [])) for r in records),
               'compared_entries': sum(x['status'] == 'compared' for r in records for x in r['entries']),
               'pcm_frames': sum(x.get('frames', 0) for r in records for x in r['entries'])}
    args.report.write_text(json.dumps({'summary': summary, 'calls': args.calls, 'rate': args.rate,
                                      'native_subsongs': args.native_subsongs, 'tools': tools, 'modules': records}, indent=2)+'\n')
    print(json.dumps(summary), flush=True)
    if summary['verified_modules'] != len(files):
        raise SystemExit(1)


if __name__ == '__main__':
    main()
