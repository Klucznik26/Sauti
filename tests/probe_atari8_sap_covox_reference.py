#!/usr/bin/env python3
"""Optional independent ASAP COVOX activity/routing oracle, not PCM equality.

Each original synthetic fixture drives only one DAC. COVOX alone must imply
stereo; DACs 0/3 route left and 1/2 right, including D600-page mirrors.
Midpoint writes must stay silent. Identical DACs on either side must produce
identical channel waveforms within each renderer, without phase alignment.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import wave


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixtures', type=Path)
    p.add_argument('asapconv', type=Path)
    p.add_argument('renderer', type=Path)
    p.add_argument('output', type=Path)
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    records, pairs = [], {}
    for kind in 'BCDS':
        for dac in range(4):
            for ntsc in range(2):
                for audible in range(2):
                    source = args.fixtures / f'{kind}-{dac}-{ntsc}-{audible}.sap'
                    record = dict(fixture=source.name, sha256=hashlib.sha256(source.read_bytes()).hexdigest(), renders={})
                    records.append(record)
                    for name, tool in [('asap', args.asapconv), ('sauti', args.renderer)]:
                        target = args.output / f'{source.stem}-{name}.wav'
                        command = ([str(tool.resolve()), '-R', '48000', '-o', str(target), '-t', '00:00.080', str(source)]
                                   if name == 'asap' else
                                   [str(tool.resolve()), str(source), str(target), '80', '--milliseconds'])
                        subprocess.run(command, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
                        with wave.open(str(target), 'rb') as wav:
                            channels, frames = wav.getnchannels(), wav.getnframes()
                            assert channels == 2 and frames == 3840 and wav.getsampwidth() == 2 and wav.getframerate() == 48000, (source, name, channels, frames)
                            pcm = struct.unpack('<' + 'h' * frames * channels, wav.readframes(frames))
                        side = 0 if dac in (0, 3) else 1
                        driven, quiet = pcm[side::2], pcm[1-side::2]
                        assert not any(quiet), (source, name, 'leaking inactive side')
                        active = sum(sample != 0 for sample in driven)
                        assert active > 0 if audible else active == 0, (source, name, active)
                        # DAC 0 == DAC 3, DAC 1 == DAC 2: equal routing and
                        # gain without comparing different renderer filters.
                        key = (kind, ntsc, audible, name, side)
                        if key in pairs:
                            assert driven == pairs[key], (source, name, 'unequal paired DACs')
                        else:
                            pairs[key] = driven
                        record['renders'][name] = dict(frames=frames, active=active, side=side,
                                                      peak=max(map(abs, pcm)), sha256=hashlib.sha256(target.read_bytes()).hexdigest())
    def fingerprint(path):
        return dict(path=str(path.resolve()), sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    report = dict(scope='COVOX activity/routing/midpoint/paired-DAC equality; not PCM equivalence or analog gain calibration', fixtures=records,
                  tools={name: fingerprint(tool) for name, tool in [('asapconv', args.asapconv), ('sauti', args.renderer), ('probe', Path(__file__))]})
    (args.output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: {len(records)} SAP-B/C/D/S COVOX fixtures, ASAP/Sauti midpoint/activity/stereo/routing/paired DACs')


if __name__ == '__main__':
    main()
