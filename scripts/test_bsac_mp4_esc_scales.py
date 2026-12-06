#!/usr/bin/env python3
"""Exact per-track media timescales for BSAC ESC MP4/fMP4.

No approximate frame durations: generated clocks represent each BSAC frame
with an integer number of ticks. ESC bit partitions are synthetic fixtures.
"""
import argparse
import hashlib
import itertools
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT, RATES, asc, byte_aligned, load, quiet
from test_bsac_mp4_esc import mux
from test_bsac_mp4_esc_fragments import fragmented


def scales_for(rate, block):
    unit = rate // math.gcd(rate, block)
    maximum = 0xffffffff // unit * unit
    return [rate, rate * 2, unit, unit * 3, maximum, maximum - unit]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--extra-only', action='store_true', help='only defaults, milliseconds and invalid-clock cases')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    vm = load('bsac_scale_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_scale_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-scales-') as tmp:
        work = Path(tmp)

        def raw(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, scales=None, classic=False, mdhd=1, origin=None, mode='alternate', oom=False, field_mode='trun'):
            nonlocal count
            hz = RATES[rate]
            scales = scales_for(hz, block) if scales is None else scales
            config = asc(rate, block == 960, channels)
            if origin is None:
                origin = ((1 << 32) - 32) * hz + hz - math.gcd(hz, block)
            if classic:
                data = mux(frames, config, hz, channels, block, classes=len(scales), reverse=True,
                           interleaved=True, mdhd_version=mdhd, timescales=scales)
            else:
                data = fragmented(frames, config, hz, channels, block, classes=len(scales), segment=17,
                                  mdhd_version=mdhd, time_origin=origin, tfdt_mode=mode, timescales=scales, mode=field_mode)
            (work / 'in.mp4').write_bytes(data);raw(frames, rate, channels, block)
            flags = ['--live-bounded']
            if oom:
                flags += ['--fragment-index', '--oom']
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', hz, channels, block, *flags])
            count += 1
            print(f'PASS MP4 ESC scales {name}: {len(frames)} AUs exact PCM/seek/reset/WOULD_BLOCK', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            if a.extra_only:
                break
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], oom=name == 'harp32')
        for rate, block, channels in itertools.product(range(13), (1024, 960), (1, 2)):
            if a.extra_only:
                break
            check(f'rate={rate} block={block} ch={channels}', [quiet(channels)] * 3, rate, channels, block)
        for classic, mdhd, block, channels in itertools.product((False, True), (0, 1), (1024, 960), (1, 2)):
            if a.extra_only:
                break
            hz = 48000
            scales = [90000, hz, hz * 2, hz // math.gcd(hz, block)]
            check(f'90kHz classic={classic} mdhd={mdhd} block={block} ch={channels}', [quiet(channels)] * (131 if not classic and mdhd == 1 and channels == 2 else 3),
                  3, channels, block, scales=scales, classic=classic, mdhd=mdhd, origin=hz * 123 + block)
        for mode, small, channels in itertools.product((0, 1), (False, True), (1, 2)):
            if a.extra_only:
                break
            frame = bytearray(sba.make_au(channels, 0, 31, 13, pns=True))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} PNS', [bytes(frame)] * 130,
                  3, channels, 960 if small else 1024, mode='initial')
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            if a.extra_only:
                break
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 3, channels=2, mode='initial')
        for classic in (False, True):
            if a.extra_only:
                break
            check(f'multiples of core clock classic={classic}', [quiet(1)] * 3, scales=[44100, 88200, 132300],
                  classic=classic, origin=1)
        if not a.extra_only:
            check('long live index with independent track clocks', [quiet(1)] * 2200,
                  origin=1234567 * 44100 + 1024, mode='initial')
        for field_mode in ('trex', 'tfhd', 'first', 'negative', 'inherited'):
            check(f'independent clock defaults={field_mode}', [quiet(1)] * 3, 3, block=960,
                  scales=[90000] if field_mode == 'inherited' else None, field_mode=field_mode)
        for classic in (False, True):
            check(f'millisecond clock classic={classic}', [quiet(1)] * 3, 3, block=960,
                  scales=[1000, 48000, 90000, 96000, 50, 144000], classic=classic)

        config = asc(4, False, 1)
        valid = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, timescales=[44100, 88200, 132300], mdhd_version=1)
        at = valid.index(b'mdhd') + 24
        for scale in (0, 1, 1000, 90000, 0xffffffff):
            data = bytearray(valid);struct.pack_into('>I', data, at, scale)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        # One tick at a nearly 32-bit timescale, at a large absolute time,
        # must not disappear through floating-point rounding.
        scales = scales_for(44100, 1024)
        scales[0], scales[4] = scales[4], scales[0]
        # Equal fine clocks make a one-tick skew have disjoint origin cells.
        # With unequal clocks that skew may legitimately reflect quantization.
        scales[2] = scales[0]
        origin = ((1 << 32) - 32) * 44100 + 44100 - math.gcd(44100, 1024)
        data = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, timescales=scales, time_origin=origin,
                          fault='dts', bad_fragment=0)
        (work / 'bad.mp4').write_bytes(data)
        run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        raw([quiet(1)] * 2)
        for fault in ('gap', 'overlap', 'dts', 'duration'):
            data = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, segment=2, timescales=scales,
                              time_origin=origin, fault=fault)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        scales = [44100, 88200, 176400]
        origin = ((1 << 64) - 1) // 4 - 3 * 1024 + 1
        data = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, segment=2, timescales=scales, time_origin=origin)
        (work / 'bad.mp4').write_bytes(data)
        run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        print(f'PASS MP4 ESC scales: {count} streams, {rejected} rejected inputs, {damaged} invalid-clock tails')


if __name__ == '__main__':
    main()
