#!/usr/bin/env python3
"""Compare native RMT and converted executable SAP against local ASAP.

ASAP must produce identical PCM from both inputs before Sauti routes are
compared. Supplied renderers use their defaults; only native RMT can request
staggered writes. No source, module data or audio is retained in the report.
Correlations are diagnostics, not hardware or perceptual conformance scores.
"""
import argparse
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import wave

from compare_atari8_rmt_pcm import RATE, correlation
from probe_atari8_rmt_pcm_ab import measure_details
from probe_atari8_rmt_all_subsongs import reference_entries


def read_wav(path, frames):
    with wave.open(str(path), 'rb') as wav:
        channels = wav.getnchannels()
        if channels not in (1, 2) or wav.getsampwidth() != 2 or wav.getframerate() != RATE or wav.getnframes() != frames:
            raise ValueError('unexpected WAV shape')
        data = wav.readframes(frames)
    if len(data) != frames * channels * 2:
        raise ValueError('truncated WAV PCM')
    return channels, data


def reference_pair(rmt_wav, sap_wav, frames):
    original = read_wav(rmt_wav, frames)
    converted = read_wav(sap_wav, frames)
    if original != converted:
        raise ValueError('ASAP PCM differs between RMT and converted SAP')
    return original


def paired_metrics(rmt, sap, reference, channels):
    return [dict(channel=row['channel'], rmt=row['before'], sap=row['after'],
                 reference_rms=row['reference_rms'], routes_changed_fraction=row['changed_fraction'],
                 routes_sample_correlation=correlation(rmt[row['channel']::channels], sap[row['channel']::channels]))
            for row in measure_details(rmt, sap, reference, channels)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('module', type=Path)
    parser.add_argument('rmt_renderer', type=Path, help='standard raw-PCM RMT renderer')
    parser.add_argument('sap_renderer', type=Path, help='standard WAV executable-SAP renderer')
    parser.add_argument('asapconv', type=Path)
    parser.add_argument('--seconds', type=int, default=5)
    parser.add_argument('--timed-writes', action='store_true', help='stagger native RMT writes; SAP executes its guest player')
    parser.add_argument('--json', type=Path)
    parser.add_argument('--subsong', type=int, help='explicit zero-based entry, checked against ASAP INIT')
    args = parser.parse_args()
    if not 1 <= args.seconds <= 120:
        parser.error('seconds must be 1..120')
    if args.subsong is not None and not 0 <= args.subsong <= 255:
        parser.error('subsong must be 0..255')
    module, rmt_renderer, sap_renderer, converter = (path.resolve() for path in
        (args.module, args.rmt_renderer, args.sap_renderer, args.asapconv))
    report = dict(schema_version=1, module=str(module), sample_rate=RATE, seconds=args.seconds,
                  rmt_write_timing='staggered' if args.timed_writes else 'simultaneous',
                  rmt_startup='renderer-default', sap_mode='renderer-default',
                  reference_conversion_identical=False, status='error')
    report['subsong'] = args.subsong
    try:
        frames = args.seconds * RATE
        duration = f'{args.seconds//60:02}:{args.seconds%60:02}'
        with tempfile.TemporaryDirectory(prefix='sauti-rmt-sap-pcm-') as name:
            directory = Path(name)
            sap, rmt_ref, sap_ref = (directory / leaf for leaf in ('converted.sap', 'rmt-ref.wav', 'sap-ref.wav'))
            def run(command):
                return subprocess.run([str(value) for value in command], capture_output=True, check=True)
            run([converter, '-o', sap, module])
            if args.subsong is not None:
                header = sap.read_bytes().split(b'\xff\xff', 1)[0]
                counts = re.findall(rb'(?m)^SONGS ([0-9]+)\r?$', header)
                count = int(counts[0]) if counts else 1
                entries = reference_entries(sap.read_bytes(), module.read_bytes(), count)
                if args.subsong >= len(entries):
                    raise ValueError('subsong outside ASAP entry map')
                report['reference_start_line'] = entries[args.subsong]
            for source, output in ((module, rmt_ref), (sap, sap_ref)):
                command = [converter, '-o', output, '-t', duration, '-R', str(RATE)]
                if args.subsong is not None:
                    command.extend(['-s', str(args.subsong)])
                run([*command, source])
            channels, target = reference_pair(rmt_ref, sap_ref, frames)
            report['reference_conversion_identical'] = True
            raw, wav = directory / 'rmt.raw', directory / 'sap.wav'
            command = [rmt_renderer, module, raw, str(args.seconds)]
            if args.timed_writes:
                command.append('--timed-writes')
            if args.subsong is not None:
                command.append(f'--subsong={args.subsong}')
            rendered = run(command)
            if args.subsong is not None:
                selection = re.findall(rb'(?m)^RMT selection: subsong=(\d+) start_line=(\d+)$', rendered.stderr)
                if selection != [(str(args.subsong).encode(), str(report['reference_start_line']).encode())]:
                    raise ValueError('native selection differs from ASAP entry map')
            command = [sap_renderer, sap, wav, str(args.seconds)]
            if args.subsong is not None:
                command.append(str(args.subsong))
            run(command)
            sap_channels, sap_pcm = read_wav(wav, frames)
            rmt_pcm = raw.read_bytes()
            if sap_channels != channels or len(rmt_pcm) != len(target):
                raise ValueError('Sauti and reference PCM shapes differ')
            def samples(data):
                return struct.unpack(f'<{len(data)//2}h', data)
            report['channels'] = paired_metrics(samples(rmt_pcm), samples(sap_pcm), samples(target), channels)
            report['status'] = 'compared'
    except (OSError, ValueError, wave.Error, subprocess.CalledProcessError) as error:
        report['error'] = str(error)
    if args.json:
        args.json.write_text(json.dumps(report, indent=2, allow_nan=False) + '\n', encoding='utf-8')
    if report['status'] != 'compared':
        raise SystemExit(report['error'])
    print('ASAP RMT/SAP conversion PCM: identical; Sauti routes compared with renderer-default startup')
    for row in report['channels']:
        print(f"channel {row['channel']}: RMT samples={row['rmt']['sample_correlation']} "
              f"envelope={row['rmt']['envelope_correlation']}; SAP samples={row['sap']['sample_correlation']} "
              f"envelope={row['sap']['envelope_correlation']}")


if __name__ == '__main__':
    main()
