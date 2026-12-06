#!/usr/bin/env python3
"""BSAC ESC clocks with an inferred, continuous quantization phase.

Python arbitrary-precision boundaries are independent of the C interval validator.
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
    p.add_argument('--coarse', action='store_true', help='include low positive timescales with zero-tick AUs and whole zero-tick fragments')
    p.add_argument('--edge-only', action='store_true', help='only coarse-clock boundary and overflow cases (requires --coarse)')
    p.add_argument('--matrix-only', action='store_true', help='exhaustive short duration sequences against independent cumulative-boundary constraints')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    if a.edge_only and (not a.coarse or a.matrix_only):
        p.error('--edge-only requires --coarse without --matrix-only')
    suite = 'coarse' if a.coarse else 'phase'
    vm = load('bsac_phase_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_phase_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-phase-') as tmp:
        work = Path(tmp)

        def raw(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, classic=False, mdhd=1, scales=None,
                  origin=0, mode='alternate', fields='trun', initial=0, segment=17, oom=False, bounded=True, phases=None, fault=None):
            nonlocal count
            hz = RATES[rate]
            if scales is None:
                scales = [1, 2, hz // block, hz // block + 1, hz, 1000] if a.coarse else [1000, 90000, hz, hz * 2, 1001, 1000000]
            phases = [0, hz // 2, hz - 1, hz // 3, 1, hz * 2 // 3][:len(scales)] if phases is None else phases
            config = asc(rate, block == 960, channels)
            if classic:
                data = mux(frames, config, hz, channels, block, classes=len(scales), reverse=True,
                           interleaved=True, mdhd_version=mdhd, timescales=scales, fractional=True, phases=phases, fault=fault)
            else:
                data = fragmented(frames, config, hz, channels, block, classes=len(scales), segment=segment,
                                  mdhd_version=mdhd, time_origin=origin, tfdt_mode=mode, timescales=scales,
                                  fractional=True, mode=fields, initial_frames=initial, phases=phases)
            (work / 'in.mp4').write_bytes(data);raw(frames, rate, channels, block)
            flags = ['--live-bounded'] if bounded else []
            if oom:
                flags += ['--fragment-index', '--oom']
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', hz, channels, block, *flags])
            count += 1
            print(f'PASS MP4 ESC {suite} {name}: {len(frames)} AUs exact PCM/seek/reset/WOULD_BLOCK', flush=True)

        if a.coarse and not a.matrix_only:
            # Time can stay at UINT64_MAX through zero-tick samples, but
            # advancing on the first carry must fail without wrapping.
            maximum = (1 << 64) - 1
            check('zero-tick fragments at UINT64_MAX', [quiet(1)] * 43, scales=[1], phases=[0],
                  origin=maximum * 44100, segment=1, oom=True)
            check('last two representable ticks', [quiet(1)] * 87, scales=[1], phases=[0],
                  origin=(maximum - 2) * 44100, segment=17, oom=True)
            for initial in (43, 44):
                check(f'static carry boundary initial={initial}', [quiet(1)] * 131,
                      initial=initial, oom=True)
            config = asc(4, False, 1)
            data = fragmented([quiet(1)] * 44, config, 44100, 1, 1024, classes=1, segment=43,
                              timescales=[1], fractional=True, time_origin=maximum * 44100)
            (work / 'overflow.mp4').write_bytes(data);raw([quiet(1)] * 43)
            run([a.probe.resolve(), work / 'overflow.mp4', '-', 44100, 1, 1024]);rejected += 1
            run([a.probe.resolve(), work / 'overflow.mp4', work / 'expected.f32', 44100, 1, 1024,
                 '--nonseek-only', '--bad-tail']);damaged += 1
            # At 1 Hz, no phase can assign zero ticks to all 44 frames.
            data = mux([quiet(1)] * 44, config, 44100, 1, 1024, classes=1, timescales=[1],
                       fractional=True, first_durations=[0] * 44, interleaved=True)
            (work / 'stalled.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'stalled.mp4', '-', 44100, 1, 1024]);rejected += 1
            if a.edge_only:
                print(f'PASS MP4 ESC {suite} edges: {count} streams, {rejected} rejected inputs, {damaged} invalid-clock tails')
                return

        if a.matrix_only:
            # Enumerate every q/q+1 sequence of eight frames. The oracle
            # intersects constraints on the ORIGINAL phase using absolute
            # cumulative boundaries, rather than advancing a phase interval.
            frames = [quiet(1)] * 8
            raw(frames)
            for scale in ((1, 21, 43) if a.coarse else (1000, 90000, 44100)):
                numerator = 1024 * scale
                q = numerator // 44100
                for bits in itertools.product((0, 1), repeat=8):
                    durations = [q + bit for bit in bits]
                    lo, hi, elapsed = 0, 44099, 0
                    for n, delta in enumerate(durations, 1):
                        elapsed += delta
                        lo = max(lo, elapsed * 44100 - n * numerator)
                        hi = min(hi, (elapsed + 1) * 44100 - n * numerator - 1)
                    valid = lo <= hi
                    data = mux(frames, asc(4, False, 1), 44100, 1, 1024,
                               timescales=[scale, 44100, 90000], fractional=True,
                               reverse=bool(sum(bits) & 1), interleaved=True, first_durations=durations)
                    (work / 'matrix.mp4').write_bytes(data)
                    run([a.probe.resolve(), work / 'matrix.mp4', work / 'expected.f32' if valid else '-', 44100, 1, 1024])
                    if valid:
                        count += 1
                    else:
                        rejected += 1
                print(f'PASS MP4 ESC {suite} exhaustive scale={scale}: all 256 q/q+1 sequences', flush=True)
            print(f'PASS MP4 ESC {suite} matrix: {count} accepted sequences, {rejected} rejected sequences')
            return

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'],
                  origin=1234567 * meta['sample_rate'], oom=name == 'harp32')
        for rate, block, channels in itertools.product(range(13), (1024, 960), (1, 2)):
            # Enough frames to cross a millisecond-clock carry even at 96 kHz.
            check(f'rate={rate} block={block} ch={channels}', [quiet(channels)] * (101 if a.coarse and block == 1024 else 7), rate, channels, block)
        for mdhd, block, channels in itertools.product((0, 1), (1024, 960), (1, 2)):
            classic = True
            check(f'classic={classic} mdhd={mdhd} block={block} ch={channels}', [quiet(channels)] * 19,
                  channels=channels, block=block, classic=classic, mdhd=mdhd)
        for mode, small, channels, short in itertools.product((0, 1), (False, True), (1, 2), (False, True)):
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} short={short}', [bytes(frame)] * 7,
                  channels=channels, block=960 if small else 1024, mode='initial')
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 19, channels=2)
        for fields in ('trex', 'tfhd', 'first', 'negative', 'inherited'):
            check(f'duration overrides {fields}', [quiet(1)] * 35, fields=fields,
                  scales=[1 if a.coarse else 1000] if fields == 'inherited' else None, oom=True)
        for mode in ('none', 'initial', 'missing_later', 'v1'):
            check(f'inferred clocks {mode}', [quiet(1)] * 131, mode=mode,
                  origin=0 if mode == 'none' else 1234567 * 44100)
        check('long live clock phase', [quiet(1)] * 2200, mode='initial', origin=1234567 * 44100)
        for initial in (1, 2, 5, 17):
            check(f'static to fragmented phase initial={initial}', [quiet(1)] * 131, initial=initial, oom=True)
        check('static to fragmented growth rollback', [quiet(1)] * 4103, initial=3, segment=4100,
              scales=[1 if a.coarse else 1000, 2 if a.coarse else 90000, 44100], oom=True, bounded=False)

        if a.coarse:
            check('long static zero-tick runs', [quiet(1)] * 2200, classic=True)
        else:
            check('rotated full-period stts', [quiet(1)] * 441, classic=True, fault='shift_stts')
        check('ambiguous prefix then nearest', [quiet(1)] * 131, scales=[1 if a.coarse else 1000], phases=[44100 // 2], segment=1, oom=True)
        check('ambiguous prefix then ceil', [quiet(1)] * 131, scales=[1 if a.coarse else 1000], phases=[44100 - 1], segment=1, oom=True)

        config = asc(4, False, 1)
        scales = [1, 2, 44100] if a.coarse else [1000, 90000, 44100]
        raw([quiet(1)] * 440)
        for fault in ('gap', 'overlap', 'dts', 'duration', 'phase_reset'):
            data = fragmented([quiet(1)] * 883, config, 44100, 1, 1024, segment=440, timescales=scales,
                              fractional=True, fault=fault, phases=[0, 22050, 44099])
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
        print(f'PASS MP4 ESC {suite}: {count} streams, {rejected} rejected inputs, {damaged} invalid-clock tails')


if __name__ == '__main__':
    main()
