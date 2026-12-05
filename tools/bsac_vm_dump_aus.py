#!/usr/bin/env python3
"""Extract BSAC AUs from the legacy MPEG-4 Audio VM transport used by Scala.

This .mp4 format is NOT ISO BMFF: it starts with '.mp4\\n', an ASCII info
string ending in NUL, an object descriptor and interleaved FlexMux layers.
Supported dialect: OLD_DESCRIPTORS, omitted epConfig, unfragmented AL-PDUs,
no sequence numbers. Other configurations are refused rather than guessed.
Usage: bsac_vm_dump_aus.py IN.mp4 OUT_PREFIX -> .aus, .asc and .json
"""
import argparse
import json
from pathlib import Path
import struct

RATES = (96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050,
         16000, 12000, 11025, 8000, 7350)


class Bits:
    def __init__(self, data):
        self.data, self.pos = data, 0

    def get(self, n):
        if self.pos + n > len(self.data) * 8:
            raise ValueError('truncated object descriptor')
        value = 0
        for _ in range(n):
            value = (value << 1) | ((self.data[self.pos // 8] >> (7 - self.pos % 8)) & 1)
            self.pos += 1
        return value


def extract(data):
    if not data.startswith(b'.mp4\n'):
        raise ValueError('expected legacy Audio VM transport, not ISO BMFF')
    end = data.find(b'\0', 5, 65536)
    if end < 0 or end + 5 > len(data):
        raise ValueError('missing info terminator or descriptor length')
    size = int.from_bytes(data[end + 1:end + 5], 'big')
    pos = end + 5 + size
    if not 2 <= size <= 65536 or pos > len(data):
        raise ValueError('invalid object descriptor length')
    bits = Bits(data[end + 5:pos])
    bits.get(10)  # object descriptor ID
    streams = bits.get(5)
    if not streams or bits.get(1):
        raise ValueError('unsupported object descriptor extension or zero streams')
    configs = []
    for layer in range(streams):
        es = bits.get(5)
        depends, url = bits.get(1), bits.get(1)
        if depends:
            bits.get(5)
        if es != layer or url or bits.get(1):
            raise ValueError('unsupported ES numbering, URL or extension')
        bits.get(8)  # profile and level
        if bits.get(6) != 5 or bits.get(1) or bits.get(1) != 1:
            raise ValueError('expected downstream audio with specific config')
        bits.get(24)  # decoder buffer size
        bits.get(32)  # maximum bitrate
        bits.get(32)  # average bitrate
        if bits.get(8) != 2 or bits.get(5) != 22:
            raise ValueError('expected two-byte BSAC config')
        rate_index, channels = bits.get(4), bits.get(4)
        frame960 = bits.get(1)
        if rate_index >= len(RATES) or channels not in (1, 2):
            raise ValueError('unsupported BSAC rate or layout')
        if bits.get(1) or bits.get(1):
            raise ValueError('core dependency or BSAC config extension is unsupported')
        # These historical files omit epConfig; the next byte is AL config.
        al = tuple(bits.get(n) for n in (1, 1, 1, 1, 4))
        if al != (1, 1, 0, 0, 0):
            raise ValueError('unsupported AL flags or sequence numbers')
        configs.append((rate_index, channels, frame960))
    if len(set(configs)) != 1:
        raise ValueError('layers have different audio configs')
    if bits.get(len(bits.data) * 8 - bits.pos):
        raise ValueError('nonzero descriptor padding')
    frames, current, expected_layer = [], bytearray(), 0
    while pos < len(data):
        if pos + 3 > len(data):
            raise ValueError('truncated AL header')
        layer, size, flags = data[pos:pos + 3]
        pos += 3
        if layer != expected_layer or flags != 0xc0 or not size or pos + size > len(data):
            raise ValueError('invalid layer order, AL flags or packet length')
        current.extend(data[pos:pos + size])
        pos += size
        expected_layer += 1
        if expected_layer == streams:
            if not 8 <= len(current) <= 2047 or int.from_bytes(current[:2], 'big') >> 5 != len(current):
                raise ValueError('BSAC frame length does not match combined layers')
            frames.append(bytes(current))
            current.clear()
            expected_layer = 0
    if expected_layer or not frames:
        raise ValueError('incomplete final layer set or empty audio')
    index, channels, frame960 = configs[0]
    # Add epConfig=0 to the historical two-byte ASC for current MPEG-4 usage.
    asc16 = (22 << 11) | (index << 7) | (channels << 3) | (frame960 << 2)
    asc = asc16.to_bytes(2, 'big') + b'\0'
    metadata = dict(aot=22, sample_rate=RATES[index], channels=channels,
                    block=960 if frame960 else 1024, layers=streams, frames=len(frames))
    return frames, asc, metadata


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input', type=Path)
    parser.add_argument('prefix', type=Path)
    args = parser.parse_args()
    targets = [Path(str(args.prefix) + ext) for ext in ('.aus', '.asc', '.json')]
    if any(p.resolve() == args.input.resolve() for p in targets):
        parser.error('output would overwrite input')
    try:
        frames, asc, metadata = extract(args.input.read_bytes())
    except ValueError as error:
        parser.error(str(error))
    targets[0].write_bytes(b''.join(struct.pack('>I', len(au)) + au for au in frames))
    targets[1].write_bytes(asc)
    targets[2].write_text(json.dumps(metadata, indent=2) + '\n')
    print(json.dumps(metadata))


if __name__ == '__main__':
    main()
