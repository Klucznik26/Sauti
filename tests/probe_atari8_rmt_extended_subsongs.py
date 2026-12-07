#!/usr/bin/env python3
"""Check extended RMT sequences using the actual player in an external SAP.

ASAP's RMT metadata scanner rejects these long layouts. Convert a short
fixture, replace its module segment, and select the entry in the verified
single-song INIT wrapper. No player or music bytes are bundled here.
"""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def extended_module(base, channels, all_entries=False, short_jump=False):
    original = base[6:]
    if original[:4] != (b'RMT8' if channels == 8 else b'RMT4'):
        raise ValueError('expected matching standard regression fixture')
    lines = 768 if all_entries else 258
    m = bytearray(0x31 + lines * channels)
    m[:16] = original[:16]
    for offset, address in ((8, 0x4010), (10, 0x4012), (12, 0x4014),
                            (14, 0x4031), (0x10, 0x4016)):
        struct.pack_into('<H', m, offset, address)
    m[0x12:0x16] = bytes((0x29, 0x2d, 0x40, 0x40))
    m[0x16:0x29] = original[0x14:0x27]
    m[0x29:0x2d] = original[0x27:0x2b]
    m[0x2d:0x31] = m[0x29:0x2d]
    m[0x2d] = 0xc7
    for line in range(lines):
        entry = bytearray([255] * channels)
        target = None
        if all_entries:
            if line < 256 or line & 1:
                target = 256 + 2 * line if line < 256 else line - 1
            else:
                entry[0] = 1 if line == 766 else 0
                if channels == 8:
                    entry[4] = entry[0]
        elif line in (254, 257):
            target = 256 if line == 254 else 0
        else:
            entry[0] = 1 if line == 255 else 0
            if channels == 8:
                entry[4] = entry[0]
        if target is not None:
            entry[:4] = bytes((254, 0)) + struct.pack('<H', 0x4031 + target * channels)
        offset = 0x31 + line * channels
        m[offset:offset+channels] = entry
    if short_jump:
        if channels != 8 or all_entries:
            raise ValueError('short jump requires the two-entry stereo layout')
        m = m[:-4]
    return b'\xff\xff' + struct.pack('<HH', 0x4000, 0x4000 + len(m) - 1) + m


def player_sap(original, module, start_line):
    result = []
    blocks = segments(original)
    header, count = re.subn(rb'(?m)^TIME [^\r\n]*', b'TIME 05:00', original[:blocks[0][1]])
    if count != 1:
        raise ValueError('expected one TIME record')
    result.append(header)
    replaced = initialized = 0
    for address, start, end in blocks:
        block = bytearray(original[start:end])
        if address == 0x4000:
            result.append(module[2:])
            replaced += 1
            continue
        if address == 0x0c80:
            # ASAP's checked single-song wrapper is LDA #line, LDX #lo,
            # LDY #hi, JMP RMT_INIT. Change only the selected entry byte.
            if block[4:] != bytes.fromhex('a9 00 a2 00 a0 40 4c 00 06'):
                raise ValueError('unrecognized external INIT wrapper')
            block[5] = start_line
            initialized += 1
        result.append(block)
    if replaced != 1 or initialized != 1:
        raise ValueError('missing or duplicate module/INIT segment')
    return b''.join(result)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mono', type=Path)
    parser.add_argument('stereo', type=Path)
    parser.add_argument('dump', type=Path)
    parser.add_argument('asapscan', type=Path)
    parser.add_argument('--frames', type=int, default=1100)
    args = parser.parse_args()
    if not 1100 <= args.frames <= 2000:
        parser.error('frames must be 1100..2000 to cross the long sequence tail')
    traces = 0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-extended-') as name:
        root = Path(name)
        path, sap = root/'extended.rmt', root/'reference.sap'
        for channels, fixture in ((4, args.mono), (8, args.stereo)):
            subprocess.run([str(args.asapscan.with_name('asapconv').resolve()), '-o', str(sap),
                            str(fixture.resolve())], check=True, capture_output=True)
            original = sap.read_bytes()
            layouts = ((False, False), (True, False))
            if channels == 8:
                layouts += ((False, True),)
            for all_entries, short_jump in layouts:
                module = extended_module(fixture.read_bytes(), channels, all_entries, short_jump)
                path.write_bytes(module)
                for line in (0, 255):
                    sap.write_bytes(player_sap(original, module, line))
                    expected = read_reference(args.asapscan.resolve(), sap, args.frames)
                    run = subprocess.run([str(args.dump.resolve()), str(path), str(args.frames),
                                          '--start-line', str(line)], check=True, capture_output=True, text=True)
                    actual = [[int(x, 16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
                    if len(actual) != args.frames or actual != expected:
                        first = next((i for i, pair in enumerate(zip(actual, expected)) if pair[0] != pair[1]), None)
                        raise RuntimeError(f'{channels=} {all_entries=} {short_jump=} {line=}: mismatch at {first}, lengths={len(actual)}/{len(expected)}')
                    traces += 1
                    print(f'PASS: original extended RMT {channels=} {all_entries=} {short_jump=} {line=}: {len(actual)} register rows', flush=True)
    print(f'PASS: extended RMT player: {traces} traces / {traces * args.frames} register rows; metadata checked separately, no cycle/PCM claim')


if __name__ == '__main__':
    main()
