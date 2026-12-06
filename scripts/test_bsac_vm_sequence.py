#!/usr/bin/env python3
"""AudioVM sequence-number syntax, bit-aligned checkpoints and AL fragments.

Sequence values deliberately include constant, wrapping and nonmonotonic
patterns: the legacy ISO VM writes zeros and does not enforce a counter.
Optional external getAccessUnit oracle independently verifies AU assembly.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from test_bsac_vm import ROOT, RATES, asc, bits, byte_aligned, header, load, quiet


def transport(frames, widths, chunk=255, pattern=0):
    result = []
    serial = 0
    for frame in frames:
        begin = 0
        for es, width in enumerate(widths):
            length = len(frame) // len(widths) + (es < len(frame) % len(widths))
            layer = frame[begin:begin + length]
            begin += length
            for offset in range(0, length, chunk):
                payload = layer[offset:offset + chunk]
                flags = ('1' if offset == 0 else '0') + ('1' if offset + len(payload) == length else '0')
                value = 0 if pattern == 0 else serial if pattern == 1 else serial * 173 + es * 97 + 31
                sequence = bits(value & ((1 << width) - 1), width) if width else '000000'
                result.append(bits(es, 8) + bits(len(payload), 8) + flags + sequence +
                              ''.join(bits(byte, 8) for byte in payload))
                serial += 1
    return ''.join(result)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    p.add_argument('--reference', type=Path)
    args = p.parse_args()
    vm = load('bsac_sequence_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_sequence_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = damaged = oracles = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if r.returncode:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-vm-sequence-') as tmp:
        work = Path(tmp)

        def check(name, frames, widths, chunk=255, pattern=0, rate=4, channels=1, block=1024, oom=False):
            nonlocal count, oracles
            body = transport(frames, widths, chunk, pattern)
            (work / 'in.mp4').write_bytes(header(rate, channels, block == 960, len(widths), seq_bits=widths) + byte_aligned(body))
            (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
            expected = b''.join(struct.pack('>I', len(frame)) + frame for frame in frames)
            (work / 'in.aus').write_bytes(expected)
            if args.reference:
                (work / 'packets.bin').write_bytes(byte_aligned(body))
                run([args.reference.resolve(), work / 'packets.bin', ','.join(map(str, widths)), len(frames), work / 'oracle.aus'])
                assert (work / 'oracle.aus').read_bytes() == expected
                oracles += 1
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
            run([args.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block,
                 *(['--oom'] if oom else [])])
            count += 1
            print(f'PASS AudioVM sequence {name}: {len(frames)} AUs, exact PCM/seek/reset', flush=True)

        for width, chunk in itertools.product(range(1, 16), (1, 7, 255)):
            check(f'width={width} chunk={chunk}', [quiet(1)] * 131, [width], chunk,
                  pattern=chunk % 3, oom=width == 1 and chunk == 1)
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
            frames, _, meta = vm.extract(data)
            check(name + ' mixed widths', frames, [1, 6, 15], 17, 2,
                  RATES.index(meta['sample_rate']), meta['channels'], meta['block'])
        for mode, block, channels, short in itertools.product((0, 1), (1024, 960), (1, 2), (False, True)):
            frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
            if not mode:
                frame[1] &= 0xfe
            check(f'SBA={mode} block={block} ch={channels} short={short}', [bytes(frame)] * 130,
                  [0, 1, 6, 14, 15], 3, 2, 3, channels, block)
        check('31 ES mixed widths', [quiet(1)] * 131, [i % 16 for i in range(31)], 1, 2)
        check('long live bit stream', [quiet(1)] * 2200, [3], 1, 2)
        for end_phase in range(8):
            check(f'final phase={(3 * (end_phase + 1)) % 8}', [quiet(1)] * (end_phase + 1), [1], 255)

        # A nonaligned valid prefix followed by every byte truncation of the
        # next AU. More than seven bits cannot be legal final-byte padding.
        frame = quiet(1)
        (work / 'in.asc').write_bytes(byte_aligned(asc(4, False, 1)))
        (work / 'in.aus').write_bytes(struct.pack('>I', len(frame)) + frame)
        run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
        for width in (1, 7, 15):
            first = transport([frame], [width], 7, 2)
            second = transport([frame], [width], 3, 1)
            full = first + second
            bodies = [byte_aligned(full)[:cut] for cut in range((len(first) + 7) // 8 + 1, len(full) // 8)]
            if len(first) % 8:
                bad = bytearray(byte_aligned(first));bad[-1] |= 1;bodies.append(bytes(bad))
            for body in bodies:
                (work / 'tail.mp4').write_bytes(header(streams=1, seq_bits=[width]) + body)
                run([args.probe.resolve(), work / 'tail.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail'])
                damaged += 1
    print(f'PASS AudioVM sequence: {count} streams, {damaged} damaged tails, {oracles} external oracle comparisons')


if __name__ == '__main__':
    main()
