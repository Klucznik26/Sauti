#!/usr/bin/env python3
"""Optional SAP-B/C GTIA activity oracle. Not a bit-exact PCM comparison.

Uses a separately obtained ASAP converter; no reference code is bundled.
Fixtures contain no POKEY writes. Both renderers must produce sound only
when CONSOL bit 3 changes, with identical left/right signals in stereo.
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
    records = []
    for kind in 'BC':
        for stereo in range(2):
            for ntsc in range(2):
                for audible in range(2):
                    source = args.fixtures / f'{kind}-{stereo}-{ntsc}-{audible}.sap'
                    record = dict(fixture=source.name, sha256=hashlib.sha256(source.read_bytes()).hexdigest(), renders={})
                    records.append(record)
                    for name, tool in [('asap', args.asapconv), ('sauti', args.renderer)]:
                        target = args.output / f'{source.stem}-{name}.wav'
                        command = ([str(tool.resolve()), '-R', '48000', '-o', str(target), '-t', '00:00.080', str(source)]
                                   if name == 'asap' else
                                   [str(tool.resolve()), str(source), str(target), '80', '--milliseconds'])
                        subprocess.run(command, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
                        with wave.open(str(target), 'rb') as wav:
                            channels, frames = wav.getnchannels(), wav.getnframes()
                            assert wav.getsampwidth() == 2, (source, name, 'sample width')
                            assert frames > 0 and wav.getframerate() == 48000, (source, name, 'empty/wrong rate')
                            pcm = struct.unpack('<' + 'h' * frames * channels, wav.readframes(frames))
                        assert channels == stereo + 1 and frames == 3840, (source, name, channels, frames)
                        left = pcm[::channels]
                        active = sum(sample != 0 for sample in left)
                        assert (active > frames // 2 if audible else active == 0), (source, name, active)
                        if stereo:
                            assert left == pcm[1::2], (source, name, 'channel routing')
                        record['renders'][name] = dict(frames=frames, active=active, peak=max(map(abs, pcm)),
                                                      sha256=hashlib.sha256(target.read_bytes()).hexdigest())
    def fingerprint(path):
        return dict(path=str(path.resolve()), sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    report = dict(scope='GTIA activity and channel routing; not PCM equivalence', fixtures=records,
                  tools={name: fingerprint(tool) for name, tool in
                         [('asapconv', args.asapconv), ('sauti', args.renderer), ('probe', Path(__file__))]})
    (args.output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: {len(records)} SAP-B/C fixtures, ASAP/Sauti GTIA-only activity and channel routing')


if __name__ == '__main__':
    main()
