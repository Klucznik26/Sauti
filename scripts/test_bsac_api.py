#!/usr/bin/env python3
"""BSAC through public API versus raw-AU PCM, including seek/checkpoints.

External Scala media stays outside the repository. Synthetic streams exercise
SBA/non-SBA, PNS, both frame lengths and grouped short windows.
"""
import argparse
import hashlib
import importlib.util
import itertools
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    value = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(value)
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--prefix', default='')
    parser.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    parser.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    parser.add_argument('--edits-only', action='store_true', help='only the two edit-list/remux cases')
    args = parser.parse_args()
    ffmpeg = shutil.which('ffmpeg')
    if not ffmpeg:
        parser.error('ffmpeg is required as an independent container muxer')
    vm = module('bsac_vm', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = module('bsac_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    count = 0

    def run(command):
        result = subprocess.run([str(x) for x in command], check=False, capture_output=True, timeout=120)
        if result.returncode:
            raise AssertionError(f'{command}: {result.stdout.decode(errors="replace")} {result.stderr.decode(errors="replace")}')

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-api-') as tmp:
        work = Path(tmp)

        def check(name, frames, asc, rate, channels, block, extra=False):
            nonlocal count
            prefix = work / 'in'
            (work / 'in.asc').write_bytes(asc)
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
            run([sys.executable, ROOT / 'tools/mux_raw_aus_mp4.py', prefix, work / 'in.m4a', block])
            common = [work / 'expected.f32', rate, channels, block]
            run([args.probe.resolve(), work / 'in.m4a', *common, *(['--oom'] if extra else [])])
            count += 1
            if extra:
                for container, options in (
                    ('mkv', ['-f', 'matroska']),
                    ('flv', ['-f', 'flv']),
                    ('frag.m4a', ['-movflags', 'frag_keyframe+empty_moov', '-f', 'mp4']),
                ):
                    destination = work / ('in.' + container)
                    run([ffmpeg, '-v', 'error', '-y', '-i', work / 'in.m4a', '-map', '0:a:0', '-c:a', 'copy', *options, destination])
                    run([args.probe.resolve(), destination, *common])
                    count += 1
                # Insert an edit list into our controlled faststart MP4.
                # Movie/media timescales equal the sample rate in this muxer.
                data = bytearray((work / 'in.m4a').read_bytes())
                skip = block + 13
                total = len(frames) * block
                entry = struct.pack('>IIIII', 0, 1, total - skip - 7, skip, 0x10000)
                edit = struct.pack('>I4sI4s', 16 + len(entry), b'edts', 8 + len(entry), b'elst') + entry
                trak = data.index(b'trak') - 4
                moov = data.index(b'moov') - 4
                trak_size = struct.unpack_from('>I', data, trak)[0]
                struct.pack_into('>I', data, trak, trak_size + len(edit))
                struct.pack_into('>I', data, moov, struct.unpack_from('>I', data, moov)[0] + len(edit))
                data[trak + trak_size:trak + trak_size] = edit
                offset_at = data.index(b'stco') + 12
                struct.pack_into('>I', data, offset_at, struct.unpack_from('>I', data, offset_at)[0] + len(edit))
                (work / 'trimmed.m4a').write_bytes(data)
                raw_pcm = (work / 'expected.f32').read_bytes()
                (work / 'trimmed.f32').write_bytes(raw_pcm[skip * channels * 4:(total - 7) * channels * 4])
                run([args.probe.resolve(), work / 'trimmed.m4a', work / 'trimmed.f32', rate, channels, block])
                count += 1
                # epConfig=2/3 and invalid channel configuration must fail at open.
                # Explicit epConfig=1 MP4 is covered by test_bsac_mp4_esc.py.
                for bad_asc in (asc[:2], asc[:2] + bytes([asc[2] | 0x80]), asc[:2] + bytes([asc[2] | 0xc0]),
                                bytes([asc[0], (asc[1] & 0x87) | 0x18, *asc[2:]])):
                    (work / 'in.asc').write_bytes(bad_asc)
                    run([sys.executable, ROOT / 'tools/mux_raw_aus_mp4.py', prefix, work / 'bad.m4a', block])
                    run([args.probe.resolve(), work / 'bad.m4a', '-', rate, channels, block])
            print(f'PASS BSAC API {name}: {len(frames)} AUs, exact PCM and seek/reset', flush=True)

        for i, name in enumerate(('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64')):
            if args.edits_only and i:
                continue
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('external media hash changed')
            frames, asc, meta = vm.extract(data)
            check(name, frames, asc, meta['sample_rate'], meta['channels'], meta['block'], extra=i == 0)
        for sba_mode, block, channels, kind in itertools.product((0, 1), (1024, 960), (1, 2), range(3)):
            if args.edits_only and (sba_mode, block, channels, kind) != (1, 960, 2, 1):
                continue
            pns = kind == 1
            au = bytearray(sba.make_au(channels, 2 if kind == 2 else 0,
                                    31 if pns else 8 if kind == 2 else 1, 13, pns=pns))
            if not sba_mode:
                au[1] &= 0xfe
            asc = ((22 << 11) | (3 << 7) | (channels << 3) | ((block == 960) << 2)).to_bytes(2, 'big') + b'\0'
            check(f'sba={sba_mode} block={block} ch={channels} kind={kind}',
                  [bytes(au)] * 130, asc, 48000, channels, block,
                  extra=sba_mode == 1 and block == 960 and channels == 2 and kind == 1)
        for sba_mode, mode in itertools.product((0, 1), (1, 2)):
            if args.edits_only:
                continue
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if mode == 1 else '28a447be00')
            au = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'))
            au[1] |= sba_mode
            asc = ((22 << 11) | (4 << 7) | (2 << 3)).to_bytes(2, 'big') + b'\0'
            check(f'correlated={mode} sba={sba_mode}', [bytes(au)] * 130, asc, 44100, 2, 1024)
    print(f'PASS BSAC public API: {count} container streams, plus malformed ASC rejection')


if __name__ == '__main__':
    main()
