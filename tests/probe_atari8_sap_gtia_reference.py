#!/usr/bin/env python3
"""Optional SAP-B/C GTIA activity oracle. Not a bit-exact PCM comparison.

Uses a separately obtained ASAP converter; no reference code is bundled.
Baseline fixtures contain no POKEY writes. Both renderers must produce sound only
when CONSOL bit 3 changes, with identical left/right signals in stereo.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import wave


def render(name, tool, source, target, channels):
    command = ([str(tool.resolve()), '-R', '48000', '-o', str(target), '-t', '00:00.080', str(source)]
               if name == 'asap' else
               [str(tool.resolve()), str(source), str(target), '80', '--milliseconds'])
    subprocess.run(command, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    with wave.open(str(target), 'rb') as wav:
        assert (wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()) == (
            channels, 2, 48000, 3840), (source, name)
        return struct.unpack('<' + 'h' * 3840 * channels, wav.readframes(3840))


def full_pokey(args):
    """Compare two otherwise identical players after the first video frame.
    Constant maximum volume on all four primary voices must not mask GTIA.
    """
    report = {}
    for name, tool in [('asap', args.asapconv), ('sauti', args.renderer)]:
        tracks = []
        for audible in range(2):
            data = bytearray((args.fixtures / f'B-0-0-{audible}.sap').read_bytes())
            image = data.index(b'\xff\xff') + 6
            assert data[image:image+3] == bytes.fromhex('4c 20 20')
            # Redirect INIT through unused padding, then resume normal INIT.
            data[image+1] = 9
            code = bytes.fromhex('a9 1f 8d 01 d2 8d 03 d2 8d 05 d2 8d 07 d2 4c 20 20')
            data[image+9:image+9+len(code)] = code
            source = args.output / f'full-{audible}.sap'
            source.write_bytes(data)
            target = args.output / f'{source.stem}-{name}.wav'
            tracks.append(render(name, tool, source, target, 1))
        delta = [abs(a-b) for a, b in zip(*tracks)][1200:]
        report[name] = dict(peak=max(delta), changed=sum(d != 0 for d in delta))
        assert report[name]['changed'] > len(delta)//2, report
    return report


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
                        channels = stereo + 1
                        pcm = render(name, tool, source, target, channels)
                        frames = len(pcm) // channels
                        left = pcm[::channels]
                        active = sum(sample != 0 for sample in left)
                        assert (active > frames // 2 if audible else active == 0), (source, name, active)
                        if stereo:
                            assert left == pcm[1::2], (source, name, 'channel routing')
                        record['renders'][name] = dict(frames=frames, active=active, peak=max(map(abs, pcm)),
                                                      sha256=hashlib.sha256(target.read_bytes()).hexdigest())
    def fingerprint(path):
        return dict(path=str(path.resolve()), sha256=hashlib.sha256(path.read_bytes()).hexdigest())
    report = dict(full_pokey=full_pokey(args), scope='GTIA activity and channel routing; not PCM equivalence', fixtures=records,
                  tools={name: fingerprint(tool) for name, tool in
                         [('asapconv', args.asapconv), ('sauti', args.renderer), ('probe', Path(__file__))]})
    (args.output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: {len(records)} SAP-B/C GTIA fixtures plus full-volume POKEY on/off comparison')


if __name__ == '__main__':
    main()
