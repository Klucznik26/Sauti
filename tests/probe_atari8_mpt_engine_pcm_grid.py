#!/usr/bin/env python3
"""Compare engine PCM across PAL/NTSC MPT/MPD grid gaps using a local player.

Supply the compiled sequence-reference probe and external mpt.obx/mpt.labels.
The fixture is original generated data; no upstream player bytes are bundled.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
from probe_atari8_mpt_sequence_reference import envelope_fixture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('player', type=Path)
    parser.add_argument('labels', type=Path)
    args = parser.parse_args()
    total = 0
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-pcm-grid-') as name:
        path = Path(name) / 'music.mpt'
        path.write_bytes(envelope_fixture(12345, action=5, mode=3, amount=4, audctl=0x10))
        for variant in ('mpt', 'mpd'):
            for ntsc in (False, True):
                for rate in (8000, 44100, 192000):
                    env = os.environ.copy()
                    env['MPT_ENGINE_PCM_RATE'] = str(rate)
                    env['MPT_ENGINE_PCM_GRID'] = '1'
                    if ntsc:
                        env['MPT_ENGINE_PCM_NTSC'] = '1'
                    else:
                        env.pop('MPT_ENGINE_PCM_NTSC', None)
                    result = subprocess.run([str(args.probe.resolve()), str(args.player.resolve()),
                                             str(args.labels.resolve()), variant, str(path), '64'],
                                            env=env, capture_output=True, text=True)
                    if result.returncode:
                        raise SystemExit(f'{variant} ntsc={ntsc} rate={rate}:\n{result.stdout}{result.stderr}')
                    match = re.search(r'original MPT/MPD engine PCM: (\d+) frames', result.stdout)
                    if not match:
                        raise SystemExit(f'missing PCM comparison:\n{result.stdout}')
                    if 'PASS: native MPT/MPD INIT sound:' not in result.stdout:
                        raise SystemExit(f'missing native INIT sound comparison:\n{result.stdout}')
                    if 'PASS: native MPT/MPD control prefix:' not in result.stdout:
                        raise SystemExit(f'missing native control timing comparison:\n{result.stdout}')
                    if 'PASS: native MPT/MPD instrument clock:' not in result.stdout:
                        raise SystemExit(f'missing native instrument timing check:\n{result.stdout}')
                    if 'PASS: native MPT/MPD PLAY PCM:' not in result.stdout:
                        raise SystemExit(f'missing native PLAY PCM/RANDOM check:\n{result.stdout}')
                    if 'MPT_ENGINE_PCM_REFRESH' in os.environ and 'PASS: native MPT/MPD refresh clock:' not in result.stdout:
                        raise SystemExit(f'missing native refresh timing check:\n{result.stdout}')
                    total += int(match.group(1))
                    print(f'PASS: {variant} ntsc={ntsc} rate={rate} frames={match.group(1)}', flush=True)
    print(f'PASS: MPT/MPD PCM grid: 12 configurations, 768 PLAY calls, {total} exact frames, '
          'paired bass and 312/156-line intervals; native write/return timing and own RANDOM')


if __name__ == '__main__':
    main()
