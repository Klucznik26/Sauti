#!/usr/bin/env python3
"""BSAC explicit ESC input: bit assembly oracle and native PCM equivalence.

Splits are synthetic bit partitions, not claimed normative ESC assignments
or external protected conformance recordings. CRC/FEC is not tested here.
"""
import argparse
import hashlib
import itertools
import json
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT, asc, byte_aligned, load

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--samples', type=Path, required=True)
p.add_argument('--prefix', default='')
p.add_argument('--reference', type=Path, required=True)
p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_esc_join_cases')
p.add_argument('--pcm', type=Path, default=ROOT / 'build/bsac_pcm')
a = p.parse_args()


def run(command, env=None):
    r = subprocess.run([str(x) for x in command], env=env, capture_output=True, timeout=120)
    if r.returncode:
        raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')


with tempfile.TemporaryDirectory(prefix='sauti-bsac-esc-') as tmp:
    work = Path(tmp)
    rng = random.Random(349)
    fixture = bytearray()
    expected = bytearray()
    for i in range(2000):
        size = 8 + i % 2040
        data = bytearray(rng.getrandbits(8) for _ in range(size))
        data[:2] = ((size << 5) | (data[1] & 31)).to_bytes(2, 'big')
        value = ''.join(f'{x:08b}' for x in data)
        count = 1 + i % 6
        cuts = [0] + sorted(rng.randrange(len(value) + 1) for _ in range(count - 1)) + [len(value)]
        fixture.append(count)
        for start, end in zip(cuts, cuts[1:]):
            part = value[start:end]
            # Unused tail bits must be ignored, even when set to one.
            padded = part + '1' * (-len(part) % 8)
            payload = bytes(int(padded[j:j + 8], 2) for j in range(0, len(padded), 8))
            fixture += struct.pack('>H', len(part)) + payload
        expected += struct.pack('>H', size) + data
    (work / 'cases.esc').write_bytes(fixture)
    run([a.native.resolve(), work / 'cases.esc', work / 'native.aus'])
    run([a.reference.resolve(), work / 'cases.esc', work / 'reference.aus'])
    assert (work / 'native.aus').read_bytes() == expected
    assert (work / 'reference.aus').read_bytes() == expected
    print('PASS BSAC ESC: 2000 bit partitions match independent ISO bit-buffer assembly', flush=True)
    vm = load('bsac_esc_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_esc_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    streams = 0

    def check(name, frames, config, target=0):
        global streams
        (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
        (work / 'raw.asc').write_bytes(byte_aligned(config))
        (work / 'esc.asc').write_bytes(byte_aligned(config[:-2] + '01'))
        env = dict(os.environ, BSAC_TARGET=str(target))
        env.pop('BSAC_ESC', None)
        run([a.pcm.resolve(), work / 'raw.asc', work / 'in.aus', work / 'raw.f32'], env)
        env['BSAC_ESC'] = '1'
        run([a.pcm.resolve(), work / 'esc.asc', work / 'in.aus', work / 'esc.f32'], env)
        assert (work / 'raw.f32').read_bytes() == (work / 'esc.f32').read_bytes()
        streams += 1
        print(f'PASS BSAC ESC PCM {name}: {len(frames)} AUs target={target}', flush=True)

    rates = (96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350)
    for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
        data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
        assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
        frames, _, meta = vm.extract(data)
        config = asc(rates.index(meta['sample_rate']), meta['block'] == 960, meta['channels'])
        for target in (0, 16):
            check(name, frames, config, target)
    for mode, small, channels, short in itertools.product((0, 1), (False, True), (1, 2), (False, True)):
        frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
        if not mode:
            frame[1] &= 0xfe
        check(f'SBA={mode} small={small} ch={channels} short={short}', [bytes(frame)] * 3, asc(3, small, channels))
    for mode, correlation in itertools.product((0, 1), (1, 2)):
        prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
        frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
        check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 3, asc(4, False, 2))
    print(f'PASS BSAC ESC: {streams} PCM streams, 2000 independent assembly cases')
