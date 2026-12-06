#!/usr/bin/env python3
"""BSAC frameLengthType=1: independent LATM/TS muxing versus raw-AU PCM.

Fixed-length transport samples use unchanged repeated AUs from Scala, plus
generated SBA/PNS and short-window AUs. No new conformance media is bundled.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_latm import ROOT, asc, byte_aligned, load, loas, transport_stream


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    p.add_argument('--cli', type=Path, default=ROOT / 'build/maktabasauti_cli')
    args = p.parse_args()
    vm = load('bsac_vm', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = 0

    def run(command, success=True):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if (r.returncode == 0) != success:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')
        return r

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-fixed-') as tmp:
        work = Path(tmp)

        def check(name, frame, config, rate, channels, block, version, group, ts=False):
            nonlocal count
            frames = [bytes(frame)] * (128 if group == 64 else 130)
            (work / 'in.asc').write_bytes(byte_aligned(config))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
            data = loas(config, frames, version, group, fixed=True)
            (work / 'in.loas').write_bytes(data)
            run([args.probe.resolve(), work / 'in.loas', work / 'expected.f32', rate, channels, block])
            count += 1
            if ts:
                for size in (188, 192, 204):
                    (work / 'in.ts').write_bytes(transport_stream(data, size))
                    run([args.probe.resolve(), work / 'in.ts', work / 'expected.f32', rate, channels, block])
                    count += 1
            print(f'PASS fixed BSAC {name}: v{version}, {len(frame)} bytes/AU, {group} AUs/element', flush=True)

        for i, name in enumerate(('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64')):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('external media hash changed')
            frames, _, _ = vm.extract(data)
            for version in (0, 1):
                check(name + ' repeated first AU', frames[0], asc(4, False, 1), 44100, 1, 1024,
                      version, 2, ts=i == 0 and version == 0)
        for sba_mode, block, channels, kind in itertools.product((0, 1), (1024, 960), (1, 2), range(3)):
            pns = kind == 1
            frame = bytearray(sba.make_au(channels, 2 if kind == 2 else 0,
                                        31 if pns else 8 if kind == 2 else 1, 13, pns=pns))
            if not sba_mode:
                frame[1] &= 0xfe
            check(f'sba={sba_mode} block={block} ch={channels} kind={kind}', frame,
                  asc(3, block == 960, channels), 48000, channels, block,
                  sba_mode ^ (block == 960), 2 if pns else 5,
                  ts=sba_mode == 1 and block == 960 and channels == 2 and pns)
        for sba_mode, mode in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if mode == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= sba_mode
            check(f'correlated={mode} sba={sba_mode}', frame, asc(4, False, 2), 44100, 2, 1024, mode - 1, 2)
        # The nine-bit field endpoints encode 20 and 531 BYTES (offset +20).
        for size, version, block, sba_mode in itertools.product((20, 531), (0, 1), (1024, 960), (0, 1)):
            frame = bytearray(sba.make_au(2, 0, 31, 13, pns=True))[:size]
            frame.extend(b'\0' * (size - len(frame)))
            frame[0] = size >> 3
            frame[1] = ((size & 7) << 5) | (frame[1] & 30) | sba_mode
            check(f'endpoint={size} block={block} sba={sba_mode}', frame,
                  asc(4, block == 960, 2), 44100, 2, block, version, 2)
        frame = sba.make_au(2, 0, 31, 13, pns=True)
        check('explicit rate, extended ASC and 64 subframes', frame,
              asc(4, True, 2, True, True), 44100, 2, 960, 1, 64)
        config = asc(4, True, 2)
        # Same ASC but a new fixed size must not be interpreted using old framing.
        for second in (loas(config, [frame + b'\0'], fixed=True), loas(config, [frame], fixed=False)):
            (work / 'change.loas').write_bytes(loas(config, [frame], fixed=True) + second)
            result = run([args.cli.resolve(), work / 'change.loas', work / 'change.f32'], success=False)
            assert b'read: -5 ' in result.stderr  # MAKTABASAUTI_E_UNSUPPORTED_FEATURE
            (work / 'in.asc').write_bytes(byte_aligned(config))
            (work / 'in.aus').write_bytes(struct.pack('>I', len(frame)) + frame)
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'first.f32'])
            assert (work / 'change.f32').read_bytes() == (work / 'first.f32').read_bytes()
    print(f'PASS fixed-length BSAC: {count} streams, exact PCM/seek and framing-change rejection')


if __name__ == '__main__':
    main()
