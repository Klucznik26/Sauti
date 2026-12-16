#!/usr/bin/env python3
"""Explicit pre-sampler MD1/MD2 PLAY vs external original MPT 2.4.

Original binary executes on Sauti CPU/POKEY, not an independent PCM core.
This verifies the mode-0 component, not ASAP's INIT interruption/dispatcher.
"""
import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

from probe_atari8_mpt_sequence_reference import envelope_fixture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('player', type=Path)
    parser.add_argument('labels', type=Path)
    args = parser.parse_args()
    fixtures = [('random', envelope_fixture(123, action=7, slot=2)),
                ('bass-filter', envelope_fixture(456, audctl=0x16)),
                ('stop', envelope_fixture(789, stop=True))]
    # Instrument 31 is conventional before TYPSMP changes to 1/2.
    data = bytearray(envelope_fixture(234, action=7))
    for channel in range(4):
        position = struct.unpack_from('<H', data, 0x46+channel*2)[0]-0x4000+6
        data[position] = 0x5f
    fixtures.append(('instrument31', bytes(data)))
    cases = frames = 0
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-mode0-') as name:
        path = Path(name) / 'mode0.mpt'
        for label, data in fixtures:
            path.write_bytes(data)
            for variant in ('md1', 'md2'):
                for refresh in (False, True):
                    for ntsc in (False, True):
                        for rate in (8000, 44100, 192000):
                            env = os.environ.copy()
                            for key in ('MPT_AUTOMATIC_PLAYER', 'MPT_ENGINE_PCM_REFRESH',
                                        'MPT_ENGINE_PCM_NTSC', 'MPT_AUTOMATIC_SCANLINES'):
                                env.pop(key, None)
                            env['MPT_MODE0_STARTUP'] = '1'
                            env['MPT_ENGINE_PCM_GRID'] = '1'
                            env['MPT_ENGINE_PCM_RATE'] = str(rate)
                            if refresh:
                                env['MPT_ENGINE_PCM_REFRESH'] = '1'
                            if ntsc:
                                env['MPT_ENGINE_PCM_NTSC'] = '1'
                            result = subprocess.run(
                                [str(args.probe.resolve()), str(args.player.resolve()),
                                 str(args.labels.resolve()), variant, str(path), '32'],
                                env=env, capture_output=True, text=True)
                            context = f'{label} {variant} refresh={refresh} ntsc={ntsc} rate={rate}'
                            if result.returncode:
                                raise SystemExit(f'{context}:\n{result.stdout}{result.stderr}')
                            match = re.search(r'explicit pre-sampler mode-0 \w+: (\d+) calls, (\d+) exact PCM frames', result.stdout)
                            if not match or int(match[1]) < 3 or int(match[2]) == 0:
                                raise SystemExit(f'missing mode-0 oracle: {context}\n{result.stdout}')
                            frames += int(match[2])
                            cases += 1
            print(f'PASS: pre-sampler MD1/MD2 {label}, raw/refresh, PAL/NTSC, 8/44.1/192 kHz', flush=True)
    print(f'PASS: pre-sampler mode-0 original-player oracle: {cases} cases, {frames} exact PCM frames')


if __name__ == '__main__':
    main()
