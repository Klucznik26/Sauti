#!/usr/bin/env python3
"""Compare available MPT/MPD files with an externally supplied MPT 2.4 player.

A bounded playback window is not a proof of song length or analog fidelity.
No external player or music is bundled. Runs the native whole-song oracle,
including PCM/state/seek/reset, against original code on the SAP machine.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('player', type=Path)
    parser.add_argument('labels', type=Path)
    parser.add_argument('music', type=Path, nargs='+')
    parser.add_argument('--variant', choices=('mpt', 'mpd'), default='mpt')
    parser.add_argument('--calls', type=int, default=20000)
    parser.add_argument('--rate', type=int, default=8000)
    parser.add_argument('--start', type=int, default=0)
    parser.add_argument('--ntsc', action='store_true')
    args = parser.parse_args()
    if not 1 <= args.calls <= 100000 or not 8000 <= args.rate <= 192000 or not 0 <= args.start < 128:
        parser.error('invalid call budget, rate or start position')
    env = os.environ.copy()
    env.update(MPT_AUTOMATIC_PLAYER='1', MPT_ENGINE_PCM_REFRESH='1', MPT_ENGINE_PCM_RATE=str(args.rate))
    env.pop('MPT_AUTOMATIC_SCANLINES', None)
    env.pop('MPT_ENGINE_PCM_NTSC', None)
    if args.ntsc:
        env['MPT_ENGINE_PCM_NTSC'] = '1'
    total = 0
    for path in args.music:
        command = [str(args.probe.resolve()), str(args.player.resolve()), str(args.labels.resolve()),
                   args.variant, str(path.resolve()), str(args.calls), str(args.start), '--track-end']
        result = subprocess.run(command, env=env, capture_output=True, text=True)
        match = re.search(r'whole-song MPT/MPD oracle: (\d+) frames', result.stdout)
        control = re.search(r'control state, calls=(\d+).*stopped=(\d+) boundary=(\d+)', result.stdout)
        if result.returncode or not match or not control or 'original CPU writes/PCM/state, seek/reset' not in result.stdout:
            raise SystemExit(f'{path}:\n{result.stdout}{result.stderr}')
        ended = bool(int(control[2]) or int(control[3]))
        if not ended and int(control[1]) != args.calls:
            raise SystemExit(f'{path}: unexpectedly short playback window\n{result.stdout}')
        total += int(match[1])
        print(f'PASS: {path.name}: calls={control[1]} exact_frames={match[1]} '
              f'end={"STOP/track0" if ended else "call-window-only"}', flush=True)
    print(f'PASS: external MPT/MPD files: {len(args.music)} files, {total} exact frames; '
          'bounded windows do not establish loop/subsong/duration completeness')


if __name__ == '__main__':
    main()
