#!/usr/bin/env python3
"""Regression: Odyssey v1 must play its whole control cycle.

5187 logical frames of introduction, then a 12560-frame loop. 18000 rows
pass the loop join. External music is not bundled. This is not an
independent PCM comparison.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module', type=Path)
    parser.add_argument('register_dump', type=Path,
                        help='binary built from dump_atari8_rmt_registers.c')
    args = parser.parse_args()
    digest = hashlib.sha256(args.module.read_bytes()).hexdigest()
    if digest != 'de0bb81ddb52bc39d894de4bde206ae4682750e1b1e85dc94c0db815e7971a90':
        raise SystemExit('FAIL: external Odyssey fixture SHA-256 differs')
    run = subprocess.run([str(args.register_dump.resolve()),
                          str(args.module.resolve()), '18000', '--logical',
                          '--start-line', '0'], capture_output=True, text=True)
    rows = run.stdout.splitlines()
    if run.returncode or len(rows) != 18000:
        raise SystemExit(f'FAIL: Odyssey: exit={run.returncode}, '
                         f'rows={len(rows)}/18000\n{run.stderr}')
    print('PASS: Odyssey plays 18000 logical rows, through the loop join; '
          'not an independent PCM comparison')


if __name__ == '__main__':
    main()
