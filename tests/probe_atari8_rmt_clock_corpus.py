#!/usr/bin/env python3
"""Count sampled AUDCTL slow-divider changes in a local RMT corpus.

This inspects RMT player register snapshots, not the original SAP driver or
within-frame writes. Input modules and any extracted music stay local.
"""
import argparse
import concurrent.futures
import subprocess
from pathlib import Path


def inspect_rows(text, frames):
    previous = None
    seen_15khz = False
    switches = 0
    rows = text.splitlines()
    if len(rows) != frames:
        raise ValueError(f'expected {frames} rows, got {len(rows)}')
    channels = None
    for index, line in enumerate(rows):
        parts = line.split()
        if len(parts) not in (10, 19) or parts[0] != str(index):
            raise ValueError(f'invalid register row {index}')
        values = [int(value, 16) for value in parts[1:]]
        if any(value < 0 or value > 255 for value in values):
            raise ValueError(f'invalid register byte in row {index}')
        if channels is None:
            channels = len(values)
        elif len(values) != channels:
            raise ValueError(f'channel count changed in row {index}')
        bits = tuple(values[position] & 1 for position in range(8, channels, 9))
        seen_15khz |= any(bits)
        if previous is not None and bits != previous:
            switches += 1
        previous = bits
    return seen_15khz, switches


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('corpus', type=Path)
    parser.add_argument('dump', type=Path)
    parser.add_argument('--frames', type=int, default=1000)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--list', action='store_true', help='list modules with sampled divider changes')
    args = parser.parse_args()
    if not args.corpus.is_dir() or not 1 <= args.frames <= 15000 or not 1 <= args.jobs <= 32:
        parser.error('corpus must exist; frames must be 1..15000 and jobs 1..32')
    modules = sorted(path for path in args.corpus.rglob('*')
                     if path.is_file() and path.suffix.lower() == '.rmt')
    if not modules:
        parser.error('corpus contains no RMT modules')
    dump = args.dump.resolve()

    def inspect(path):
        try:
            result = subprocess.run([str(dump), str(path), str(args.frames), '--logical'],
                                    capture_output=True, text=True, check=True)
            seen, switches = inspect_rows(result.stdout, args.frames)
            return path, seen, switches, None
        except (OSError, ValueError, subprocess.CalledProcessError) as exc:
            return path, False, 0, str(exc)

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(inspect, modules))
    failures = [(path, error) for path, _, _, error in results if error is not None]
    valid = [(path, seen, switches) for path, seen, switches, error in results if error is None]
    changed = [(path, switches) for path, _, switches in valid if switches]
    print(f'modules={len(modules)} checked={len(valid)} errors={len(failures)} '
          f'15khz_used={sum(seen for _, seen, _ in valid)} '
          f'divider_switch_modules={len(changed)} '
          f'sampled_switch_intervals={sum(count for _, count in changed)}')
    if args.list:
        for path, count in changed:
            print(f'{path.relative_to(args.corpus)}: {count}')
    for path, error in failures:
        print(f'ERROR {path.relative_to(args.corpus)}: {error}')
    if failures:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
