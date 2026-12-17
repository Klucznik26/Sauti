#!/usr/bin/env python3
"""Original MPT instructions versus explicit external instrument views.

External player supplied by caller; synthetic wire and resource data only.
This uses the Sauti CPU/renderer, not an external analog PCM reference.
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
    for name in ('probe', 'player', 'labels'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    count = total = stopped = public_count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-memory-') as name:
        root = Path(name); music = root/'music.mpt'; memory = root/'instrument.bin'
        for profile in ('zero', 'filter', 'random'):
            for stop in (False, True):
                original = bytearray(envelope_fixture(12345, action=7 if profile == 'random' else 0,
                                                     slot=7, stop=stop, audctl=0x64 if profile == 'filter' else 0x10))
                base = struct.unpack_from('<H', original, 2)[0]
                address = struct.unpack_from('<H', original, 6)[0]
                offset = address-base+6
                data = bytes(48) if profile == 'zero' else bytes(original[offset:offset+48])
                assert len(data) == 48
                memory.write_bytes(data)
                struct.pack_into('<H', original, 8, address)  # Internal alias retains the track-3 boundary.
                for external in (0x9000, 0x90f1, 0xffd0):
                    struct.pack_into('<H', original, 6, external); music.write_bytes(original)
                    for variant in ('mpt', 'mpd'):
                        for ntsc in (False, True):
                            for refresh in (False, True):
                                for rate in (8000, 48000):
                                    env = os.environ.copy()
                                    env.update(MPT_AUTOMATIC_PLAYER='1', MPT_ENGINE_PCM_RATE=str(rate))
                                    for key in ('MPT_ENGINE_PCM_REFRESH', 'MPT_ENGINE_PCM_NTSC', 'MPT_MODE0_STARTUP', 'MPT_AUTOMATIC_SCANLINES', 'MPT_PUBLIC_INSTRUMENT_MEMORY'):
                                        env.pop(key, None)
                                    if ntsc:
                                        env['MPT_ENGINE_PCM_NTSC'] = '1'
                                    if refresh:
                                        env['MPT_ENGINE_PCM_REFRESH'] = '1'
                                        env['MPT_PUBLIC_INSTRUMENT_MEMORY'] = '1'
                                    command = [str(args.probe.resolve()), str(args.player.resolve()), str(args.labels.resolve()),
                                               variant, str(music), '16', '0', '--instrument-memory', hex(external), str(memory)]
                                    run = subprocess.run(command, env=env, capture_output=True, text=True)
                                    pcm = re.findall(r'whole-song MPT/MPD oracle: (\d+) frames', run.stdout)
                                    control = re.findall(r'control state, calls=(\d+).*stopped=([01]) boundary=([01])', run.stdout)
                                    context = f'{profile} stop={stop} {external:#x} {variant} ntsc={ntsc} refresh={refresh} rate={rate}'
                                    public = re.findall(r'public MPT instrument-memory oracle: (\d+) frames', run.stdout)
                                    if run.returncode or len(pcm) != 1 or public != (pcm if refresh else []) or len(control) != 1 or bool(int(control[0][1])) != stop:
                                        raise SystemExit(f'{context}:\n{run.stdout}{run.stderr}')
                                    total += int(pcm[0]); count += 1; stopped += stop; public_count += refresh
    print(f'PASS: MPT external instrument CPU oracle: {count} configurations, {total} exact PCM frames, '
          f'{stopped} natural STOPs, {public_count} public refreshed SDK configurations; zero/filter/RANDOM resources, page/64K boundaries, MPT/MPD, PAL/NTSC, '
          'raw/refresh, two output rates, writes/cycles/state, public SDK, reset/early/late seek')


if __name__ == '__main__':
    main()
