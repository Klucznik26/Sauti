#!/usr/bin/env python3
"""Fixed, synchronized composition shifts for BSAC ESC MP4/fMP4.

PCM is normalized to the first source AU, or sliced according to presentation
edits, after full raw decoding. Bit partitions are synthetic transport fixtures.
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
from test_bsac_mp4_esc_edits import elst


def table(version, runs, flags=0):
    return struct.pack('>II', version << 24 | flags, len(runs)) + b''.join(struct.pack('>II', n, d & 0xffffffff) for n, d in runs)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    vm = load('bsac_cts_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_cts_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-composition-') as tmp:
        work = Path(tmp)

        def pcm(frames, rate=4, channels=1, block=1024):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'full.f32'])
            return (work / 'full.f32').read_bytes()

        def check(name, frames, rate=4, channels=1, block=1024, shift=13, frag=False, skip=None,
                  origin=0, scales=None, initial=0, segment=17, fields='trun', oom=False, bounded=True):
            nonlocal count
            hz = RATES[rate]
            scales = [hz, hz * 2, hz * 3] if scales is None else scales
            assert all(shift * s % hz == 0 for s in scales)
            offsets = [shift * s // hz for s in scales]
            versions = [1 if d < 0 or i % 2 else 0 for i, d in enumerate(offsets)]
            edits = None
            length = len(frames) * block
            if skip is not None:
                start = origin + shift + skip
                assert start >= 0 and all(start * s % hz == 0 for s in scales)
                length -= skip + 7
                edits = [elst(1, length, start * s // hz) for s in scales]
            options = dict(classes=len(scales), timescales=scales, fractional=True, composition=offsets,
                           composition_version=versions, edits=edits, movie_timescale=hz if edits else None, mvhd_version=1)
            if frag:
                data = fragmented(frames, asc(rate, block == 960, channels), hz, channels, block,
                                  time_origin=origin, initial_frames=initial, segment=segment, mode=fields, **options)
            else:
                assert not origin
                data = mux(frames, asc(rate, block == 960, channels), hz, channels, block,
                           reverse=True, interleaved=True, **options)
            (work / 'in.mp4').write_bytes(data)
            raw = pcm(frames, rate, channels, block)
            begin = 0 if skip is None else skip
            (work / 'expected.f32').write_bytes(raw[begin * channels * 4:(begin + length) * channels * 4])
            flags = ['--live-bounded'] if bounded else []
            if oom:
                flags += ['--oom'] + (['--fragment-index'] if frag else [])
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', hz, channels, block, *flags])
            count += 1
            print(f'PASS BSAC ESC composition {name}: exact PCM/trim/seek/reset/WOULD_BLOCK', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            rate, channels, block = RATES.index(meta['sample_rate']), meta['channels'], meta['block']
            check(name + ' static', frames, rate, channels, block, oom=name == 'harp32')
            check(name + ' fragmented edit', frames, rate, channels, block, shift=-13, frag=True,
                  origin=meta['sample_rate'] * 123 + 17, skip=block + 13, oom=name == 'harp32')
        for rate, block, channels in itertools.product(range(13), (1024, 960), (1, 2)):
            check(f'rate={rate} block={block} ch={channels}', [quiet(channels)] * 7, rate, channels, block,
                  shift=-5 if channels == 2 else 5, frag=channels == 2)
        for frag, shift, block, channels in itertools.product((False, True), (0, 13, -13), (1024, 960), (1, 2)):
            check(f'frag={frag} shift={shift} block={block} ch={channels}', [quiet(channels)] * 7,
                  channels=channels, block=block, shift=shift, frag=frag, skip=block + 13)
        for mode, block, channels, short in itertools.product((0, 1), (1024, 960), (1, 2), (False, True)):
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} block={block} ch={channels} short={short}', [bytes(frame)] * 19,
                  channels=channels, block=block, frag=bool(mode), shift=-13 if short else 13, skip=block + 13)
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 19, channels=2, frag=True, shift=-13, skip=1037)
        frame = sba.make_au(2, 0, 31, 13, pns=True)
        check('negative first PTS static', [frame] * 19, channels=2, shift=-1024, skip=1024)
        check('edit before first DTS after negative shift', [frame] * 19, channels=2, shift=-1024, skip=1023, origin=1, frag=True, oom=True)
        for frag in (False, True):
            check(f'unsigned v0 high bit frag={frag}', [quiet(1)] * 7, shift=1 << 31, frag=frag, scales=[44100, 22050, 11025])
            check(f'signed v1 minimum frag={frag}', [quiet(1)] * 7, shift=-(1 << 31), frag=frag, scales=[44100] * 3)
        for fields in ('trex', 'tfhd', 'first', 'negative', 'inherited'):
            check(f'fragment fields={fields}', [quiet(1)] * 131, frag=True, fields=fields, skip=1037,
                  scales=[44100] if fields == 'inherited' else None, oom=True)
        for initial in (1, 65):
            check(f'hybrid initial={initial}', [frame] * 131, channels=2, frag=True, initial=initial, shift=-13, skip=1037, oom=True)
        check('long live composition', [quiet(1)] * 2200, frag=True, shift=-13, skip=131 * 1024 + 13)
        check('hybrid growth rollback', [quiet(1)] * 4103, frag=True, initial=3, segment=4100, skip=1037, oom=True, bounded=False)

        frames, config = [quiet(1)] * 7, asc(4, False, 1)
        good = table(0, [(3, 13), (4, 13)])
        bad_tables = [table(2, [(7, 13)]), table(0, [(7, 13)], flags=1), table(0, []),
                      table(0, [(0, 13), (7, 13)]), table(0, [(6, 13)]), table(0, [(8, 13)]),
                      table(0, [(3, 13), (4, 14)]), table(0, [(7, 0)]), good[:-1], good + b'\0']
        for bad in bad_tables:
            data = mux(frames, config, 44100, 1, 1024, timescales=[44100] * 3,
                       composition=[13] * 3, ctts_tables=[bad, None, None], interleaved=True, reverse=True)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        for options in (dict(fault='duplicate_ctts'), dict(timescales=[1000, 44100, 44100], fractional=True, composition=[1, 13, 13]),
                        dict(edits=[elst(1, 1, 12)] * 3, movie_timescale=44100)):
            settings = dict(composition=[13] * 3, interleaved=True, reverse=True)
            settings.update(options)
            (work / 'bad.mp4').write_bytes(mux(frames, config, 44100, 1, 1024, **settings))
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
        source = [sba.make_au(1, 0, 31, 13, pns=True)] * 35
        raw = pcm(source)
        for shift, initial in ((13, 0), (-13, 0), (13, 3)):
            skip, length = 1037, len(source) * 1024 - 1037 - 7
            data = fragmented(source, config, 44100, 1, 1024, segment=17, initial_frames=initial,
                              composition=[shift] * 3, fault='cts_change', bad_fragment=0 if initial else 1,
                              edits=[elst(1, length, skip + shift)] * 3, movie_timescale=44100)
            (work / 'tail.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'tail.mp4', '-', 44100, 1, 1024]);rejected += 1
            end = (initial if initial else 17) * 1024
            (work / 'prefix.f32').write_bytes(raw[skip * 4:end * 4])
            run([a.probe.resolve(), work / 'tail.mp4', work / 'prefix.f32', 44100, 1, 1024, '--nonseek-only', '--bad-tail']);damaged += 1
        print(f'PASS BSAC ESC composition: {count} streams, {rejected} rejected inputs, {damaged} invalid tails')


if __name__ == '__main__':
    main()
