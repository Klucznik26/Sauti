#!/usr/bin/env python3
"""Synthetic SBA AUs versus external ISO: spectra, metadata and stateful PCM.

No reference code/models feed the native decoder. These generated payloads
exercise SBA but do not replace external SBA conformance recordings.
"""
import argparse
import array
import itertools
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RATES = (96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050,
         16000, 12000, 11025, 8000)


def make_au(channels, sequence, base, seed, pns=False):
    bits = []

    def put(width, value):
        bits.extend((value >> i) & 1 for i in range(width - 1, -1, -1))

    size = 64 if pns else 512
    put(11, size)
    put(4, 0)
    put(1, 1)  # SBA
    put(6, 0 if pns else 6)
    put(2, 0)
    for _ in range(channels):
        put(8, 100)
    put(5, base)
    for _ in range(channels):
        put(5, 0)
        put(3, 0 if pns else 1)
        put(3, 0 if pns else 2)
        put(4, 0 if pns else 15)
    put(1, 0)
    put(2, sequence)
    put(1, 0)
    put(4 if sequence == 2 else 6, 1 if pns else 8 if sequence == 2 else 20)
    if sequence == 2:
        put(7, 85)
    put(1, int(pns))
    if pns:
        put(6, 0)
    if channels == 2:
        put(2, 0)
    for _ in range(channels):
        put(1, 0)  # TNS
        put(1, 0)  # LTP
    au = bytearray(size)
    for i, value in enumerate(bits):
        au[i // 8] |= value << (7 - i % 8)
    if not pns:
        for i in range((len(bits) + 7) // 8, size):
            seed = (seed * 1664525 + 1013904223) & 0xffffffff
            au[i] = seed >> 24
    return bytes(au)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    parser.add_argument('--spectrum', type=Path, default=ROOT / 'build/bsac_spectrum')
    parser.add_argument('--pcm', type=Path, default=ROOT / 'build/bsac_pcm')
    args = parser.parse_args()
    totals = dict(cases=0, frames=0, coefficients=0, nonzero=0, stores=0, restores=0, partial_segments=0)
    min_snr = math.inf
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-sba-') as tmp:
        work = Path(tmp)

        def check(index, block, channels, sequence, base, target, pns=False):
            nonlocal min_snr
            label = (RATES[index], block, channels, sequence, base, target, pns)
            # Repeated coded AUs still exercise distinct overlap/noise history.
            frames = [make_au(channels, sequence, base, 13, pns)] * 3
            asc = (22 << 11) | (index << 7) | (channels << 3) | ((block == 960) << 2)
            (work / 'in.asc').write_bytes(asc.to_bytes(2, 'big') + b'\0')
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(au)) + au for au in frames))
            env = dict(os.environ, BSAC_REF_SPECTRUM_TRACE=str(work / 'ref.jsonl'),
                       BSAC_REF_ARITH_TRACE=str(work / 'arith.trace'),
                       BSAC_REF_LAYER_TRACE=str(work / 'layers.jsonl'), BSAC_TARGET=str(target))
            subprocess.run([str(args.reference.resolve()), str(work / 'in.aus'), str(RATES[index]),
                            str(channels), str(block), str(target), str(work / 'spec'), str(work / 'pcm')],
                           env=env, check=True, capture_output=True, timeout=60)
            native = subprocess.run([str(args.spectrum.resolve()), str(work / 'in.asc'), str(work / 'in.aus')],
                                    env=env, capture_output=True, text=True, timeout=60)
            if native.returncode:
                raise AssertionError(f'SBA spectral decode failed: {label}: {native.stderr}')
            expected = [json.loads(line) for line in (work / 'ref.jsonl').read_text().splitlines()]
            actual = [json.loads(line) for line in native.stdout.splitlines()]
            if expected != actual or len(actual) != 3:
                raise AssertionError(f'SBA spectral mismatch: {label}')
            for frame in actual:
                totals['nonzero'] += sum(value != 0 for value in frame[2:2 + channels * block])
            trace = (work / 'arith.trace').read_text().splitlines()
            stores = sum(line.startswith('T ') for line in trace)
            totals['stores'] += stores
            totals['restores'] += sum(line.startswith('S ') for line in trace) - sum(line.startswith('I ') for line in trace)
            for line in (work / 'layers.jsonl').read_text().splitlines():
                plan = json.loads(line)
                if plan[1] > 64:
                    raise AssertionError('external VM has only 64 context slots')
                totals['partial_segments'] += int(not plan[6 + (plan[2] - 1) * 8 + 4])
            subprocess.run([str(args.pcm.resolve()), str(work / 'in.asc'), str(work / 'in.aus'), str(work / 'native.f32')],
                           env=dict(env, BSAC_VERIFY_HISTORY='1'), check=True, capture_output=True, timeout=60)
            reference = array.array('d')
            reference.frombytes((work / 'pcm').read_bytes())
            pcm = array.array('f')
            pcm.frombytes((work / 'native.f32').read_bytes())
            if len(reference) != len(pcm) or len(pcm) != 3 * channels * block:
                raise AssertionError(f'SBA PCM length: {label}')
            aligned = [reference[(frame * channels + ch) * block + i] / 32768.0
                       for frame in range(3) for i in range(block) for ch in range(channels)]
            if not all(math.isfinite(value) for value in aligned + list(pcm)):
                raise AssertionError(f'SBA nonfinite PCM: {label}')
            energy = sum(value * value for value in aligned)
            error = sum((x - y) ** 2 for x, y in zip(aligned, pcm))
            if error and (not energy or error / energy > 1e-12):
                raise AssertionError(f'SBA PCM mismatch: {label}, error={error / energy}')
            if error:
                min_snr = min(min_snr, 10 * math.log10(energy / error))
            totals['cases'] += 1
            totals['frames'] += 3
            totals['coefficients'] += len(pcm)

        for index in range(12):
            for block, channels, sequence, variant, target in itertools.product(
                    (1024, 960), (1, 2), range(4), range(2), (0, 16, 19)):
                # The old VM hardcodes 128/1024 strides for short windows.
                if block == 960 and sequence == 2:
                    continue
                base = (8, 31)[variant] if sequence == 2 else (1, 8)[variant]
                check(index, block, channels, sequence, base, target)
            print(f'PASS SBA {RATES[index]} Hz: spectra, side information, PCM and checkpoints', flush=True)
        for index, block, channels in itertools.product((3, 4), (1024, 960), (1, 2)):
            check(index, block, channels, 0, 31, 0, pns=True)
        if not totals['stores'] or totals['restores'] != totals['stores'] or not totals['partial_segments'] or not totals['nonzero']:
            raise AssertionError(f'incomplete SBA context coverage: {totals}')
    print(f'PASS native SBA: {json.dumps(totals)}, minimum PCM SNR {min_snr:.2f} dB vs ISO')


if __name__ == '__main__':
    main()
