"""Authored valid v1 instrument matrices; fixed seeds and no external music."""
import random
import struct

SEEDS = {'single': 2026122111, 'multi': 2026122112, 'wrap': 2026122113}
COUNTS = {'single': 1024, 'multi': 512, 'wrap': 256}


def header(stereo, instruments, tracks, speed):
    lo = 16+2*instruments
    hi = lo+tracks
    m = bytearray(hi+tracks)
    m[:4] = b'RMT8' if stereo else b'RMT4'
    m[4:8] = bytes((64, speed, 1, 1))
    for offset, address in ((8, 0x4010), (10, 0x4000+lo), (12, 0x4000+hi)):
        m[offset:offset+2] = struct.pack('<H', address)
    return m, lo, hi


def instrument(rng):
    size, steps = 1+rng.randrange(8), 1+rng.randrange(8)
    ins = bytearray(12)
    ins[:4] = bytes((12+size-1, 12+rng.randrange(size),
                    12+size+3*(steps-1), 12+size+3*rng.randrange(steps)))
    ins[4] = rng.randrange(256)
    ins[5] = rng.randrange(256)
    ins[6] = rng.choice((0, 0, 0, 1, 2, 4, 0x10, 0x20, 0x40, 0x80))
    ins[7] = rng.randrange(16) << 4
    ins[8] = rng.choice((0, 1, 2, 4, 7, 16, 255))
    ins[9] = rng.randrange(4)
    ins[10] = rng.randrange(256)
    ins.extend(rng.randrange(256) for _ in range(size))
    for _ in range(steps):
        ins.extend((rng.randrange(256), rng.randrange(256), rng.randrange(256)))
    return ins, size, steps


def finish(m, line):
    seq = 0x4000+len(m)
    m[14:16] = struct.pack('<H', seq)
    m.extend(line)
    m.extend((0xfe, 0, seq & 255, seq >> 8))
    return b'\xff\xff'+struct.pack('<HH', 0x4000, 0x4000+len(m)-1)+m


def fixtures(kind):
    rng = random.Random(SEEDS[kind])
    for index in range(COUNTS[kind]):
        stereo = bool(index & 1)
        channels = 8 if stereo else 4
        if kind == 'multi':
            count = 1+rng.randrange(channels)
            m, lo, hi = header(stereo, count, channels, rng.choice((1, 2, 4)))
            for number in range(count):
                address = 0x4000+len(m)
                m[16+2*number:18+2*number] = struct.pack('<H', address)
                ins, _, _ = instrument(rng)
                m.extend(ins)
            for ch in range(channels):
                address = 0x4000+len(m)
                m[lo+ch], m[hi+ch] = address & 255, address >> 8
                volume, number = 1+rng.randrange(15), rng.randrange(count)
                m.extend(((volume & 3) << 6 | rng.randrange(61), number << 2 | volume >> 2, 0x3e, 63))
            data = finish(m, range(channels))
            metadata = {'instruments': count, 'active_channels': channels}
        else:
            if kind == 'single':
                # Preserve the reviewed random draw order of the first audit.
                size, steps = 1+rng.randrange(8), 1+rng.randrange(8)
                m, lo, hi = header(stereo, 1, 1, rng.choice((1, 2, 4)))
                ins = bytearray(12)
                ins[:4] = bytes((12+size-1, 12+rng.randrange(size),
                                12+size+3*(steps-1), 12+size+3*rng.randrange(steps)))
                ins[4] = rng.randrange(256); ins[5] = rng.randrange(256)
                ins[6] = rng.choice((0, 0, 0, 1, 2, 4, 0x10, 0x20, 0x40, 0x80))
                ins[7] = rng.randrange(16) << 4
                ins[8] = rng.choice((0, 1, 2, 4, 7, 16, 255))
                ins[9] = rng.randrange(4); ins[10] = rng.randrange(256)
                ins.extend(rng.randrange(256) for _ in range(size))
                for _ in range(steps):
                    ins.extend((rng.randrange(256), rng.randrange(256), rng.randrange(256)))
                metadata = {'table_entries': size, 'envelope_steps': steps}
            else:
                end = 252+(index//2) % 4
                m, lo, hi = header(stereo, 1, 1, 4)
                ins = bytearray(rng.randrange(256) for _ in range(256))
                ins[:4] = bytes((end-1, 12+rng.randrange(end-12), end, end))
                ins[4] = rng.choice((0, 0x40, 0x80, 0xc0)); ins[5] = rng.randrange(256)
                ins[6] = ins[7] = 0; ins[8] = rng.choice((0, 1, 16))
                ins[9] = rng.randrange(4); ins[10] = rng.randrange(256); ins[11] = 0
                metadata = {'table_entries': end-12, 'envelope_end': end}
            m[16:18] = struct.pack('<H', 0x4014)
            m.extend(ins)
            address = 0x4000+len(m)
            m[lo], m[hi] = address & 255, address >> 8
            m.extend((0xc0 | rng.randrange(61), rng.randrange(4), 0x3e, 63) if kind == 'single'
                     else (0xc0 | rng.randrange(12, 48), 3, 0x3e, 63))
            line = bytearray([255]*channels)
            line[rng.randrange(4)] = 0
            if stereo:
                line[4+rng.randrange(4)] = 0
            data = finish(m, line)
        yield index, data, dict(metadata, stereo=stereo, channels=channels)


def control_fixtures():
    """Exercise each control byte in isolation on every voice of each chip."""
    params = (0, 1, 0x11, 0x3c, 0x3d, 0x7f, 0x80, 0x81,
              0xf0, 0xfc, 0xfd, 0xfe, 0xff, 0x20, 0x10, 0x02)
    for index in range(2048):
        stereo = bool(index & 1)
        channels = 8 if stereo else 4
        mode = (index >> 1) & 3
        control = index >> 3
        m, lo, hi = header(stereo, 1, 1, 1)
        m[16:18] = struct.pack('<H', 0x4000+len(m))
        # Two alternating signed offsets, one envelope step per parameter.
        m.extend((13, 12, 14+3*(len(params)-1), 14, mode << 6, 0, 0, 0,
                  0, 0, 0, 0, 1, 0xff))
        for value in params:
            m.extend((0xef, control, value))
        address = 0x4000+len(m)
        m[lo], m[hi] = address & 255, address >> 8
        m.extend((0xc0 | 24, 3, 0x3e, 63))
        yield index, finish(m, [0]*channels), dict(stereo=stereo, channels=channels,
                                                  control=control, table_mode=mode)
