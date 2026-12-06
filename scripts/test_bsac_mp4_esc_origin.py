#!/usr/bin/env python3
"""BSAC ESC initial timestamps with a common floor/ceil/nearest convention.

Fraction-based intersection is an independent oracle for half-open origin cells.
ESC bit partitions are synthetic transport tests, not protected conformance media.
"""
import argparse
from fractions import Fraction
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT, RATES, asc, byte_aligned, load, quiet
from test_bsac_mp4_esc_fragments import fragmented


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--rounding', choices=('floor', 'ceil', 'nearest'), default='floor')
    p.add_argument('--matrix-only', action='store_true')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    vm = load('bsac_origin_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-origin-') as tmp:
        work = Path(tmp)

        def raw(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, scales=None, origin=None,
                  mode='alternate', fields='trun', mdhd=1, segment=17, oom=False):
            nonlocal count
            hz = RATES[rate]
            scales = [1000, 90000, hz, hz * 2, 0xffffffff, 0xfffffffe] if scales is None else scales
            origin = hz * ((1 << 32) - 4096) + 17 if origin is None else origin
            data = fragmented(frames, asc(rate, block == 960, channels), hz, channels, block,
                              classes=len(scales), segment=segment, timescales=scales, time_origin=origin,
                              quantized_origin=True, fractional=True, tfdt_mode=mode, mode=fields, mdhd_version=mdhd, origin_rounding=a.rounding)
            (work / 'in.mp4').write_bytes(data);raw(frames, rate, channels, block)
            flags = ['--live-bounded'] + (['--fragment-index', '--oom'] if oom else [])
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', hz, channels, block, *flags])
            count += 1
            print(f'PASS MP4 ESC {a.rounding} origin {name}: {len(frames)} AUs exact PCM/seek/reset/WOULD_BLOCK', flush=True)

        if a.matrix_only:
            frames = [quiet(1)] * 3
            raw(frames)
            maximum = (1 << 64) - 1
            for scales in ([1, 1], [2, 3], [1000, 90000], [0xffffffff, 0xfffffffe], [1, 0xffffffff], [2, 3, 5], [1, 2, 3], [1, 2, 4], [1836311903, 2971215073]):
                seconds = maximum // max(scales) - 32
                cases = set(itertools.product((0, 1, 2, maximum - 1, maximum), repeat=len(scales)))
                cases.update(tuple(seconds * s + d for s, d in zip(scales, deltas))
                             for deltas in itertools.product((-1, 0, 1), repeat=len(scales)))
                for starts in sorted(cases):
                    valid = False
                    for mode in ('floor', 'ceil', 'nearest'):
                        bounds = []
                        for t, scale in zip(starts, scales):
                            if mode == 'floor':
                                lo, hi, lc, hc = Fraction(t, scale), Fraction(t + 1, scale), True, False
                            elif mode == 'ceil':
                                lo, hi, lc, hc = Fraction(t - 1, scale), Fraction(t, scale), False, True
                            else:
                                lo, hi, lc, hc = Fraction(2 * t - 1, 2 * scale), Fraction(2 * t + 1, 2 * scale), True, False
                            if lo < 0:
                                lo, lc = Fraction(0), True
                            bounds.append((lo, hi, lc, hc))
                        lower, upper = max(b[0] for b in bounds), min(b[1] for b in bounds)
                        closed = all(b[2] for b in bounds if b[0] == lower) and all(b[3] for b in bounds if b[1] == upper)
                        valid |= lower < upper or lower == upper and closed
                    valid &= all(t + 3 * 1024 * s // 44100 <= maximum for t, s in zip(starts, scales))
                    data = fragmented(frames, asc(4, False, 1), 44100, 1, 1024, classes=len(scales),
                                      timescales=scales, fractional=True, quantized_origin=True, start_times=starts)
                    (work / 'matrix.mp4').write_bytes(data)
                    run([a.probe.resolve(), work / 'matrix.mp4', work / 'expected.f32' if valid else '-', 44100, 1, 1024])
                    if valid:
                        count += 1
                    else:
                        rejected += 1
                print(f'PASS MP4 ESC origin intersection scales={scales}: {len(cases)} timestamp tuples', flush=True)
            print(f'PASS MP4 ESC origin matrix: {count} accepted inputs, {rejected} rejected inputs')
            return

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], oom=name == 'harp32')
        for rate, block, channels in itertools.product(range(13), (1024, 960), (1, 2)):
            check(f'rate={rate} block={block} ch={channels}', [quiet(channels)] * 7, rate, channels, block)
        for fields in ('trex', 'tfhd', 'first', 'negative', 'inherited'):
            check(f'quantized phase defaults={fields}', [quiet(1)] * 131, fields=fields,
                  scales=[1000] if fields == 'inherited' else None, oom=True)
        for mode, mdhd in itertools.product(('initial', 'missing_later', 'v1'), (0, 1)):
            check(f'missing tfdt={mode} mdhd={mdhd}', [quiet(1)] * 131, mode=mode, mdhd=mdhd)
        for block, channels in itertools.product((1024, 960), (1, 2)):
            check(f'low clocks block={block} ch={channels}', [quiet(channels)] * 19, channels=channels,
                  block=block, scales=[1, 2, 43, 44, 44100, 1000], origin=44100 * 123 + 12345, oom=True)
        check('long live quantized clocks', [quiet(1)] * 2200, mode='initial')
        check('whole zero-tick initial fragments', [quiet(1)] * 131, scales=[1, 2, 44100],
              origin=44100 * 123 + 12345, segment=1, mode='initial', oom=True)

        if a.rounding != 'ceil':
            check('implicit zero coarse origin', [quiet(1)] * 131, scales=[1, 44100],
                  origin=12345, segment=1, mode='missing_class', oom=True)

        config = asc(4, False, 1)
        raw([quiet(1)] * 17)
        for fault in ('gap', 'overlap', 'dts', 'duration'):
            data = fragmented([quiet(1)] * 35, config, 44100, 1, 1024, segment=17,
                              timescales=[1000, 90000, 44100], fractional=True, quantized_origin=True,
                              time_origin=44100 * 123 + 17, fault=fault, origin_rounding=a.rounding)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024,
                 '--nonseek-only', '--bad-tail']);damaged += 1
        print(f'PASS MP4 ESC {a.rounding} origin: {count} streams, {rejected} rejected inputs, {damaged} invalid-clock tails')


if __name__ == '__main__':
    main()
