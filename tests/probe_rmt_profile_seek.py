"""Check the default player order and exact seeks against validated v1 PLAY lines."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess
import re

from summarize_rmt_play import summarize


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('corpus', 'full', 'original', 'probe', 'output'):
        parser.add_argument(key, type=Path)
    parser.add_argument('--jobs', type=int, default=10, choices=range(1, 17))
    parser.add_argument('--checkpoint', action='store_true', help='test the 10-second cache in the default profile')
    args = parser.parse_args()
    manifest = Path(__file__).with_name('rmt_original_drivers.json')
    pins = {str(p): digest(p) for p in (args.full, args.original, args.probe, manifest, Path(__file__))}
    full = json.loads(args.full.read_bytes())
    totals = summarize(full, json.loads(args.original.read_bytes()), manifest)
    cases = {k.replace('/', '__').replace('.sap', '.rmt'): v['entries']
             for k, v in json.loads(manifest.read_bytes()).items()}
    if {p.name for p in args.corpus.glob('*.rmt')} != {m['module'] for m in full['modules']}:
        raise ValueError('corpus differs from PLAY report')

    def check(task):
        module, mapped = task
        name = module['module']
        path = args.corpus/name
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != module['sha256'] or data[13] != 1:
            raise ValueError('different module: '+name)
        base = int.from_bytes(data[2:4], 'little')
        if mapped:
            end = int.from_bytes(data[4:6], 'little')
            entries = cases[name]
            lines = [line for _, line in entries]
            bounds = sorted({address for address, _ in entries} | {end+1})
            limits = dict(zip(bounds, bounds[1:]))
            args_map = [f'{a:04X}-{limits[a]-1:04X}:{line}' for a, line in entries]
        elif name in cases:
            # Automatic discovery only sees the first segment in physical order.
            lines = sorted(line for address, line in cases[name] if address == base)
        else:
            lines = module['reference_start_lines']
        profiles = ['default', 'staggered', 'staggered-40']
        if data[6:10] == b'RMT4':
            profiles.append('staggered-41')
        elif data[6:10] != b'RMT8':
            raise ValueError('unexpected layout: '+name)
        if args.checkpoint:
            profiles = ['default']
        expected = [f'PASS player subsong {i} line {line} profile {profile}'
                    for profile in profiles for i, line in enumerate(lines)]
        mode = '--mapped-profiles' if mapped else '--profiles'
        arguments = args_map if mapped else list(map(str, lines))
        flags = ['--checkpoint'] if args.checkpoint else []
        result = subprocess.run([args.probe.resolve(), *flags, mode, path, *arguments],
                                text=True, capture_output=True, timeout=300)
        output = result.stdout.splitlines()
        frames = [int(m[1]) for row in output[::2] if (m := re.fullmatch(r'SEEK 3 frames (\d+)', row))]
        limit = 24576
        if args.checkpoint:
            limit = 480257
            frames = [int(m[2]) for row in output[::2]
                      if (m := re.fullmatch(r'CHECKPOINT (hit|short) frames (\d+)', row))
                      and (m[1] == 'hit') == (int(m[2]) > 480000)]
        ok = (bool(expected) and not result.returncode and output[1::2] == expected
              and len(output) == 2*len(expected) and len(frames) == len(expected)
              and all(0 < n <= limit for n in frames))
        if not ok:
            print(name, result.returncode, result.stderr[-400:], flush=True)
        return dict(module=name, mapped=mapped, frames=frames, lines=lines, profiles=profiles, passed=ok,
                    combinations=len(expected), error=result.stderr if not ok else '')

    with ThreadPoolExecutor(args.jobs) as pool:
        tasks = [(m, False) for m in full['modules']]
        tasks.extend((m, True) for m in full['modules'] if m['module'] in cases)
        rows = list(pool.map(check, tasks))
    if any(digest(Path(p)) != h for p, h in pins.items()):
        raise ValueError('inputs changed')
    count = sum(len(r['lines']) for r in rows if not r['mapped'])
    covered = sum(len(r['lines']) for r in rows if r['mapped'] or r['module'] not in cases)
    if covered != totals['entries']:
        raise ValueError('incomplete PLAY coverage')
    passed = sum(r['combinations'] for r in rows if r['passed'])
    failed = sum(not r['passed'] for r in rows)
    with args.output.open('x') as out:
        json.dump(dict(inputs=pins, checkpoint=args.checkpoint, play_entries=totals['entries'], default_entries=count,
                       passed_combinations=passed, failed_modules=failed, rows=rows), out, indent=2)
    print(len(full['modules']), 'modules', count, 'entries', passed, 'combinations', failed, 'failed modules')
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
