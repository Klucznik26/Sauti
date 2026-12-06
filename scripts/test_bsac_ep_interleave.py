#!/usr/bin/env python3
"""EP bit recursive interleaving: independent ragged-matrix encoder."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_srcpc import pack, messages


def interleave(x, y, width):
    # Construct actual ragged rows, place X horizontally, then fill the empty
    # cells with Y vertically. No native inverse-index formula is used.
    total = len(x)+len(y)
    rows = [[None]*min(width, total-start) for start in range(0, total, width)]
    cells = [(r, c) for r, row in enumerate(rows) for c in range(len(row))]
    for bit, (r, c) in zip(x, cells):
        rows[r][c] = bit
    columns = [(r, c) for c in range(min(width, total)) for r, row in enumerate(rows) if c < len(row)]
    rest = iter(y)
    for r, c in columns:
        if rows[r][c] is None:
            rows[r][c] = next(rest)
    assert next(rest, None) is None
    return ''.join(rows[r][c] for r, c in columns)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_interleave_cases')
    a = p.parse_args();rng = random.Random(14496320021208);count = 0
    assert interleave('101', '0011', 3) == '1000111'
    with tempfile.TemporaryDirectory(prefix='sauti-ep-interleave-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(parts, widths, offset=0):
                nonlocal count
                assert len(parts) == len(widths)+1
                wire = parts[-1]
                for part, width in reversed(list(zip(parts, widths))):
                    wire = interleave(part, wire, width)
                source = '10100101'[:offset]+wire+'11001';expected = ''.join(parts)
                f.write(struct.pack('>5I', len(wire), len(widths), len(source), offset, len(wire) <= 256))
                for part, width in zip(parts, widths):
                    f.write(struct.pack('>2I', len(part), width))
                f.write(pack(source));f.write(pack(expected));count += 1
            for total in range(9):
                for message in messages(total):
                    for x in range(total+1):
                        for width in range(1, total+3):
                            case([message[:x], message[x:]], [width], offset=(total+x+width)%8)
            for x, y, width in itertools.product((0, 1, 7, 8, 9, 27, 28, 29, 63), repeat=3):
                if not width:
                    continue
                case([''.join(rng.choice('01') for _ in range(x)), ''.join(rng.choice('01') for _ in range(y))],
                     [width], offset=(x+y+width)%8)
            for width in (1, 2, 7, 28, 255, 0xffffffff):
                for x, y in ((0, 0), (0, 63), (63, 0), (31, 32), (63, 65)):
                    case(['10'*(x//2)+'1'*(x%2), '01'*(y//2)+'0'*(y%2)], [width], offset=7)
            for n in (0, 1, 2, 3, 8, 63, 65, 66, 441, 443):
                for offset in range(8):
                    lengths = [rng.randrange(16) for _ in range(n+1)]
                    parts = [''.join(rng.choice('01') for _ in range(length)) for length in lengths]
                    widths = [rng.choice((1, 2, 7, 28, 31, 63, 255)) for _ in range(n)]
                    case(parts, widths, offset)
                    case(['']*(n+1), widths, offset)
            for _ in range(150):
                n = rng.randrange(2, 12);lengths = [rng.randrange(64) for _ in range(n+1)]
                case([''.join(rng.choice('01') for _ in range(length)) for length in lengths],
                     [rng.randrange(1, 96) for _ in range(n)], rng.randrange(8))
            case(['10101'*10000, '01001'*10000], [28], 3)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP recursive matrix oracle: {count} vectors, exhaustive short messages, ragged widths, offsets and up to 443 bit stages')


if __name__ == '__main__':
    main()
