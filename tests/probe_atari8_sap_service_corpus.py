#!/usr/bin/env python3
"""Run native diagnostic SAP-D stream/seek evidence for explicit subsongs.

Manifest CSV must contain file and song. Paths are relative to corpus root;
no external modules are bundled. This is native push/pull equivalence, not
an independent ASAP waveform comparison or a natural-end detector.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import subprocess
import wave


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('probe', type=Path)
    p.add_argument('corpus', type=Path)
    p.add_argument('manifest', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--rates', default='8000,48000')
    p.add_argument('--declared-time', action='store_true', help='render the complete selected TIME and verify its EOF boundary')
    p.add_argument('--asapconv', type=Path, help='independently verify TIME frame count with external ASAP WAV output')
    p.add_argument('--public-sdk', action='store_true', help='require public service-stack SDK evidence from probe_maktabasauti_sap_service')
    args = p.parse_args()
    if args.public_sdk and not args.declared_time:
        p.error('--public-sdk requires --declared-time')
    if args.asapconv and not args.declared_time:
        p.error('--asapconv requires --declared-time')
    rates = [int(x) for x in args.rates.split(',')]
    if not rates or any(x < 8000 or x > 192000 for x in rates):
        p.error('rates must be between 8000 and 192000')
    root = args.corpus.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    rows = list(csv.DictReader(args.manifest.open()))
    if not rows:
        p.error('empty manifest')
    report = []
    for index, row in enumerate(rows):
        source = (root / row['file']).resolve()
        if not source.is_relative_to(root):
            p.error('module path outside corpus root')
        song = int(row['song'])
        if song < 0 or song > 255:
            p.error('explicit zero-based song required')
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        for rate in rates:
            command = [str(args.probe.resolve()), str(source), str(song), str(rate)]
            if args.declared_time:
                command.append('--declared-time')
            result = subprocess.run(command,
                                    text=True, capture_output=True)
            log = args.output / f'{index:03d}-{rate}.log'
            log.write_text(result.stdout + result.stderr)
            match = re.search(r'song=(\d+) rate=(\d+), (\d+) exact PCM frames, (\d+) PLAYER calls, (\d+) missed deadlines, (\d+) unfinished services', result.stdout)
            if args.public_sdk and 'PASS: real SAP-D public service-stack:' not in result.stdout:
                raise SystemExit(f'missing public SDK evidence: {log}')
            if result.returncode or not match:
                raise SystemExit(f'failed {source.name} song {song} rate {rate}; see {log}')
            selected, actual_rate, frames, calls, missed, unfinished = map(int, match.groups())
            timing = re.search(r'duration_ms=(\d+) declared_eof=([01]) loop=([01])', result.stdout)
            if not timing:
                raise SystemExit(f'missing duration evidence: {log}')
            duration, declared, loop = map(int, timing.groups())
            if (selected, actual_rate, frames, declared) != (song, rate, duration*rate//1000, int(args.declared_time)) or (not declared and duration != 11000):
                raise SystemExit(f'invalid probe result: {log}')
            reference = None
            if args.asapconv:
                wav = args.output / f'{index:03d}-{rate}-asap.wav'
                external = subprocess.run([str(args.asapconv.resolve()), '-R', str(rate), '-s', str(song), '-o', str(wav.resolve()), str(source)],
                                          text=True, capture_output=True)
                (args.output / f'{index:03d}-{rate}-asap.log').write_text(external.stdout + external.stderr)
                if external.returncode:
                    raise SystemExit(f'ASAP failed for {source.name}: {external.stderr}')
                with wave.open(str(wav), 'rb') as w:
                    reference = {'frames': w.getnframes(), 'rate': w.getframerate(), 'channels': w.getnchannels(),
                                 'sample_bytes': w.getsampwidth(), 'sha256': hashlib.sha256(wav.read_bytes()).hexdigest()}
                if reference['frames'] != frames or reference['rate'] != rate or reference['sample_bytes'] != 2:
                    raise SystemExit(f'ASAP TIME/frame count mismatch: {log}: {reference}')
            report.append({'file': row['file'], 'sha256': digest, 'song': song,
                           'rate': rate, 'frames': frames, 'calls': calls,
                           'missed_deadlines': missed, 'unfinished_services': unfinished,
                           'public_sdk': 'PASS: real SAP-D public service-stack:' in result.stdout,
                           'duration_ms': duration, 'declared_eof': bool(declared), 'loop': bool(loop), 'asap_time_reference': reference})
            print(f'PASS: {source.name} song={song} rate={rate} frames={frames}', flush=True)
            (args.output / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'PASS: {len(report)} explicit SAP-D stream/subsong cases, '
          f'{sum(x["frames"] for x in report)} PCM frames; {"complete declared TIME" if args.declared_time else "native prefix only"}; no ASAP waveform claim')


if __name__ == '__main__':
    main()
