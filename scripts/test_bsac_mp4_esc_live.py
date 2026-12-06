#!/usr/bin/env python3
"""Forward-only MP4 BSAC ESC: interleaved samples, padb and resumable reads."""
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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--layouts-only', action='store_true', help='only rejected layouts and damaged tails')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    a = p.parse_args()
    vm = load('bsac_mp4_live_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_mp4_live_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = rejected = damaged = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-mp4-esc-live-') as tmp:
        work = Path(tmp)

        def raw(frames, rate, channels, block):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, classes=3, gap=33, boxes=False, oom=False):
            nonlocal count
            (work / 'in.mp4').write_bytes(mux(frames, asc(rate, block == 960, channels), RATES[rate], channels, block,
                                             classes=classes, reverse=True, interleaved=True, gap=gap, mdat_per_au=boxes))
            raw(frames, rate, channels, block)
            run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block,
                 '--live-bounded', *(['--oom'] if oom else [])])
            count += 1
            print(f'PASS live MP4 ESC {name}: {len(frames)} AUs exact PCM, seek/reset and WOULD_BLOCK', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            if a.layouts_only:
                break
            data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name, frames, RATES.index(meta['sample_rate']), meta['channels'], meta['block'],
                  classes=6, boxes=True, oom=name == 'harp32')
        for mode, small, channels, short in itertools.product((0, 1), (False, True), (1, 2), (False, True)):
            if a.layouts_only:
                break
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} small={small} ch={channels} short={short}', [bytes(frame)] * (3 if short else 130),
                  3, channels, 960 if small else 1024, classes=6, boxes=bool(mode))
        for classes in range(1, 7):
            if a.layouts_only:
                break
            check(f'classes={classes}', [quiet(1)] * 131, classes=classes, gap=257, boxes=True)
        for rate, small, channels in itertools.product(range(13), (False, True), (1, 2)):
            if a.layouts_only:
                break
            check(f'rate={rate} small={small} ch={channels}', [quiet(channels)], rate, channels, 960 if small else 1024)
        for mode, correlation in itertools.product((0, 1), (1, 2)):
            if a.layouts_only:
                break
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
            check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 131, channels=2, boxes=True)
        if not a.layouts_only:
            check('long stream, stable host memory', [quiet(1)] * 2200, classes=6, gap=33, boxes=True)

        # Layouts requiring backward reads still work on seekable sources;
        # forward-only open must fail before returning any decoder handle.
        raw([quiet(1)] * 3, 4, 1, 1024)
        for classes in (2, 3, 6):
            data = mux([quiet(1)] * 3, asc(4, False, 1), 44100, 1, 1024, classes=classes)
            (work / 'bad.mp4').write_bytes(data)
            run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--seekable-only']);rejected += 1
        data = mux([quiet(1)] * 3, asc(4, False, 1), 44100, 1, 1024, interleaved=True, faststart=False)
        (work / 'bad.mp4').write_bytes(data)
        run([a.probe.resolve(), work / 'bad.mp4', work / 'expected.f32', 44100, 1, 1024, '--seekable-only']);rejected += 1

        valid = bytearray(mux([quiet(1)] * 3, asc(4, False, 1), 44100, 1, 1024, interleaved=True))
        first = valid.index(b'stco') + 12
        second = valid.index(b'stco', first) + 12
        for at, offset in ((first, 0), (second, struct.unpack_from('>I', valid, first)[0])):
            bad = bytearray(valid);struct.pack_into('>I', bad, at, offset)
            (work / 'bad.mp4').write_bytes(bad)
            run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024, '--nonseek-reject']);rejected += 1

        raw([quiet(1)], 4, 1, 1024)
        for boxes in (False, True):
            valid = mux([quiet(1)] * 2, asc(4, False, 1), 44100, 1, 1024,
                        interleaved=True, gap=33, mdat_per_au=boxes)
            for cut in (1, 2, 7, 31):
                (work / 'tail.mp4').write_bytes(valid[:-cut])
                run([a.probe.resolve(), work / 'tail.mp4', work / 'expected.f32', 44100, 1, 1024,
                     '--nonseek-only', '--bad-tail']);damaged += 1
            padded = mux([quiet(1)] * 2, asc(4, False, 1), 44100, 1, 1024, fault='tail_pad',
                         interleaved=True, gap=33, mdat_per_au=boxes)
            (work / 'tail.mp4').write_bytes(padded)
            run([a.probe.resolve(), work / 'tail.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail']);damaged += 1
        print(f'PASS live MP4 ESC: {count} streams, {rejected} forward-layout rejections, {damaged} damaged tails')


if __name__ == '__main__':
    main()
