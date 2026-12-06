#!/usr/bin/env python3
"""Explicit epConfig in legacy AudioVM, including byte-aligned ESC input.

Packet/class splits are synthetic transport tests, not externally recorded
ESC assignments or CRC/FEC conformance files. Partial-byte classes require
additional transport signalling and remain outside this dialect.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT, RATES, asc, byte_aligned, header, load, quiet
from test_bsac_vm_fragments import fragmented
from test_bsac_vm_sequence import transport

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--samples', type=Path, required=True)
p.add_argument('--prefix', default='')
p.add_argument('--descriptor-reference', type=Path, required=True)
p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
a = p.parse_args()
vm = load('bsac_ep_extract', ROOT / 'tools/bsac_vm_dump_aus.py')
sba = load('bsac_ep_sba', ROOT / 'scripts/test_bsac_sba.py')
manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
count = rejected = damaged = 0


def run(command):
    r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
    if r.returncode:
        raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')
    return r.stdout


with tempfile.TemporaryDirectory(prefix='sauti-bsac-vm-ep-') as tmp:
    work = Path(tmp)

    def raw(frames, rate, channels, block):
        (work / 'in.asc').write_bytes(byte_aligned(asc(rate, block == 960, channels)))
        (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
        run([a.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])

    def check(name, frames, ep, rate=4, channels=1, block=1024, streams=3, chunk=7, oom=False):
        global count
        widths = [i % 16 for i in range(streams)]
        h = header(rate, channels, block == 960, streams, seq_bits=widths, ep_config=ep)
        start = h.index(b'\0', 5) + 5
        (work / 'descriptor.bin').write_bytes(h[start:])
        reference = run([a.descriptor_reference.resolve(), work / 'descriptor.bin']).decode().splitlines()
        expected = []
        pos = 16
        for es, width in enumerate(widths):
            pos += 146 if es == 0 else 151
            expected.append(f'{es} 3 22 {rate} {channels} {int(block == 960)} {ep} 1 1 {width} {pos}')
        assert reference == expected
        (work / 'in.mp4').write_bytes(h + byte_aligned(transport(frames, widths, chunk, 2)))
        raw(frames, rate, channels, block)
        run([a.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block,
             *(['--oom'] if oom else [])])
        count += 1
        print(f'PASS AudioVM ep={ep} {name}: {len(frames)} AUs exact PCM/seek/reset and ISO descriptor', flush=True)

    for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
        data = (a.samples / (a.prefix + name + '.mp4')).read_bytes()
        assert hashlib.sha256(data).hexdigest() == manifest[name + '.mp4']['sha256']
        frames, _, meta = vm.extract(data)
        for ep in (0, 1):
            check(name, frames, ep, RATES.index(meta['sample_rate']), meta['channels'], meta['block'], oom=name == 'harp32')
    for ep, rate, small, channels in itertools.product((0, 1), range(13), (False, True), (1, 2)):
        check(f'rate={rate} small={small} ch={channels}', [quiet(channels)], ep, rate, channels, 960 if small else 1024)
    for ep, mode, small, channels, short in itertools.product((0, 1), (0, 1), (False, True), (1, 2), (False, True)):
        frame = bytearray(sba.make_au(channels, 2 if short else 0, 8 if short else 31, 13, pns=not short))
        if not mode:
            frame[1] &= 0xfe
        check(f'SBA={mode} small={small} ch={channels} short={short}', [bytes(frame)] * (3 if short else 130),
              ep, 3, channels, 960 if small else 1024, streams=6)
    for ep, mode, correlation in itertools.product((0, 1), (0, 1), (1, 2)):
        prefix = '0800006464f8000000000c0c' + ('15febcb080' if correlation == 1 else '28a447be00')
        frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= mode
        check(f'SBA={mode} correlated PNS={correlation}', [bytes(frame)] * 3, ep)
    for ep, streams in itertools.product((0, 1), (1, 6)):
        check(f'ES boundary={streams}', [quiet(1)] * 131, ep, streams=streams, chunk=255)
    check('31 ES ep0', [quiet(1)], 0, streams=31)

    raw([quiet(1)], 4, 1, 1024)
    packet = fragmented(quiet(1), 3, 7)
    base = header(streams=3, ep_config=1)
    for ep in (2, 3, [0, 1, 1], [1, 0, 1]):
        (work / 'bad.mp4').write_bytes(header(streams=3, ep_config=ep) + packet)
        run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
    (work / 'bad.mp4').write_bytes(header(streams=7, ep_config=1) + fragmented(quiet(1), 7, 7))
    run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
    for cut in range(1, len(base)):
        (work / 'bad.mp4').write_bytes(base[:cut])
        run([a.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024]);rejected += 1
    for cut in range(1, len(packet)):
        (work / 'tail.mp4').write_bytes(base + packet + packet[:cut])
        run([a.probe.resolve(), work / 'tail.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail']);damaged += 1
    # Independent byte padding inside a partial-bit class is not stripped by
    # guessing: it increases the assembled length and must fail explicitly.
    padded = bytearray(packet);padded[1] += 1;padded[10:10] = b'\0'
    (work / 'tail.mp4').write_bytes(base + packet + padded)
    run([a.probe.resolve(), work / 'tail.mp4', work / 'expected.f32', 44100, 1, 1024, '--bad-tail']);damaged += 1
    print(f'PASS AudioVM explicit epConfig: {count} streams/ISO descriptors, {rejected} rejected headers, {damaged} damaged tails')
