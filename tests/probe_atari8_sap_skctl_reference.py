#!/usr/bin/env python3
"""Check $03/$23 equivalence in an external ASAP; no Sauti/ASAP PCM claim.

Generate own fixtures with test_atari8_sap_skctl DIR first. They have no
SEROUT, serial IRQs or external input. The output directory must be new.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import wave


def fingerprint(path):
    return {'path': str(path.resolve()), 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixtures', type=Path)
    p.add_argument('asapconv', type=Path)
    p.add_argument('output', type=Path)
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    records = []
    for kind in 'BC':
        for stereo in range(2):
            for ntsc in range(2):
                for location in range(1, 4):
                    pair, sources, waves = [], [], []
                    for serial in range(2):
                        source = args.fixtures / f'{kind}-{stereo}-{ntsc}-{location}-{serial}.sap'
                        target = args.output / f'{source.stem}.wav'
                        run = subprocess.run([str(args.asapconv.resolve()), '-o', str(target.resolve()),
                                              '-t', '00:00.120', '-R', '8000', '-s', '1', str(source.resolve())],
                                             capture_output=True, check=True)
                        (args.output / f'{source.stem}.log').write_bytes(run.stdout + run.stderr)
                        with wave.open(str(target), 'rb') as w:
                            shape = (w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes())
                            pcm = w.readframes(w.getnframes())
                        if shape != (stereo + 1, 2, 8000, 960) or len(pcm) != 960 * (stereo + 1) * 2 or not any(pcm):
                            raise ValueError(f'wrong shape, truncation or silent fixture: {source}')
                        sources.append(fingerprint(source)); waves.append(fingerprint(target)); pair.append(pcm)
                    if pair[0] != pair[1]:
                        raise ValueError(f'ASAP $03/$23 differs: {kind}, stereo={stereo}, ntsc={ntsc}, location={location}')
                    records.append(dict(kind=kind, stereo=stereo, ntsc=ntsc, location=location,
                                        frames=960, pcm_sha256=hashlib.sha256(pair[0]).hexdigest(),
                                        sources=sources, waves=waves))
    report = dict(scope='ASAP $03/$23 equivalence; no Sauti/ASAP waveform equality or serial transfer claim',
                  records=records, tools={'asapconv': fingerprint(args.asapconv), 'probe': fingerprint(Path(__file__))})
    (args.output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: original ASAP: {len(records)} SKCTL pairs, {sum(r["frames"] for r in records)} frames per setting')


if __name__ == '__main__':
    main()
