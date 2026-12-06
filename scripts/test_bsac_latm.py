#!/usr/bin/env python3
"""Independent LOAS/LATM and MPEG-TS builders for native BSAC integration.

Expected PCM comes from raw AU decoding. No external media is bundled.
"""
import argparse
import hashlib
import importlib.util
import itertools
import json
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    result = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(result)
    return result


def bits(value, width):
    return format(value, f'0{width}b')


def asc(rate_index, small, channels, explicit=False, extension=False):
    value = bits(22, 5) + bits(15 if explicit else rate_index, 4)
    if explicit:
        value += bits(44100, 24)
    value += bits(channels, 4) + bits(int(small), 1) + '0' + bits(int(extension), 1)
    if extension:
        value += bits(3, 5) + bits(321, 11) + '0'
    return value + '00'  # epConfig is present even without extensionFlag


def byte_aligned(value):
    value += '0' * (-len(value) % 8)
    return int(value, 2).to_bytes(len(value) // 8, 'big')


def loas(config, frames, version=0, group=1, repeat=3, fixed=False):
    assert len(frames) % group == 0
    fixed_size = len(frames[0]) if fixed else 0
    if fixed:
        assert 20 <= fixed_size <= 531 and all(len(frame) == fixed_size for frame in frames)
    output = bytearray()
    for element, start in enumerate(range(0, len(frames), group)):
        has_config = element == 0 or repeat and element % repeat == 0
        value = '0' if has_config else '1'
        if has_config:
            value += bits(version, 1)
            if version:
                value += '0' + '00' + bits(0, 8)  # versionA, taraBufferFullness
            value += '1' + bits(group - 1, 6) + bits(0, 4) + bits(0, 3)
            if version:
                value += '00' + bits(len(config) + 5, 8)
            value += config + ('11111' if version else '')
            value += ('001' + bits(fixed_size - 20, 9)) if fixed else ('000' + bits(255, 8))
            # Exercise otherData and CRC syntax without changing audio data.
            value += '1'
            value += ('00' if version else '0') + bits(13, 8)
            value += '1' + bits(0x5a, 8)
        for frame in frames[start:start + group]:
            if not fixed:
                length = len(frame)
                while length >= 255:
                    value += bits(255, 8)
                    length -= 255
                value += bits(length, 8)
            value += ''.join(bits(byte, 8) for byte in frame)
        value += '1' * 13  # otherData
        body = byte_aligned(value)
        assert 0 < len(body) <= 8191
        output += bytes((0x56, 0xe0 | (len(body) >> 8), len(body) & 255)) + body
    return bytes(output)


def transport_stream(elementary, packet_size):
    packets = bytearray()
    counters = {}

    def packet(pid, start, payload):
        cc = counters.get(pid, 0)
        counters[pid] = (cc + 1) & 15
        header = bytes((0x47, (0x40 if start else 0) | (pid >> 8), pid & 255))
        if len(payload) < 184:
            fill = 183 - len(payload)
            adaptation = bytes((fill,)) + (b'\0' + b'\xff' * (fill - 1) if fill else b'')
            data = header + bytes((0x30 | cc,)) + adaptation + payload
        else:
            data = header + bytes((0x10 | cc,)) + payload
        assert len(data) == 188
        packets.extend((b'\0' * 4 if packet_size == 192 else b'') + data +
                       (b'\xff' * 16 if packet_size == 204 else b''))

    def section(pid, data):
        crc = 0xffffffff
        for value in data:
            crc ^= value << 24
            for _ in range(8):
                crc = ((crc << 1) ^ (0x04c11db7 if crc & 0x80000000 else 0)) & 0xffffffff
        packet(pid, True, b'\0' + data + struct.pack('>I', crc))

    section(0, bytes.fromhex('00b00d0001c100000001e020'))
    section(0x20, bytes.fromhex('02b0120001c10000e031f00011e031f000'))
    for start in range(0, len(elementary), 4000):
        chunk = elementary[start:start + 4000]
        pes = b'\0\0\1\xc0' + struct.pack('>H', len(chunk) + 3) + b'\x80\0\0' + chunk
        for offset in range(0, len(pes), 184):
            packet(0x31, offset == 0, pes[offset:offset + 184])
    return bytes(packets)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--prefix', default='')
    parser.add_argument('--probe', type=Path, default=ROOT / 'build/test_bsac_api')
    parser.add_argument('--raw', type=Path, default=ROOT / 'build/bsac_pcm')
    parser.add_argument('--cli', type=Path, default=ROOT / 'build/maktabasauti_cli')
    args = parser.parse_args()
    vm = load('bsac_vm', ROOT / 'tools/bsac_vm_dump_aus.py')
    sba = load('bsac_sba', ROOT / 'scripts/test_bsac_sba.py')
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    total = 0

    def run(command, success=True):
        result = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        if (result.returncode == 0) != success:
            raise AssertionError(f'{command}: {result.stdout.decode(errors="replace")} {result.stderr.decode(errors="replace")}')
        return result

    with tempfile.TemporaryDirectory(prefix='sauti-bsac-latm-') as tmp:
        work = Path(tmp)

        def check(name, frames, config, rate, channels, block, version, group, ts=False):
            nonlocal total
            (work / 'in.asc').write_bytes(byte_aligned(config))
            (work / 'in.aus').write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'expected.f32'])
            data = loas(config, frames, version, group)
            (work / 'in.loas').write_bytes(data)
            common = [work / 'expected.f32', rate, channels, block]
            run([args.probe.resolve(), work / 'in.loas', *common])
            total += 1
            if ts:
                for packet_size in (188, 192, 204):
                    (work / 'in.ts').write_bytes(transport_stream(data, packet_size))
                    run([args.probe.resolve(), work / 'in.ts', *common])
                    total += 1
            print(f'PASS BSAC LATM {name}: v{version}, {group} AUs/element, PCM and seek/reset', flush=True)

        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('external media hash changed')
            frames, _, meta = vm.extract(data)
            for version in (0, 1):
                check(name, frames, asc(4, False, 1), meta['sample_rate'], 1, 1024,
                      version, 1, ts=name == 'harp32' and version == 0)
        for sba_mode, block, channels, kind in itertools.product((0, 1), (1024, 960), (1, 2), range(3)):
            pns = kind == 1
            frame = bytearray(sba.make_au(channels, 2 if kind == 2 else 0,
                                        31 if pns else 8 if kind == 2 else 1, 13, pns=pns))
            if not sba_mode:
                frame[1] &= 0xfe
            check(f'sba={sba_mode} block={block} ch={channels} kind={kind}', [bytes(frame)] * 130,
                  asc(3, block == 960, channels), 48000, channels, block,
                  sba_mode ^ (block == 960), 2 if pns else 5,
                  ts=sba_mode == 1 and block == 960 and channels == 2 and pns)
        for sba_mode, mode in itertools.product((0, 1), (1, 2)):
            prefix = '0800006464f8000000000c0c' + ('15febcb080' if mode == 1 else '28a447be00')
            frame = bytearray(bytes.fromhex(prefix).ljust(64, b'\0'))
            frame[1] |= sba_mode
            check(f'correlated={mode} sba={sba_mode}', [bytes(frame)] * 130,
                  asc(4, False, 2), 44100, 2, 1024, mode - 1, 2)
        # Explicit sampling frequency, extensionFlag and the 64-subframe limit.
        frame = sba.make_au(2, 0, 31, 13, pns=True)
        for version, explicit, extension in ((0, True, False), (1, True, True), (0, False, True)):
            check(f'explicit={explicit} extension={extension}', [frame] * 128,
                  asc(4, True, 2, explicit, extension), 44100, 2, 960, version, 64)
        # Changed ASC with the same rate/channels/frame size must not use old history.
        good = asc(4, True, 2)
        changed = asc(4, True, 2, extension=True)
        (work / 'change.loas').write_bytes(loas(good, [frame]) + loas(changed, [frame]))
        result = run([args.cli.resolve(), work / 'change.loas', work / 'change.f32'], success=False)
        assert b'read:' in result.stderr
        (work / 'in.asc').write_bytes(byte_aligned(good))
        (work / 'in.aus').write_bytes(struct.pack('>I', len(frame)) + frame)
        run([args.raw.resolve(), work / 'in.asc', work / 'in.aus', work / 'first.f32'])
        assert (work / 'change.f32').read_bytes() == (work / 'first.f32').read_bytes()
    print(f'PASS BSAC LOAS/TS: {total} streams; changed ASC rejected after the valid prefix')


if __name__ == '__main__':
    main()
