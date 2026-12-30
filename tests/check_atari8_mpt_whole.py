"""Public MPT-family playback against the local extracted corpus."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess


def run(item):
    path, bank = item
    if args.asapconv:
        from compare_atari8_mpt_whole import compare
        return compare(args.probe, args.asapconv, path, bank)
    cmd = [args.probe, args.mode, path, *bank]
    result = subprocess.run(cmd, text=True, capture_output=True)
    if result.returncode:
        raise SystemExit(f'{path}: {result.stderr}')
    print(result.stdout.strip(), flush=True)
    return int(result.stdout.split()[2])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('mode', choices=['open', 'sweep', 'full'])
    parser.add_argument('--mpt', type=Path, default=Path('build/mpt-corpus-audit/modules'))
    parser.add_argument('--samples', type=Path,
                        default=Path('build/mpt-native-corpus-audit/extracted/modules'))
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--asapconv', type=Path, help='measure full playback against ASAP (requires numpy)')
    args = parser.parse_args()
    if args.asapconv and args.mode != 'full':
        parser.error('--asapconv requires full')
    items = [(Path('tests/data/atari8/POKEY_1999.mpd'), [])]
    for path in sorted(args.mpt.glob('*.mpt')):
        if args.mode != 'full' or path.name.endswith(('__Mayhem_X.sap.mpt', '__Kaszel_1.sap.mpt',
                                                     '__Igor_Side_A.sap.mpt')):
            items.append((path, []))
    for path in sorted(args.samples.glob('*.md[12]')):
        banks = [p for p in (path.with_suffix('.d8'), path.with_suffix('.d15')) if p.is_file()]
        if len(banks) == 1 and (args.mode != 'full' or path.stem in ('0087', '0099', '0004')):
            items.append((path, banks))
    if len(items) != (641 if args.mode != 'full' else 7):
        raise SystemExit(f'Wrong corpus size: {len(items)}')
    with ThreadPoolExecutor(args.jobs) as pool:
        frames = sum(pool.map(run, items))
    print(f'PASS: {len(items)} inputs, {frames} declared frames')
