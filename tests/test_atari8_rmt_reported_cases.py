#!/usr/bin/env python3
"""Check five reported v1 maps using external, hash-pinned music fixtures."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('corpus', type=Path)
    parser.add_argument('list_subsongs', type=Path)
    parser.add_argument('--sdk-host', type=Path,
                        help='also check public SDK default maps and PCM lifecycle')
    parser.add_argument('--player', type=Path, help='check player selection and PCM against explicit lines')
    parser.add_argument('--legacy-control', action='store_true',
                        help='run the historical scanner; expected to fail this regression')
    args = parser.parse_args()
    cases = json.loads(Path(__file__).with_name('rmt_v1_reported_cases.json').read_text())
    for name, case in cases.items():
        path = args.corpus / name
        if hashlib.sha256(path.read_bytes()).hexdigest() != case['sha256']:
            raise SystemExit(f'FAIL: fixture hash: {name}')
        command = [str(args.list_subsongs.resolve()), str(path)]
        if not args.legacy_control:
            command.append('--recover')
        result = subprocess.run(command, capture_output=True, text=True)
        expected = [len(case['lines']), *case['lines']]
        if result.returncode or result.stdout.split() != list(map(str, expected)):
            raise SystemExit(f'FAIL: {name}: exit={result.returncode} '
                             f'output={result.stdout!r} error={result.stderr!r}')
        if args.player:
            subprocess.run([str(args.player.resolve()), str(path), *map(str, case["lines"])], check=True)
        if args.sdk_host:
            host = str(args.sdk_host.resolve())
            listed = subprocess.run([host, '--list', str(path)],
                                    capture_output=True, text=True, check=True)
            if listed.stdout.split() != list(map(str, expected)):
                raise SystemExit(f'FAIL: SDK default map: {name}: {listed.stdout!r}')
            subprocess.run([host, str(path), *map(str, case['lines'])], check=True)
    print('PASS: five hash-pinned RMT v1 modules, 11 recovered entries')


if __name__ == '__main__':
    main()
