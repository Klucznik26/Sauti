#!/usr/bin/env python3
"""Whole-song native MPT/MPD vs externally supplied original MPT 2.4.

No player/music bytes bundled. Probe executes the original on the SAP CPU,
while the native player independently plans INIT/PLAY/RANDOM and PCM.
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
    total = cases = skipped = 0
    fixtures = [('stop', envelope_fixture(12345, action=5, stop=True, audctl=0x10), 0, False),
                ('switch', envelope_fixture(4321, action=5, switch=True, audctl=0x10), 0, False)]
    finite = bytearray(envelope_fixture(777, action=5, stop=True, audctl=0x10))
    for channel in range(4):
        finite[0x1d0+8*channel:0x1d8+8*channel] = bytes((channel, 0))*4
    fixtures.append(('finite', bytes(finite), 1, True))
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-player-') as name:
        path = Path(name) / 'music.mpt'
        for label, data, start, finite_end in fixtures:
            path.write_bytes(data)
            for refresh in (False, True):
                for variant in ('mpt', 'mpd'):
                    for ntsc in (False, True):
                        for rate in (8000, 44100, 192000):
                            for fast in (False, True):
                                env = os.environ.copy()
                                env['MPT_AUTOMATIC_PLAYER'] = '1'
                                env['MPT_ENGINE_PCM_RATE'] = str(rate)
                                for key, enabled in (('MPT_ENGINE_PCM_REFRESH', refresh),
                                                     ('MPT_ENGINE_PCM_NTSC', ntsc)):
                                    env.pop(key, None)
                                    if enabled:
                                        env[key] = '1'
                                env.pop('MPT_AUTOMATIC_SCANLINES', None)
                                if fast:
                                    env['MPT_AUTOMATIC_SCANLINES'] = '1'
                                command = [str(args.probe.resolve()), str(args.player.resolve()),
                                           str(args.labels.resolve()), variant, str(path), '32', str(start)]
                                if finite_end:
                                    command.append('--track-end')
                                result = subprocess.run(command, env=env, capture_output=True, text=True)
                                context = f'{label} {variant} refresh={refresh} ntsc={ntsc} rate={rate} fast={fast}'
                                if result.returncode:
                                    raise SystemExit(f'{context}:\n{result.stdout}{result.stderr}')
                                match = re.search(r'whole-song MPT/MPD oracle: (\d+) frames, (\d+)-line grid, (\d+) skipped entries', result.stdout)
                                if not match or (int(match[3]) > 0) != fast:
                                    raise SystemExit(f'missing/wrong oracle: {context}\n{result.stdout}')
                                if 'original CPU writes/PCM/state, seek/reset' not in result.stdout:
                                    raise SystemExit(f'missing seek/reset oracle: {context}\n{result.stdout}')
                                if label == 'finite' and 'boundary=1' not in result.stdout:
                                    raise SystemExit(f'missing finite EOF: {context}\n{result.stdout}')
                                if label == 'stop' and 'stopped=1' not in result.stdout:
                                    raise SystemExit(f'missing STOP: {context}\n{result.stdout}')
                                total += int(match[1])
                                skipped += int(match[3])
                                cases += 1
            print(f'PASS: whole-song {label} PCM/state; PAL/NTSC, MPT/MPD, raw/refresh, 8/44.1/192 kHz, regular/overrun grid', flush=True)
    print(f'PASS: original whole-song MPT/MPD oracle: {cases} cases, {total} exact frames, {skipped} skipped grid entries')


if __name__ == '__main__':
    main()
