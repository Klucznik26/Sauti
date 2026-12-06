#!/usr/bin/env python3
"""Native AudioVM/FlexMux transport versus independent raw-AU PCM.

Original Scala media remains external. Generated OLD_DESCRIPTORS exercise
bounded metadata, fragmented host reads and ordered unfragmented AL packets.
This does not claim support for other MPEG-4 Systems descriptor dialects.
"""
import argparse
import hashlib
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from test_bsac_latm import ROOT, asc, bits, byte_aligned, load

RATES = (96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050,
         16000, 12000, 11025, 8000, 7350)


def header(rate=4, channels=1, small=False, streams=2, info=b'Sauti BSAC test', change=None, padding=0, seq_bits=None, ep_config=None):
    value = bits(1, 10) + bits(streams, 5) + '0'
    for layer in range(streams):
        value += bits(layer, 5) + ('10' + bits(layer, 5) if layer else '00') + '0'
        value += bits(0, 8) + bits(5, 6) + '01'
        value += bits(0, 24) + bits(0, 32) + bits(0, 32) + bits(2 if ep_config is None else 3, 8)
        this_rate = (rate + 1) % 13 if change == 'rate' and layer else rate
        this_channels = 3 - channels if change == 'channels' and layer else channels
        value += bits(22, 5) + bits(this_rate, 4) + bits(this_channels, 4) + bits(int(small), 1) + '00'
        if ep_config is not None:
            value += bits(ep_config[layer] if isinstance(ep_config, list) else ep_config, 2)
        value += bits(0xc0 | (seq_bits[layer] if seq_bits else 0), 8)
    descriptor = byte_aligned(value) + b'\0' * padding
    return b'.mp4\n' + info + b'\0' + struct.pack('>I', len(descriptor)) + descriptor


def packets(frame, streams):
    assert streams <= len(frame) <= 255 * streams
    result = bytearray()
    start = 0
    for layer in range(streams):
        size = len(frame) // streams + (layer < len(frame) % streams)
        result += bytes((layer, size, 0xc0)) + frame[start:start + size]
        start += size
    return bytes(result)


def quiet(channels):
    value = bits(64, 11) + bits(0, 4) + '0' + bits(0, 6) + '00'
    value += bits(100, 8) * channels + bits(31, 5)
    value += ('00000' + '000' + '000' + '0000') * channels
    value += '0000' + bits(0, 6) + '0'
    if channels == 2:
        value += '00'
    value += '00' * channels
    return byte_aligned(value).ljust(64, b'\0')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    p.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    p.add_argument('--cli', type=Path, default=ROOT / 'build/maktabasauti_cli')
    p.add_argument('--headers-only', action='store_true', help='only metadata limits, rejections and damaged tails')
    args = p.parse_args()
    vm = load('bsac_vm', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    total = rejected = bad_tails = 0

    def run(command, success=True):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if (r.returncode == 0) != success:
            raise AssertionError(f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}')
        return r

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-vm-') as tmp:
        work = Path(tmp)

        def check(name, data, frames, rate, channels, block, oom=False):
            nonlocal total
            config = asc(rate, block == 960, channels)
            (work / 'in.asc').write_bytes(byte_aligned(config))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            (work / 'in.mp4').write_bytes(data)
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
            run([args.probe.resolve(), work / 'in.mp4', work / 'expected.f32', RATES[rate], channels, block,
                 *(['--oom'] if oom else [])])
            total += 1
            print(f'PASS AudioVM {name}: {len(frames)} AUs, exact PCM/seek/reset', flush=True)

        for i, name in enumerate(('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64')):
            if args.headers_only:
                break
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('external media hash changed')
            frames, _, meta = vm.extract(data)
            check(name + ' original file', data, frames, RATES.index(meta['sample_rate']),
                  meta['channels'], meta['block'], oom=i == 0)
        for sba_mode, block, channels, kind in itertools.product((0, 1), (1024, 960), (1, 2), range(3)):
            if args.headers_only:
                break
            pns = kind == 1
            frame = bytearray(sba.make_au(channels, 2 if kind == 2 else 0,
                                        31 if pns else 8 if kind == 2 else 1, 13, pns=pns))
            if not sba_mode:
                frame[1] &= 0xfe
            streams = 31 if sba_mode and channels == 2 else 1 if pns else 3
            frames = [bytes(frame)] * 130
            data = header(3, channels, block == 960, streams) + packets(frame, streams) * len(frames)
            check(f'sba={sba_mode} block={block} ch={channels} kind={kind} ES={streams}',
                  data, frames, 3, channels, block)
        for sba_mode, mode in itertools.product((0, 1), (1, 2)):
            if args.headers_only:
                break
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if mode == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'));frame[1] |= sba_mode
            frames = [bytes(frame)] * 130
            check(f'correlated={mode} sba={sba_mode}', header(channels=2) + packets(frame, 2) * len(frames),
                  frames, 4, 2, 1024)
        for rate, small, channels in itertools.product(range(13), (False, True), (1, 2)):
            if args.headers_only:
                break
            frame = quiet(channels)
            data = header(rate, channels, small, 1) + packets(frame, 1)
            check(f'ASC rate={rate} small={small} ch={channels}', data, [frame], rate, channels, 960 if small else 1024)
        frame = quiet(1)
        # Metadata limits and a one-byte final layer (31 ES, 32-byte AU).
        tiny = bytes((4, 0)) + frame[2:32]  # 32-byte BSAC frame_length
        check('31 ES with one-byte packets', header(streams=31) + packets(tiny, 31), [tiny], 4, 1, 1024)
        base = header(streams=1)
        end = base.index(b'\0', 5)
        descriptor_size = int.from_bytes(base[end + 1:end + 5], 'big')
        large = header(streams=1, info=b'x' * 65530, padding=65536 - descriptor_size)
        check('maximum bounded metadata', large + packets(frame, 1), [frame], 4, 1, 1024, oom=True)
        if not args.headers_only:
            check('long live stream without growing buffers', header(streams=1) + packets(frame, 1) * 4000,
                  [frame] * 4000, 4, 1, 1024)

        def reject(data):
            nonlocal rejected
            (work / 'bad.mp4').write_bytes(data)
            run([args.probe.resolve(), work / 'bad.mp4', '-', 44100, 1, 1024])
            rejected += 1

        base = header(streams=2)
        end = base.index(b'\0', 5)
        descriptor_at = end + 5
        descriptor_size = int.from_bytes(base[end + 1:end + 5], 'big')
        for n in (0, 1, 5, end, end + 1, descriptor_at, len(base) - 1):
            reject(base[:n])
        for size in (0, 1, 65537, 0xffffffff):
            reject(base[:end + 1] + struct.pack('>I', size) + base[descriptor_at:])
        reject(b'.mp4\n' + b'x' * 65531 + b'\0' + base[end + 1:])
        for change in ('rate', 'channels'):
            reject(header(change=change) + packets(frame, 2))
        # Targeted descriptor bit mutations, independently specified by field.
        for bit in (15, 16, 22, 23, 32, 38, 39, 129, 136, 141, 145, 150, 151, 154):
            data = bytearray(base + packets(frame, 2))
            data[descriptor_at + bit // 8] ^= 0x80 >> (bit % 8)
            reject(data)
        bad = bytearray(base + packets(frame, 2));bad[len(base) - 1] |= 1
        reject(bad)

        prefix = packets(frame, 2)
        bad_packets = [b'\0', b'\0\x20', prefix[:-1], prefix[:35],
                       bytes((1, 32, 0xc0)) + frame[:32], bytes((0, 0, 0xc0)),
                       bytes((0, 32, 0x80)) + frame[:32]]
        wrong_size = bytearray(prefix);wrong_size[3] ^= 1;bad_packets.append(bytes(wrong_size))
        # Include a valid first AU, so a failed scan must not hide the bad tail.
        (work / 'in.asc').write_bytes(byte_aligned(asc(4, False, 1)))
        (work / 'in.aus').write_bytes(struct.pack('>I', len(frame)) + frame)
        run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'first.f32'])
        for bad in bad_packets:
            (work / 'tail.mp4').write_bytes(base + prefix + bad)
            result = run([args.cli.resolve(), work / 'tail.mp4', work / 'tail.f32'], success=False)
            assert b'read:' in result.stderr
            assert (work / 'tail.f32').read_bytes() == (work / 'first.f32').read_bytes()
            bad_tails += 1
        overflow = b''.join(bytes((layer, 255, 0xc0)) + b'\0' * 255 for layer in range(31))
        (work / 'tail.mp4').write_bytes(header(streams=31) + packets(frame, 31) + overflow)
        result = run([args.cli.resolve(), work / 'tail.mp4', work / 'tail.f32'], success=False)
        assert b'read:' in result.stderr
        assert (work / 'tail.f32').read_bytes() == (work / 'first.f32').read_bytes()
        bad_tails += 1
    print(f'PASS AudioVM: {total} streams, {rejected} rejected headers, {bad_tails} damaged tails')


if __name__ == '__main__':
    main()
