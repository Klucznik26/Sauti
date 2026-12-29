"""Check local canonical LZSS corpora against C012294 and both adapter resets."""
import argparse
import hashlib
from pathlib import Path
import re

from probe_atari8_lzss_songs import run


def check(args, folder, clock):
    raw = folder / 'expected.raw'
    data = raw.read_bytes()
    rows, rest = divmod(len(data), 9)
    if rest or not 1 <= rows <= 30000:
        raise SystemExit(f'Invalid row count for {raw}')
    cycles = rows * 114 * (262 if clock == 'ntsc' else 312)
    frames = cycles * 8000 // (1789773 if clock == 'ntsc' else 1773447)
    proof = run([args.bin / 'reference', raw, clock])
    prefix = f'PASS {clock} rows={rows} cycles={cycles} frames={frames}'
    if not re.fullmatch(prefix + r' peak=[0-7] rms=[0-9]+\.[0-9]+', proof):
        raise SystemExit(f'Incomplete model results: {proof}')
    print(folder, hashlib.sha256(data).hexdigest(), proof, flush=True)
    count = 0
    for profile, off, length, minimum in [('lzss8', 4, 4, 2), ('lzss12', 7, 5, 2),
                                          ('lzss16', 8, 8, 1), ('custom', 10, 6, 3)]:
        for version in ('current', 'legacy'):
            for tail in ('normal', 'exact'):
                packed = folder / f'{profile}-{version}-{tail}' / 'input.lzss'
                params = [packed, raw, off, length, minimum, version, tail]
                evidence = run([args.native, *params])
                expected = (f'PASS: custom registers offset={off} length={length} minimum={minimum} '
                            f'legacy={int(version=="legacy")} exact={int(tail=="exact")} frames={rows}')
                if evidence != expected:
                    raise SystemExit(f'Incomplete register results: {evidence}')
                adapters = 1 if profile == 'custom' else 3
                for host in (args.host, args.bin / 'host'):
                    evidence = run([host, *params, clock, profile])
                    if evidence != (f'PASS: song {clock} {profile} {version} {tail} '
                                    f'rows={rows} frames={frames} adapters={adapters}'):
                        raise SystemExit(f'Incomplete adapter results: {evidence}')
                count += adapters
    if raw.read_bytes() != data:
        raise SystemExit(f'Changed source: {raw}')
    print(f'PASS {folder} streams=16 adapters_per_reset={count} frames_per_reset={frames*count}', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('bin', type=Path, help='build_atari8_lzss_reference.sh output')
    parser.add_argument('native', type=Path, help='custom register comparator')
    parser.add_argument('host', type=Path, help='ordinary custom regression host')
    parser.add_argument('clock', choices=['pal', 'ntsc'])
    parser.add_argument('folders', nargs='+', type=Path)
    args = parser.parse_args()
    if args.host.samefile(args.bin / 'host'):
        parser.error('Supply a separate host with production reset')
    for folder in args.folders:
        check(args, folder, args.clock)
