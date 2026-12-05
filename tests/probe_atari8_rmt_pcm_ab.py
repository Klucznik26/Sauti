#!/usr/bin/env python3
"""Compare two local RMT renderers with local ASAP on a local corpus.

This produces temporary raw/WAV files only. Correlation is a diagnostic,
not a perceptual score or evidence of hardware fidelity.
"""
import argparse
import concurrent.futures
import math
import struct
import subprocess
import tempfile
import wave
from pathlib import Path

from compare_atari8_rmt_pcm import RATE, correlation
from probe_atari8_rmt_clock_corpus import inspect_rows


def measure(before, after, reference, channels):
    if channels not in (1, 2) or not before or len(before) != len(after) or len(before) != len(reference) or len(before) % (channels * 4800):
        raise ValueError('incompatible PCM lengths or channel count')
    def envelope(samples):
        return [math.sqrt(sum(value * value for value in samples[i:i+4800]) / 4800)
                for i in range(0, len(samples), 4800)]
    result = []
    for channel in range(channels):
        old = before[channel::channels]
        new = after[channel::channels]
        target = reference[channel::channels]
        old_score = correlation(envelope(old), envelope(target))
        new_score = correlation(envelope(new), envelope(target))
        fraction = sum(left != right for left, right in zip(old, new)) / len(old)
        result.append((old_score, new_score, fraction))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('corpus', type=Path)
    parser.add_argument('before', type=Path, help='baseline raw PCM renderer')
    parser.add_argument('after', type=Path, help='candidate raw PCM renderer')
    parser.add_argument('asapconv', type=Path)
    parser.add_argument('--seconds', type=int, default=5)
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('--clock-dump', type=Path, help='include only modules with sampled slow-divider changes')
    parser.add_argument('--clock-frames', type=int, default=1000)
    parser.add_argument('--list', action='store_true', help='show per-module channel metrics')
    args = parser.parse_args()
    if not args.corpus.is_dir() or not 1 <= args.seconds <= 120 or not 1 <= args.jobs <= 32 or not 1 <= args.clock_frames <= 15000:
        parser.error('invalid corpus, seconds (1..120), jobs (1..32), or clock frames (1..15000)')
    modules = sorted(path for path in args.corpus.rglob('*') if path.is_file() and path.suffix.lower() == '.rmt')
    if not modules:
        parser.error('corpus contains no RMT modules')
    before, after, asapconv = (path.resolve() for path in (args.before, args.after, args.asapconv))
    dump = args.clock_dump.resolve() if args.clock_dump else None

    def compare(path):
        try:
            if dump:
                rows = subprocess.run([str(dump), str(path), str(args.clock_frames), '--logical'],
                                      capture_output=True, text=True, check=True)
                if not inspect_rows(rows.stdout, args.clock_frames)[1]:
                    return path, None, None
            with tempfile.TemporaryDirectory(prefix='sauti-rmt-pcm-ab-') as tmp:
                directory = Path(tmp)
                old, new, wav = directory/'before.raw', directory/'after.raw', directory/'reference.wav'
                for renderer, output in ((before, old), (after, new)):
                    subprocess.run([str(renderer), str(path), str(output), str(args.seconds)],
                                   capture_output=True, check=True)
                duration = f'{args.seconds//60:02}:{args.seconds%60:02}'
                subprocess.run([str(asapconv), '-o', str(wav), '-t', duration, '-R', str(RATE), str(path)],
                               capture_output=True, check=True)
                with wave.open(str(wav), 'rb') as reference:
                    channels, frames = reference.getnchannels(), reference.getnframes()
                    if channels not in (1, 2) or reference.getsampwidth() != 2 or reference.getframerate() != RATE or frames != args.seconds * RATE:
                        raise ValueError('unexpected reference WAV format')
                    pcm = reference.readframes(frames)
                def samples(data):
                    if len(data) != frames * channels * 2:
                        raise ValueError('unexpected PCM length')
                    return struct.unpack(f'<{frames * channels}h', data)
                return path, measure(samples(old.read_bytes()), samples(new.read_bytes()), samples(pcm), channels), None
        except (OSError, ValueError, wave.Error, subprocess.CalledProcessError) as error:
            return path, None, str(error)

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(compare, modules))
    checked = [(path, data) for path, data, error in results if data is not None and error is None]
    errors = [(path, error) for path, _, error in results if error is not None]
    channels = [item for _, data in checked for item in data]
    scored = [(old, new) for old, new, _ in channels if old is not None and new is not None]
    improved = sum(new - old > 0.01 for old, new in scored)
    worsened = sum(new - old < -0.01 for old, new in scored)
    changed = sum(fraction > 0 for _, _, fraction in channels)
    mean = sum(new - old for old, new in scored) / len(scored) if scored else None
    print(f'modules={len(modules)} compared={len(checked)} skipped={len(modules)-len(checked)-len(errors)} '
          f'errors={len(errors)} channels={len(channels)} pcm_changed={changed} '
          f'envelope_improved_gt_0.01={improved} envelope_worsened_gt_0.01={worsened} mean_delta={mean}')
    if args.list:
        for path, data in checked:
            print(f'{path.relative_to(args.corpus)}: {data}')
    for path, error in errors:
        print(f'ERROR {path.relative_to(args.corpus)}: {error}')
    if errors or not checked:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
