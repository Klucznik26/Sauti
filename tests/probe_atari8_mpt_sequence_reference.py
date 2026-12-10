#!/usr/bin/env python3
"""Synthetic control-state comparison against an externally supplied MPT player.

No external player/music bytes are bundled. Assemble the original mpt.asx
separately with xasm -o mpt.obx -t mpt.labels. Sampler stays disabled.
"""
import argparse
import os
from pathlib import Path
import random
import re
import struct
import subprocess
import tempfile


def fixture(rows, tempo, seed, *, padded=False, crossed=False, gap=False, blank=False):
    rng = random.Random(seed)
    logical = [8, 10, 4, 4] if gap else ([8, 6, 6, 6] if padded else [8]*4)
    track_bytes = sum(logical)
    first = 0x1ca + track_bytes
    bias = 32 - track_bytes if padded else 0
    data = bytearray(6 + first + bias + 48 + 4*256)
    data[:6] = struct.pack('<HHH', 0xffff, 0x4000, 0x4000 + len(data) - bias - 7)
    struct.pack_into('<H', data, 6, 0x4000 + first)
    struct.pack_into('<H', data, 6+62, 0x4000 + first)
    for i in range(256):
        data[0xc6+i] = (i*37+(seed&255))&255
    address = 0x4000 + 0x1ca
    for channel in range(4):
        data[0x1c6+channel] = address & 255
        data[0x1ca+channel] = address >> 8
        address += logical[channel]
        physical = 8 if padded else logical[channel]
        offset = 0x1d0 + (8*channel if padded else sum(logical[:channel]))
        track = bytearray((channel, (254+channel)&255, 0xfe, 0, 0xfe, 0, 0xfe, 0))
        if not crossed and not gap:
            track[2:4] = bytes((0xff, 0))  # Keep time-progressing loops running to the call cap.
        if crossed:
            if channel == 1:
                track[:2] = bytes((0xff, 2))
            track[4:6] = bytes((channel, 0))
        if gap:
            if channel == 0:
                track[6:8] = bytes((0, 0))
            if channel == 1:
                track[6:8] = bytes((0xff, 4))
        data[offset:offset+physical] = track[:physical]
        pointer = 0x4000 + first + 48 + channel*256
        if not (blank and channel == 2):
            struct.pack_into('<H', data, 0x46+2*channel, pointer)
        tokens = []
        for _ in range(256):
            category = rng.randrange(10)
            if category < 4:
                value = rng.randrange(64)
            elif category == 4:
                value = 0x40 + rng.randrange(64)
            elif category == 5:
                value = 0x80 + rng.randrange(64)
            elif category == 6:
                value = 0xc0 + rng.randrange(16)
            elif category == 7:
                value = 0xd0 + rng.randrange(16)
            elif category == 8:
                value = 0xe0 + rng.randrange(30)
            else:
                value = 0xfe
            tokens.append(value)
        data[6+first+bias+48+channel*256:6+first+bias+48+(channel+1)*256] = bytes(tokens)
    data[0x1ce] = rows
    data[0x1cf] = tempo
    return bytes(data)


def envelope_fixture(seed, *, action=0, slot=0, volume=0xaf, attenuation=0, fade=2,
                     switch=False, stop=False, mode=0, amount=0, delay_bank=0x10,
                     transpose=(0, 0, 0, 0), audctl=0x64):
    data = bytearray(fixture(1 if stop else 64, 2 if stop else 6, seed))
    address = struct.unpack_from('<H', data, 6)[0]
    offset = address-0x4000+6
    for step in range(16):
        data[offset+2*step] = volume
        data[offset+2*step+1] = (slot<<5)|0x18|action
    data[offset+32] = (mode<<4)|amount
    data[offset+33] = delay_bank
    data[offset+34] = fade
    data[offset+35] = audctl
    data[offset+36:offset+40] = bytes(transpose)
    for i in range(8):
        data[offset+40+i] = (i*23+action)&255
    for channel in range(4):
        position = struct.unpack_from('<H', data, 0x46+channel*2)[0]-0x4000+6
        if switch:
            tokens = bytes((0x40, channel+5, 0x41, 0xfe, 0xfe, 0xfe,
                            0x41, channel+9, 0x42, 0xfe, 0x40, 0xfe, 0x40, channel+12))
        else:
            tokens = bytes((0x40, 0xcf-attenuation, channel+5))
        data[position:position+256] = tokens+bytes((0xfe,))*(256-len(tokens))
        if stop:
            data[0x1d0+channel*8+2:0x1d0+channel*8+4] = bytes((0xfe, 0))
    if switch:
        second = bytearray(48)
        for i in range(16):
            second[i*2] = 0xa1+i%15
        second[34] = 9
        second[35] = 0x40
        struct.pack_into('<H', data, 8, 0x4000+len(data)-6)
        data.extend(second)
        struct.pack_into('<H', data, 4, 0x4000+len(data)-7)
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    parser.add_argument('player', type=Path)
    parser.add_argument('labels', type=Path)
    parser.add_argument('--cases', type=int, default=32, help='random cases in addition to fixed controls')
    parser.add_argument('--calls', type=int, default=1024)
    args = parser.parse_args()
    if not 0 <= args.cases <= 1000 or not 1 <= args.calls <= 100000:
        parser.error('cases must be 0..1000 and calls 1..100000')
    probe, player, labels = (p.resolve() for p in (args.probe, args.player, args.labels))
    cases = [(f'fixed-{i}', fixture(rows, tempo, 0x4d5054+i), 0)
             for i, (rows, tempo) in enumerate(((1, 2), (2, 6), (64, 3), (255, 2),
                                               (0, 6), (2, 0), (2, 1), (3, 129), (3, 130), (2, 255)))]
    cases.extend((('padded', fixture(64, 6, 11, padded=True), 0),
                  ('cross-channel-jump', fixture(3, 2, 12, crossed=True), 0),
                  ('padded-gap', fixture(64, 6, 13, padded=True, gap=True), 3),
                  ('absent-pattern', fixture(64, 6, 14, blank=True), 0)))
    shared = bytearray(fixture(64, 6, 15))
    address = struct.unpack_from('<H', shared, 0x46)[0]
    struct.pack_into('<H', shared, 0x48, address+1)
    offset = address-0x4000+6
    shared[offset:offset+256] = bytes((0x40, 5)) + bytes((0xfe,))*254
    cases.append(('shared-pattern-tail', bytes(shared), 0))
    for i, (row_count, tempo) in enumerate(((1, 2), (2, 6), (0, 6), (255, 2), (2, 0), (2, 1))):
        finite = bytearray(fixture(row_count, tempo, 0x46494e+i))
        for channel in range(4):
            finite[0x1d0+channel*8:0x1d0+(channel+1)*8] = bytes((channel, channel+2))*4
            offset = struct.unpack_from('<H', finite, 0x46+channel*2)[0] - 0x4000 + 6
            finite[offset:offset+256] = bytes((0x40, channel+5)) + bytes((0xfe,))*254
        cases.append((f'finite-{i}', bytes(finite), 0))
    # Native byte order indices wrap at 128 entries. A finite policy must
    # remember sequential fallthrough rather than mistaking wrap for a jump.
    original = bytearray(fixture(1, 2, 0x57524150))
    growth = 4*(256-8)
    finite = original[:0x1d0] + bytearray(1024) + original[0x1d0+32:]
    for i in range(96):
        address = struct.unpack_from('<H', finite, 6+i*2)[0]
        if address:
            struct.pack_into('<H', finite, 6+i*2, address+growth)
    struct.pack_into('<H', finite, 4, 0x4000+len(finite)-7)
    for channel in range(4):
        address = 0x4000+0x1ca+channel*256
        finite[0x1c6+channel] = address & 255
        finite[0x1ca+channel] = address >> 8
        finite[0x1d0+channel*256:0x1d0+(channel+1)*256] = bytes((channel, 0))*128
    cases.append(('finite-index-wrap', bytes(finite), 127))
    rng = random.Random(0x4d505432)
    for i in range(args.cases):
        cases.append((f'random-{i}', fixture(rng.randrange(1, 256), rng.randrange(256),
                                           rng.randrange(2**32), padded=bool(i&1)), 0))
    for action in range(1, 8):
        for slot in range(8):
            cases.append((f'envelope-action-{action}-{slot}', envelope_fixture(0x454e56+slot,
                          action=action, slot=slot), 0))
    for fade in (0, 1, 2, 255):
        cases.append((f'envelope-fade-{fade}', envelope_fixture(0x46414445, fade=fade), 0))
    cases.append(('envelope-selection-without-note', envelope_fixture(0x53454c, switch=True), 0))
    cases.append(('envelope-stop', envelope_fixture(0x53544f50, stop=True), 0))
    for volume in tuple(range(15, 256, 16))+(0, 0x10, 0x20, 0x80, 0xa0):
        for attenuation in range(16):
            cases.append((f'envelope-volume-{volume}-{attenuation}',
                          envelope_fixture(0x564f4c, volume=volume, attenuation=attenuation), 0))
    for mode in range(8):
        for amount in (0, 1, 7, 15):
            for bank in range(4):
                cases.append((f'frequency-{mode}-{amount}-{bank}', envelope_fixture(
                    0x46524551, mode=mode, amount=amount, delay_bank=(bank<<4)|3,
                    transpose=(0, 63, 128, 255), audctl=0x76), 0))
    for delay in (0, 1, 15):
        for audctl in (0, 2, 4, 6, 0x10, 0x16, 0xff):
            cases.append((f'frequency-coupling-{delay}-{audctl}', envelope_fixture(
                0x434f5550, mode=6, amount=7, delay_bank=delay,
                transpose=(255, 0, 64, 128), audctl=audctl), 0))
    cases.append(('frequency-selection-without-note', envelope_fixture(
        0x53454c, switch=True, mode=7, amount=15, transpose=(255, 128, 63, 0)), 0))
    # Cover both paired-bass indexed page crossings in the local reference.
    for i in range(4):
        cases.append((f'bass-page-crossing-{i}', envelope_fixture(
            0x50414745+i, audctl=0x10, transpose=(0, 246, 0, 0)), 0))
    calls = rows = orders = lookups = envelopes = engine_calls = writes = 0
    timings = []
    pcm_frames = pcm_cases = control_calls = control_cycles = 0
    with tempfile.TemporaryDirectory(prefix='sauti-mpt-control-') as name:
        directory = Path(name)
        for i, (label, data, start) in enumerate(cases):
            path = directory / (label + '.mpt')
            path.write_bytes(data)
            finite = label.startswith('finite-')
            count = max(args.calls, 4096) if finite else args.calls
            if label.startswith('envelope-volume-'):
                count = min(count, 24)
            command = [probe, player, labels, ('mpt', 'mpd', 'md1', 'md2')[i%4], path, count, start]
            if finite:
                command.append('--track-end')
            result = subprocess.run([str(x) for x in command], capture_output=True, text=True)
            if result.returncode:
                raise SystemExit(f'{label}: {result.stdout}{result.stderr}')
            if finite and 'boundary=1' not in result.stdout:
                raise SystemExit(f'{label}: finite control did not reach its boundary: {result.stdout}')
            match = re.search(r'calls=(\d+) rows=(\d+) orders=(\d+)', result.stdout)
            if not match:
                raise SystemExit(f'{label}: missing comparison summary')
            a, b, c = map(int, match.groups())
            calls += a; rows += b; orders += c
            match = re.search(r'lookups=(\d+)', result.stdout)
            if not match:
                raise SystemExit(f'{label}: missing tuning comparison summary')
            lookups += int(match.group(1))
            match = re.search(r'envelope_frames=(\d+)', result.stdout)
            if not match:
                raise SystemExit(f'{label}: missing envelope comparison summary')
            envelopes += int(match.group(1))
            match = re.search(r'engine_calls=(\d+) ordered_writes=(\d+)', result.stdout)
            if not match:
                raise SystemExit(f'{label}: missing ordered-write comparison summary')
            a, b = map(int, match.groups())
            engine_calls += a; writes += b
            prefix = re.search(r'native MPT/MPD control prefix: (\d+) calls / (\d+) cycles',result.stdout)
            if a and (not prefix or int(prefix.group(1)) != a):
                raise SystemExit(f'{label}: missing/incomplete native control timing check')
            if a and 'PASS: native MPT/MPD instrument clock:' not in result.stdout:
                raise SystemExit(f'missing native instrument timing check:\n{result.stdout}')
            if a and 'PASS: native MPT/MPD PLAY PCM:' not in result.stdout:
                raise SystemExit(f'missing native PLAY PCM/RANDOM check:\n{result.stdout}')
            if a and 'MPT_ENGINE_PCM_REFRESH' in os.environ and 'PASS: native MPT/MPD refresh clock:' not in result.stdout:
                raise SystemExit(f'missing native refresh timing check:\n{result.stdout}')
            if prefix:
                control_calls += int(prefix.group(1)); control_cycles += int(prefix.group(2))
            pcm_match = re.search(r'original MPT/MPD engine PCM: (\d+) frames', result.stdout)
            if a and not pcm_match:
                raise SystemExit(f'{label}: missing PCM comparison')
            if pcm_match and 'PASS: native MPT/MPD INIT sound:' not in result.stdout:
                raise SystemExit(f'{label}: missing native INIT sound comparison')
            if pcm_match:
                pcm_frames += int(pcm_match.group(1)); pcm_cases += 1
            match = re.search(r'Reference PLAY timing: first=(\d+)\.\.(\d+) cycles, write span=(\d+)\.\.(\d+) cycles', result.stdout)
            if match:
                timings.append(tuple(map(int, match.groups())))
            elif a:
                raise SystemExit(f'{label}: missing reference PLAY timing')
    print(f'PASS: original MPT control/envelope/frequency oracle: cases={len(cases)} calls={calls} rows={rows} orders={orders} tuning_lookups={lookups} envelope_frames={envelopes} engine_calls={engine_calls} ordered_writes={writes}, sampler disabled')
    print(f'PASS: original MPT/MPD engine PCM: cases={pcm_cases} frames={pcm_frames}; predicted PLAY timestamps, own RANDOM, exact core/integrator state')
    print(f'PASS: original MPT/MPD control prefix: calls={control_calls} cycles={control_cycles}; R5/STOP arrival times')
    if timings:
        print(f'Reference PLAY timing across {len(timings)} cases: first={min(t[0] for t in timings)}..{max(t[1] for t in timings)} cycles, write span={min(t[2] for t in timings)}..{max(t[3] for t in timings)} cycles (host call excludes JSR)')


if __name__ == '__main__':
    main()
