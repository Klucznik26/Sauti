#!/usr/bin/env python3
"""Contiguous AudioVM AL fragments versus independently decoded raw BSAC AUs.

Generated packets follow start/end semantics of the external Audio VM's
getAccessUnit/putAccessUnit. This is synthetic transport coverage, not new
external BSAC conformance media or support for arbitrary ES interleaving.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from test_bsac_vm import ROOT, RATES, asc, byte_aligned, header, load, packets, quiet


def fragmented(frame, streams, limit):
    """Split each ES's contiguous bytes into AL-PDUs, length excludes header."""
    assert 1 <= limit <= 255 and streams <= len(frame)
    output = bytearray()
    begin = 0
    for es in range(streams):
        length = len(frame) // streams + (es < len(frame) % streams)
        layer = frame[begin:begin + length]
        begin += length
        for offset in range(0, length, limit):
            chunk = layer[offset:offset + limit]
            flags = (0x80 if offset == 0 else 0) | (0x40 if offset + len(chunk) == length else 0)
            output += bytes((es, len(chunk), flags)) + chunk
    return bytes(output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--prefix', default='')
    parser.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    parser.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    parser.add_argument('--cli', type=Path, default=ROOT / 'build/maktabasauti_cli')
    parser.add_argument('--tails-only', action='store_true', help='only damaged tails and seek/reset recovery')
    args = parser.parse_args()
    vm = load('bsac_vm_fragment_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_vm_fragment_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = damaged = 0

    def run(command, success=True):
        result = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if (result.returncode == 0) != success:
            raise AssertionError(f'{command}: {result.stdout.decode(errors="replace")} {result.stderr.decode(errors="replace")}')
        return result

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-vm-fragments-') as tmp:
        work = Path(tmp)

        def raw(frames, rate, channels, block):
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

        def check(name, frames, rate=4, channels=1, block=1024, streams=1, limit=1, oom=False):
            nonlocal count
            data = header(rate, channels, block == 960, streams)
            # Mix fragmented and complete ES AUs in the same stream.
            data += b''.join(fragmented(frame, streams, limit) if i % 2 == 0 or len(frame) > 255 * streams
                             else packets(frame, streams) for i, frame in enumerate(frames))
            (work / 'in.mp4').write_bytes(data)
            raw(frames, rate, channels, block)
            run([args.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block,
                 *(['--oom'] if oom else [])])
            count += 1
            print(f'PASS AudioVM fragments {name}: {len(frames)} AUs, exact PCM/seek/reset', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            if args.tails_only:
                break
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            for streams, limit in ((1, 1), (2, 17)):
                check(f'{name} ES={streams} chunk={limit}', frames, RATES.index(meta['sample_rate']),
                      meta['channels'], meta['block'], streams, limit, oom=name == 'harp32' and streams == 1)

        for mode, block, channels, kind in itertools.product((0, 1), (1024, 960), (1, 2), range(3)):
            if args.tails_only:
                break
            frame = bytearray(sba.make_au(channels, 2 if kind == 2 else 0,
                                         31 if kind == 1 else 8 if kind == 2 else 1, 13, pns=kind == 1))
            if not mode:
                frame[1] &= 0xfe
            streams = 31 if channels == 2 and kind == 2 else 3
            check(f'SBA={mode} block={block} ch={channels} kind={kind} ES={streams}',
                  [bytes(frame)] * 130, 3, channels, block, streams, 1 if kind == 0 else 7)

        for rate, small, channels in itertools.product(range(13), (False, True), (1, 2)):
            if args.tails_only:
                break
            check(f'rate={rate} small={small} ch={channels}', [quiet(channels)],
                  rate, channels, 960 if small else 1024, limit=1)

        for size in (63, 64, 254, 255, 256, 510, 511, 2047):
            if args.tails_only:
                break
            # Empty spectrum: remaining AU bytes are unused padding.
            frame = bytearray(quiet(1));frame.extend(b'\0' * max(0, size - len(frame)));del frame[size:]
            frame[0] = size >> 3;frame[1] = (frame[1] & 31) | ((size & 7) << 5)
            for limit in (1, 255):
                check(f'AU bytes={size} chunk={limit}', [bytes(frame)] * 3, limit=limit)

        if not args.tails_only:
            check('long live fragmented stream', [quiet(1)] * 2200, limit=1)

        frame = quiet(1)
        raw([frame], 4, 1, 1024)
        expected = (work / 'expected.f32').read_bytes()
        valid = fragmented(frame, 2, 7)

        def packet(es, flags, body):
            return bytes((es, len(body), flags)) + body

        bad = [packet(0, 0x40, frame),  # continuation without a start
               packet(0, 0, frame),
               packet(0, 0x80, frame[:8]) + packet(0, 0xc0, frame[8:]),  # repeated start
               packet(0, 0x80, frame[:8]) + packet(1, 0x40, frame[8:]),  # changed ES
               packet(0, 0xc0, frame[:8]) + packet(0, 0x40, frame[8:]),  # already ended
               packet(0, 0x81, frame[:8]),  # nonzero reserved pad bits
               packet(0, 0x80, b''),
               packet(0, 0x80, frame[:8]) + packet(0, 0x40, b''),
               packet(0, 0x80, frame[:8]),  # unfinished ES
               packet(0, 0x80, frame[:8]) + b'\0',
               packet(0, 0x80, frame[:8]) + b'\0\x07',
               packet(0, 0x80, frame[:8]) + bytes((0, 7, 0x40)) + frame[8:11],
               fragmented(frame, 2, 7)[:-1],
               b''.join(packet(0, 0x80 if i == 0 else 0, b'x' * 255) for i in range(9))]
        # Every proper prefix of a fragmented two-ES AU is truncated. This
        # covers complete packets with missing continuation and every byte
        # of the three-byte header / payload.
        bad.extend(valid[:cut] for cut in range(1, len(valid)))
        for tail in bad:
            (work / 'tail.mp4').write_bytes(header(streams=2) + valid + tail)
            result = run([args.cli.resolve(), work / 'tail.mp4', work / 'tail.f32'], success=False)
            assert b'read:' in result.stderr
            assert (work / 'tail.f32').read_bytes() == expected
            run([args.probe.resolve(), work / 'tail.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail'])
            damaged += 1
        print(f'PASS AudioVM fragments: {count} streams, {damaged} damaged tails')


if __name__ == '__main__':
    main()
