#!/usr/bin/env python3
"""Independent RS-column matrix encoder and mixed bit/RS schedules."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_srcpc import pack, messages
from test_bsac_ep_interleave import interleave
from test_bsac_ep_rs_class import class_encode
from test_bsac_ep_crc import remainder


def interleave_rs(x, y):
    assert len(x)%8 == 0
    if not x:
        return y
    width = len(x)//8;total = len(x)+len(y)
    rows = [[None]*min(width, total-start) for start in range(0, total, width)]
    for byte in range(width):
        for bit in range(8):
            rows[bit][byte] = x[8*byte+bit]
    columns = [(r, c) for c in range(width) for r, row in enumerate(rows) if c < len(row)]
    rest = iter(y)
    for r, c in columns:
        if rows[r][c] is None:
            rows[r][c] = next(rest)
    assert next(rest, None) is None
    return ''.join(rows[r][c] for r, c in columns)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_interleave_rs_cases')
    a = p.parse_args();rng = random.Random(14496320021209);count = 0
    def bits(data):
        return ''.join(f'{v:08b}' for v in data)
    assert interleave_rs('1010000101010101', '110') == '1010000111010101010'
    with tempfile.TemporaryDirectory(prefix='sauti-ep-interleave-rs-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(parts, widths, flags, offset=0, pipeline=None):
                nonlocal count
                assert len(parts) == len(widths)+1 == len(flags)+1
                wire = parts[-1]
                for part, width, flag in reversed(list(zip(parts, widths, flags))):
                    wire = interleave_rs(part, wire) if flag else interleave(part, wire, width)
                source = '10100101'[:offset]+wire+'11001';expected = ''.join(parts)
                params = pipeline[:5] if pipeline else (0xffffffff, 0, 0, 0, 0)
                f.write(struct.pack('>10I', len(wire), len(widths), len(source), offset, len(wire) <= 1024, *params))
                for part, width, flag in zip(parts, widths, flags):
                    f.write(struct.pack('>3I', len(part), width, flag))
                f.write(pack(source));f.write(pack(expected))
                if pipeline:
                    f.write(pipeline[5])
                count += 1
            for message in messages(8):
                for y_len in range(6):
                    for tail in messages(y_len):
                        case([message, tail], [1], [1], offset=(int(message, 2)+y_len)%8)
            for size, tail in itertools.product((0, 1, 2, 3, 7, 8, 9, 28, 255), (0, 1, 7, 8, 9, 27, 28, 29, 63)):
                case([bits(rng.randbytes(size)), ''.join(rng.choice('01') for _ in range(tail))], [max(1, size)], [1], (size+tail)%8)
            for n in (0, 1, 2, 3, 8, 63, 65, 66, 441, 443):
                for offset in range(8):
                    flags = [j%2 for j in range(n)]
                    sizes = [rng.randrange(6) for _ in range(n)]
                    parts = [bits(rng.randbytes(size)) if flag else ''.join(rng.choice('01') for _ in range(size))
                             for size, flag in zip(sizes, flags)]
                    parts.append('10101')
                    widths = [max(1, len(part)//8) if flag else rng.choice((1, 7, 28, 31))
                              for part, flag in zip(parts, flags)]
                    case(parts, widths, flags, offset)
                    case(['']*(n+1), [1 if flag else width for width, flag in zip(widths, flags)], flags, offset)
            for _ in range(100):
                n = rng.randrange(2, 10);flags = [rng.randrange(2) for _ in range(n)]
                parts = [bits(rng.randbytes(rng.randrange(16))) if flag else ''.join(rng.choice('01') for _ in range(rng.randrange(64))) for flag in flags]
                widths = [max(1, len(part)//8) if flag else rng.randrange(1, 96) for part, flag in zip(parts, flags)]
                case(parts+['10101'], widths, flags, rng.randrange(8))
            for k, crc in itertools.product(range(128), (0, 8, 16, 24, 32)):
                data = rng.randbytes(5)
                check = remainder(int.from_bytes(data, 'big'), crc)^((1<<crc)-1) if crc else 0
                clean = data+(check.to_bytes(crc//8, 'big') if crc else b'')
                encoded, chunks = class_encode(clean, k);received = bytearray(encoded);start = 0;changed = 0
                for part, length in enumerate(chunks):
                    positions = list(range(start, start+length))+list(range(len(clean)+2*k*part, len(clean)+2*k*(part+1)))
                    for pos in rng.sample(positions, k):
                        received[pos] ^= rng.randrange(1, 256);changed += 1
                    start += length
                case([bits(received), '1010011'], [len(encoded)], [1], (k+crc)%8,
                     (k, len(clean), changed, crc, 1, clean))
            for length in (249, 253, 254, 506):
                data = rng.randbytes(length);crc = remainder(int.from_bytes(data, 'big'), 16)^0xffff
                clean = data+crc.to_bytes(2, 'big');wire, _ = class_encode(clean, 1)
                case([bits(wire), '10101'], [len(wire)], [1], 7, (1, len(clean), 0, 16, 1, clean))
            for k in (0, 1, 8, 127):
                data = b'CRC';crc = (remainder(int.from_bytes(data, 'big'), 8)^0xff)^1
                clean = data+bytes([crc]);wire, _ = class_encode(clean, k)
                case([bits(wire), '110'], [len(wire)], [1], 3, (k, len(clean), 0, 8, 0, clean))
            case([bits(rng.randbytes(10000)), '10101'*1000], [10000], [1], 7)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP octet matrix oracle: {count} vectors, mixed stages, RS correction and CRC')


if __name__ == '__main__':
    main()
