#!/usr/bin/env python3
"""Exact synchronized unit-rate edits for BSAC ESC MP4/fMP4.

Expected PCM is sliced only after decoding all raw AUs, retaining priming/PNS.
ESC bit partitions are synthetic transport tests, not protected conformance media.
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


def elst(version, segment, start, speed=0x10000, count=1, flags=0):
    entry = struct.pack('>QqI', segment, start, speed) if version else struct.pack('>IiI', segment, start, speed)
    return struct.pack('>II', version << 24 | flags, count) + entry



def contiguous_elst(version, start, duration, media_scale, movie_scale, rate, parts):
    media_unit = rate // math.gcd(rate, media_scale)
    movie_unit = rate // math.gcd(rate, movie_scale)
    unit = media_unit * movie_unit // math.gcd(media_unit, movie_unit)
    cuts = sorted({0, duration} | {duration * i // parts // unit * unit for i in range(1, parts)})
    entries = []
    for lo, hi in zip(cuts, cuts[1:]):
        assert (start + lo) * media_scale % rate == 0 and (hi - lo) * movie_scale % rate == 0
        entries.append(((hi - lo) * movie_scale // rate, (start + lo) * media_scale // rate))
    if any(segment > 0xffffffff or begin > 0x7fffffff for segment, begin in entries):
        version = 1
    return struct.pack('>II', version << 24, len(entries)) + b''.join(elst(version, segment, begin)[8:] for segment, begin in entries)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--fragmented', action='store_true', help='fragmented and hybrid sources with zero media origin')
    p.add_argument('--nonzero-origin', action='store_true', help='absolute edits and nonzero exact first DTS (requires --fragmented)')
    p.add_argument('--contiguous', action='store_true', help='split edits into adjacent segments, independently per class')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    if a.nonzero_origin and not a.fragmented:
        p.error('--nonzero-origin requires --fragmented')
    vm = load('bsac_edit_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_edit_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0
    suite = 'fMP4' if a.fragmented else 'MP4'

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-edits-') as tmp:
        work = Path(tmp)

        def pcm(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'full.f32'])
            return (work / 'full.f32').read_bytes()

        def check(name, frames, rate=4, channels=1, block=1024, scales=None, skip=None,
                  duration=None, movie_scale=None, mvhd=0, oom=False, fault=None, use_edits=True,
                  initial=0, segment=17, fields='trun', bounded=True, origin=None, tfdt='alternate', parts=None, shift=0):
            nonlocal count
            hz = RATES[rate]
            scales = [hz, hz * 2, hz * 3] if scales is None else scales
            skip = block + 13 if skip is None else skip
            duration = len(frames) * block - skip - 7 if duration is None else duration
            movie_scale = hz * 3 if movie_scale is None else movie_scale
            assert duration > 0 and duration * movie_scale % hz == 0
            if origin is None:
                origin = hz * ((1 << 32) - 4096) + (17 if all(s % hz == 0 for s in scales) else 0) if a.nonzero_origin and not initial else 0
            start = origin + skip + shift
            assert start >= 0 and all(start * s % hz == 0 and shift * s % hz == 0 for s in scales)
            edits = []
            for i, scale in enumerate(scales):
                version = 1 if max(duration * movie_scale // hz, start * scale // hz) > 0x7fffffff else i % 2
                if a.contiguous or parts is not None:
                    edits.append(contiguous_elst(version, start, duration, scale, movie_scale, hz, parts or (2 + i * 2)))
                else:
                    edits.append(elst(version, duration * movie_scale // hz, start * scale // hz))
            options = dict(classes=len(scales), timescales=scales, fractional=True, mdhd_version=mvhd,
                           edits=edits if use_edits else None, movie_timescale=movie_scale, mvhd_version=mvhd,
                           composition=[shift * s // hz for s in scales] if shift else None)
            if a.fragmented:
                data = fragmented(frames, asc(rate, block == 960, channels), hz, channels, block,
                                  initial_frames=initial, segment=segment, mode=fields, init_fault=fault, time_origin=origin, tfdt_mode=tfdt, **options)
            else:
                data = mux(frames, asc(rate, block == 960, channels), hz, channels, block,
                           reverse=True, interleaved=True, fault=fault, **options)
            (work / 'in.mp4').write_bytes(data)
            raw = pcm(frames, rate, channels, block)
            (work / 'expected.f32').write_bytes(raw[skip * channels * 4:(skip + duration) * channels * 4])
            flags = ['--live-bounded'] if bounded else []
            if oom:
                flags += ['--oom'] + (['--fragment-index'] if a.fragmented else [])
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', hz, channels, block, *flags])
            count += 1
            print(f'PASS {suite} ESC edit {name}: exact trimmed PCM/seek/reset/WOULD_BLOCK', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], oom=name == 'harp32')
        for rate, block, channels in itertools.product(range(13), (1024, 960), (1, 2)):
            check(f'rate={rate} block={block} ch={channels}', [quiet(channels)] * 7,
                  rate, channels, block, mvhd=channels - 1)
        for mode, block, channels, short in itertools.product((0, 1), (1024, 960), (1, 2), (False, True)):
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} block={block} ch={channels} short={short}', [bytes(frame)] * 19,
                  channels=channels, block=block, mvhd=mode)
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 19, channels=2)
        frame = sba.make_au(2, 0, 31, 13, pns=True)
        check('PNS checkpoint after trimmed priming', [frame] * 200, channels=2, skip=65 * 1024 + 13, oom=True)
        for mvhd in (0, 1):
            check(f'coarse edit clocks mvhd={mvhd}', [quiet(1)] * 131,
                  scales=[1, 2, 43, 44, 44100, 1000], skip=44100, mvhd=mvhd, oom=True)
            check(f'zero priming mvhd={mvhd}', [quiet(1)] * 7, skip=0, mvhd=mvhd)
        check('one sample only', [frame] * 7, channels=2, duration=1)
        check('complete source', [frame] * 7, channels=2, skip=0, duration=7 * 1024)
        if not a.fragmented:
            check('edit precedence over SMPB', [frame] * 7, channels=2, fault='smpb')
            check('unchanged SMPB without edits', [frame] * 7, channels=2, skip=2 * 1024 + 9, fault='smpb', use_edits=False)
        if a.fragmented:
            for initial in (1, 2, 65):
                check(f'hybrid initial={initial}', [frame] * 131, channels=2, initial=initial, oom=True)
            for fields in ('trex', 'tfhd', 'first', 'negative', 'inherited'):
                check(f'fragment defaults={fields}', [quiet(1)] * 131, fields=fields,
                      scales=[44100] if fields == 'inherited' else None, oom=True)
            check('long live edited source', [quiet(1)] * 2200, skip=131 * 1024 + 13)
            check('hybrid growth rollback', [quiet(1)] * 4103, initial=3, segment=4100, oom=True, bounded=False)
            if a.nonzero_origin:
                for origin in (1, 1 << 62, (1 << 63) - 7 * 1024 - 1):
                    check(f'exact signed media origin={origin}', [quiet(1)] * 7, scales=[44100], origin=origin, oom=True)
                for mode in ('initial', 'missing_later'):
                    check(f'inferred normalized edit {mode}', [quiet(1)] * 131, tfdt=mode, oom=True)



        if a.contiguous:
            for shift in (-13, 13):
                check(f'contiguous presentation edit shift={shift}', [frame] * 131, channels=2, parts=17, shift=shift, oom=True)
            check('long contiguous list', [frame] * 131, channels=2, parts=1024, oom=True)
            if a.fragmented:
                check('zero-origin contiguous list', [frame] * 131, channels=2, origin=0, parts=5, oom=True)

        frames = [quiet(1)] * 7
        hz, block, skip, duration = 44100, 1024, 1037, 7 * 1024 - 1037 - 7
        config = asc(4, False, 1)
        good = [elst(1, duration, skip)] * 3

        def reject(name, edits=None, movie=hz, mvhd=1, scales=None, fragments=None, fault=None, origin=0):
            nonlocal rejected
            scales = [hz] * 3 if scales is None else scales
            options = dict(edits=good if edits is None else edits, movie_timescale=movie, mvhd_version=mvhd,
                           timescales=scales, fractional=True, fault=fault)
            fragments = a.fragmented if fragments is None else fragments
            if fragments:
                options.pop('fault')
                data = fragmented(frames, config, hz, 1, block, init_fault=fault, time_origin=origin, **options)
            else:
                data = mux(frames, config, hz, 1, block, interleaved=True, reverse=True, **options)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', hz, 1, block])
            rejected += 1
            print(f'PASS {suite} ESC edit rejected {name}', flush=True)

        reject('missing mvhd', movie=None)
        reject('zero movie scale', movie=0)
        reject('unsupported mvhd version', mvhd=2)
        for name, bad in (
            ('elst flags', elst(1, duration, skip, flags=1)),
            ('elst version', elst(2, duration, skip)),
            ('empty count', elst(1, duration, skip, count=0)),
            ('repeated segments', elst(1, duration, skip, count=2) + good[0][8:]),
            ('negative media time', elst(1, duration, -1)),
            ('negative v0 media time', elst(0, duration, -1)),
            ('dwell rate', elst(1, duration, skip, speed=0)),
            ('double rate', elst(1, duration, skip, speed=0x20000)),
            ('fractional rate', elst(1, duration, skip, speed=0x10001)),
            ('empty duration', elst(1, 0, skip)),
            ('truncated elst', good[0][:-1]),
            ('trailing elst', good[0] + b'\0'),
            ('missing class edit', None),
            ('different priming', elst(1, duration, skip + 1)),
            ('different duration', elst(1, duration - 1, skip)),
            ('skip at EOF', elst(1, 1, len(frames) * block)),
            ('duration past EOF', elst(1, len(frames) * block, skip)),
            ('huge media time', elst(1, duration, (1 << 63) - 1)),
        ):
            reject(name, [bad, good[1], good[2]])
        reject('nonintegral edit duration', movie=hz + 1)
        reject('nonintegral media start', scales=[hz + 1, hz, hz])
        reject('duration rescale overflow', edits=[elst(1, (1 << 64) - 1, 0)] * 3, movie=1)
        reject('media rescale overflow', edits=[elst(1, duration, (1 << 63) - 1)] * 3, scales=[1] * 3)
        reject('fragmented edit past EOF', edits=[elst(1, len(frames) * block, skip)] * 3, fragments=True)
        for fault in ('duplicate_elst', 'duplicate_edts', 'duplicate_mvhd'):
            reject(fault, fault=fault)
        if a.contiguous:
            half = duration // 2
            def sequence(entries):
                return struct.pack('>II', 0x1000000, len(entries)) + b''.join(elst(1, segment, begin, speed=speed)[8:] for segment, begin, speed in entries)
            for name, entries in (
                ('gap', [(half, skip, 0x10000), (duration - half, skip + half + 1, 0x10000)]),
                ('overlap', [(half, skip, 0x10000), (duration - half, skip + half - 1, 0x10000)]),
                ('reordered', [(half, skip, 0x10000), (duration - half, skip - 1, 0x10000)]),
                ('zero segment', [(0, skip, 0x10000), (duration, skip, 0x10000)]),
                ('empty segment', [(1, -1, 0x10000), (duration, skip, 0x10000)]),
                ('later rate change', [(half, skip, 0x10000), (duration - half, skip + half, 0x20000)]),
            ):
                reject(name, edits=[sequence(entries), good[1], good[2]])
            # The combined movie duration is integral; each half-sample segment is not.
            reject('fractional internal movie boundary', edits=[sequence([(1, 2 * skip, 0x10000), (2 * duration - 1, 2 * skip + 1, 0x10000)])] * 3,
                   movie=2 * hz, scales=[2 * hz] * 3)
            # The first edit ends on a sample, but the next media_time does not.
            reject('fractional internal media boundary', edits=[sequence([(1, 2 * skip, 0x10000), (duration - 1, 2 * skip + 3, 0x10000)])] * 3,
                   scales=[2 * hz] * 3)
            huge = (1 << 64) - 1
            first = (huge // 0xffffffff) * hz
            reject('movie duration accumulation overflow', edits=[sequence([(huge, 0, 0x10000), (huge, first, 0x10000)])] * 3,
                   movie=0xffffffff)
        if a.fragmented:
            reject('edit starts before source origin', origin=skip + 1)
            reject('edit endpoint overflow', edits=[elst(1, (1 << 63) + 1, (1 << 63) - 1)] * 3)
            if a.nonzero_origin:
                for name, scales, starts in (
                    ('fractional core origin', [1000, 44100], [1, 44]),
                    ('different exact core origins', [1, 44100], [0, 1]),
                    ('origin rescale overflow', [1], [(1 << 64) - 1]),
                ):
                    data = fragmented([quiet(1)] * 131, config, hz, 1, block, classes=len(scales), segment=131,
                                      timescales=scales, fractional=True, quantized_origin=True, start_times=starts,
                                      edits=[elst(1, 1, scale) for scale in scales], movie_timescale=hz, mvhd_version=1)
                    (work / 'bad-origin.mp4').write_bytes(data)
                    run([a.probe.resolve(), work / 'bad-origin.mp4', '-', hz, 1, block]);rejected += 1
                    print(f'PASS {suite} ESC edit rejected {name}', flush=True)


            def bad_tail(name, source, start, length, fault=None, truncate=0, segment=3):
                nonlocal rejected, damaged
                origin = hz * 123 + 17 if a.nonzero_origin else 0
                edits = [elst(1, length, origin + start)] * 3
                data = fragmented(source, config, hz, 1, block, segment=segment, time_origin=origin,
                                  edits=edits, movie_timescale=hz, mvhd_version=1, fault=fault)
                if truncate:
                    data = data[:-truncate]
                (work / 'tail.mp4').write_bytes(data)
                # Malformed metadata or an edit beyond the full source must
                # fail seekable open. A truncated mdat fails during reads.
                if not truncate:
                    run([a.probe.resolve(), work / 'tail.mp4', '-', hz, 1, block]);rejected += 1
                complete = (segment if fault else len(source) - (1 if truncate else 0)) * block
                raw = pcm(source)
                (work / 'prefix.f32').write_bytes(raw[start * 4:max(start, complete) * 4])
                flags = ['--bad-tail'] + ([] if truncate else ['--nonseek-only'])
                run([a.probe.resolve(), work / 'tail.mp4', work / 'prefix.f32', hz, 1, block, *flags])
                damaged += 1
                print(f'PASS {suite} ESC edit tail {name}', flush=True)

            source = [quiet(1)] * 9
            for fault in ('gap', 'overlap', 'dts', 'duration'):
                bad_tail(fault, source, skip, len(source) * block - skip - 7, fault=fault)
            bad_tail('EOF before edited endpoint', source, skip, len(source) * block - skip + 1)
            bad_tail('EOF during priming', source, len(source) * block + 1, 1)
            bad_tail('huge priming identity conversion', source, 1 << 62, 1)
            bad_tail('huge advertised duration', source, 0, 1 << 62)
            bad_tail('truncated final AU', source, skip, len(source) * block - skip - 7, truncate=1)
        print(f'PASS {suite} ESC edits: {count} streams, {rejected} rejected inputs, {damaged} invalid tails')


if __name__ == '__main__':
    main()
