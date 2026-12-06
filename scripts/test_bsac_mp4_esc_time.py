#!/usr/bin/env python3
"""BSAC MP4 ESC: mdhd v1 and synchronized arbitrary initial decode time.

Container time is normalized to decoded frame zero without inserting silence.
Fixtures use synthetic bit partitions of raw AUs, not protected conformance media.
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
    vm = load('bsac_time_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_time_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-time-') as tmp:
        work = Path(tmp)

        def raw(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, origin=1 << 40, mdhd=1, mode='alternate', classic=False, oom=False, segment=17):
            nonlocal count
            config = asc(rate, block == 960, channels)
            if classic:
                data = mux(frames, config, RATES[rate], channels, block, classes=3, reverse=True, interleaved=True, mdhd_version=mdhd)
            else:
                data = fragmented(frames, config, RATES[rate], channels, block, classes=6, segment=segment,
                                  time_origin=origin, mdhd_version=mdhd, tfdt_mode=mode)
            (work / 'in.mp4').write_bytes(data);raw(frames, rate, channels, block)
            flags = ['--live-bounded']
            if oom:
                flags += ['--fragment-index', '--oom']
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block, *flags])
            count += 1
            print(f'PASS MP4 ESC time {name}: {len(frames)} AUs exact PCM/seek/reset/WOULD_BLOCK', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], oom=name == 'harp32')
        for block, channels, mdhd, mode in itertools.product((1024, 960), (1, 2), (0, 1), ('v0', 'v1', 'initial', 'none', 'missing_later')):
            origin = 0 if mode == 'none' else 17 if mode == 'v0' else 1 << 40
            check(f'block={block} ch={channels} mdhd={mdhd} tfdt={mode}', [quiet(channels)] * 3,
                  channels=channels, block=block, origin=origin, mdhd=mdhd, mode=mode, segment=1)
        for block, channels in itertools.product((1024, 960), (1, 2)):
            check(f'crossing 32-bit clock block={block} ch={channels}', [quiet(channels)] * 3,
                  channels=channels, block=block, origin=0xffffffff - block, mode='v0', segment=1)
            check(f'last representable decode time block={block} ch={channels}', [quiet(channels)] * 3,
                  channels=channels, block=block, origin=(1 << 64) - 1 - 3 * block, mode='v1', segment=1)
        for mode, small, channels in itertools.product((0, 1), (False, True), (1, 2)):
            frame = bytearray(sba.make_au(channels, 0, 31, 13, pns=True))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} PNS', [bytes(frame)] * 130,
                  3, channels, 960 if small else 1024, mode='initial')
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 3, channels=2, mode='initial')
        for rate, small, channels in itertools.product(range(13), (False, True), (1, 2)):
            check(f'classic mdhd v1 rate={rate} small={small} ch={channels}', [quiet(channels)],
                  rate, channels, 960 if small else 1024, classic=True)
        check('long live stream retains nonzero origin', [quiet(1)] * 2200, mode='initial')

        config = asc(4, False, 1)
        invalid = [fragmented([quiet(1)], config, 44100, 1, 1024, time_origin=(1 << 64) - 1024),
                   fragmented([quiet(1)] * 3, config, 44100, 1, 1024, time_origin=1 << 40, tfdt_mode='missing_class'),
                   fragmented([quiet(1)] * 3, config, 44100, 1, 1024, time_origin=1 << 40, fault='dts', bad_fragment=0)]
        valid = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, time_origin=1 << 40, mdhd_version=1)
        at = valid.index(b'mdhd')
        for change in ('version', 'flags', 'short', 'timescale'):
            data = bytearray(valid)
            if change == 'version':
                data[at + 4] = 2
            elif change == 'flags':
                data[at + 5] = 1
            elif change == 'short':
                struct.pack_into('>I', data, at - 4, 40)
            else:
                struct.pack_into('>I', data, at + 24, 48000)
            invalid.append(bytes(data))
        for data in invalid:
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        raw([quiet(1)] * 2)
        for fault in ('gap', 'overlap', 'dts'):
            data = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, segment=2,
                              time_origin=1 << 40, fault=fault)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        origin = (1 << 64) - 1 - 3 * 1024 + 1
        data = fragmented([quiet(1)] * 3, config, 44100, 1, 1024, segment=2, time_origin=origin)
        (work / 'bad.mp4').write_bytes(data)
        run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        print(f'PASS MP4 ESC time: {count} streams, {rejected} rejected inputs, {damaged} invalid-clock tails')


if __name__ == '__main__':
    main()
