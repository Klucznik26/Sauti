#!/usr/bin/env python3
"""BSAC ESC clocks with cumulative-floor frame boundaries.

Python arbitrary-precision boundaries are independent of the C phase accumulator.
ESC bit partitions are synthetic transport fixtures, not protected conformance media.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT, RATES, asc, byte_aligned, load, quiet
from test_bsac_mp4_esc import mux
from test_bsac_mp4_esc_fragments import fragmented


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    vm = load('bsac_fraction_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_fraction_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-fractional-') as tmp:
        work = Path(tmp)

        def raw(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, classic=False, mdhd=1, scales=None,
                  origin=0, mode='alternate', fields='trun', initial=0, segment=17, oom=False, bounded=True):
            nonlocal count
            hz = RATES[rate]
            scales = [1000, 90000, hz, hz * 2, 1001, 1000000] if scales is None else scales
            config = asc(rate, block == 960, channels)
            if classic:
                data = mux(frames, config, hz, channels, block, classes=len(scales), reverse=True,
                           interleaved=True, mdhd_version=mdhd, timescales=scales, fractional=True)
            else:
                data = fragmented(frames, config, hz, channels, block, classes=len(scales), segment=segment,
                                  mdhd_version=mdhd, time_origin=origin, tfdt_mode=mode, timescales=scales,
                                  fractional=True, mode=fields, initial_frames=initial)
            (work / 'in.mp4').write_bytes(data);raw(frames, rate, channels, block)
            flags = ['--live-bounded'] if bounded else []
            if oom:
                flags += ['--fragment-index', '--oom']
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', hz, channels, block, *flags])
            count += 1
            print(f'PASS MP4 ESC fractional {name}: {len(frames)} AUs exact PCM/seek/reset/WOULD_BLOCK', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'],
                  origin=1234567 * meta['sample_rate'], oom=name == 'harp32')
        for rate, block, channels in itertools.product(range(13), (1024, 960), (1, 2)):
            # Enough frames to cross a millisecond-clock carry even at 96 kHz.
            check(f'rate={rate} block={block} ch={channels}', [quiet(channels)] * 7, rate, channels, block)
        for classic, mdhd, block, channels in itertools.product((False, True), (0, 1), (1024, 960), (1, 2)):
            check(f'classic={classic} mdhd={mdhd} block={block} ch={channels}', [quiet(channels)] * 19,
                  channels=channels, block=block, classic=classic, mdhd=mdhd)
        for mode, small, channels in itertools.product((0, 1), (False, True), (1, 2)):
            frame = bytearray(sba.make_au(channels, 0, 31, 13, pns=True))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} PNS', [bytes(frame)] * 19,
                  channels=channels, block=960 if small else 1024, mode='initial')
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 19, channels=2)
        for fields in ('trex', 'tfhd', 'first', 'negative', 'inherited'):
            check(f'duration overrides {fields}', [quiet(1)] * 35, fields=fields,
                  scales=[1000] if fields == 'inherited' else None, oom=True)
        for mode in ('none', 'initial', 'missing_later', 'v1'):
            check(f'inferred clocks {mode}', [quiet(1)] * 131, mode=mode,
                  origin=0 if mode == 'none' else 1234567 * 44100)
        check('long live clock phase', [quiet(1)] * 2200, mode='initial', origin=1234567 * 44100)
        for initial in (3, 5, 17):
            check(f'static to fragmented phase initial={initial}', [quiet(1)] * 131, initial=initial, oom=True)
        check('static to fragmented growth rollback', [quiet(1)] * 4103, initial=3, segment=4100,
              scales=[1000, 90000, 44100], oom=True, bounded=False)

        config = asc(4, False, 1)
        scales = [1000, 90000, 44100]
        raw([quiet(1)] * 3)
        for fault in ('gap', 'overlap', 'dts', 'duration', 'phase_reset'):
            data = fragmented([quiet(1)] * 9, config, 44100, 1, 1024, segment=3, timescales=scales,
                              fractional=True, fault=fault)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024,
                 '--nonseek-only', '--bad-tail']);damaged += 1
        # Adjacent carries cannot belong to any fixed phase in this clock.
        # The total duration is unchanged by the swap.
        data = mux([quiet(1)] * 441, config, 44100, 1, 1024, timescales=scales,
                   fractional=True, fault='break_stts', reverse=True, interleaved=True)
        (work / 'bad.mp4').write_bytes(data)
        run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        valid = fragmented([quiet(1)] * 9, config, 44100, 1, 1024, timescales=scales, fractional=True, mdhd_version=1)
        at = valid.index(b'mdhd') + 24
        for scale in (0, 1):
            data = bytearray(valid);struct.pack_into('>I', data, at, scale)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        print(f'PASS MP4 ESC fractional: {count} streams, {rejected} rejected inputs, {damaged} invalid-clock tails')


if __name__ == '__main__':
    main()
