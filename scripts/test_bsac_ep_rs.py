#!/usr/bin/env python3
"""EP RS word oracle: carryless GF(256), ascending polynomial long division.

ISO 14496-3 Cor.1:2002 1.8.4.7: roots alpha^1..alpha^(2k), 0x11d,
lowest-order octet first in both information and parity. No copied tables or
external decoder implementation. Does not test class splitting/PCM decoding.
"""
import argparse
from functools import lru_cache
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT


@lru_cache(maxsize=65536)
def multiply(a, b):
    product = 0
    while b:
        if b & 1:
            product ^= a
        a <<= 1;b >>= 1
    while product.bit_length() > 8:
        product ^= 0x11d << (product.bit_length() - 9)
    return product


def alpha(power):
    value = 1
    for _ in range(power):
        value = multiply(value, 2)
    return value


@lru_cache(maxsize=128)
def generator(k):
    coefficients = [1]
    for power in range(1, 2*k+1):
        root = alpha(power);result = [0] * (len(coefficients)+1)
        for i, value in enumerate(coefficients):
            result[i] ^= multiply(value, root);result[i+1] ^= value
        coefficients = result
    return tuple(coefficients)


def encode(data, k):
    if not k:
        return bytes(data)
    parity = 2*k;polynomial = generator(k)
    dividend = [0] * parity + list(data)
    for i in range(len(dividend)-1, parity-1, -1):
        factor = dividend[i]
        if factor:
            for j, value in enumerate(polynomial):
                dividend[i-parity+j] ^= multiply(factor, value)
    assert not any(dividend[parity:])
    return bytes(data) + bytes(dividend[:parity])


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_rs_cases')
    a = p.parse_args();rng = random.Random(14496320021201);count = 0
    assert generator(1) == (8, 6, 1)
    assert encode(b'\x01', 1) == b'\x01\x08\x06'
    assert generator(127) == (1,) * 255
    # Field-cycle check independently establishes alpha=2 has order 255.
    assert len({alpha(i) for i in range(255)}) == 255 and alpha(255) == 1
    with tempfile.TemporaryDirectory(prefix='sauti-ep-rs-') as name:
        path = Path(name) / 'vectors.bin'
        with path.open('wb') as f:
            def case(received, k, expected=None, corrected=0):
                nonlocal count
                valid = expected is not None
                f.write(struct.pack('>4I', len(received), k, valid, corrected))
                f.write(received);f.write(expected if valid else received);count += 1
            def damage(clean, k, positions):
                received = bytearray(clean)
                for position in positions:
                    received[position] ^= rng.randrange(1, 256)
                case(received, k, clean, len(positions))
            for n in (0, 1, 17, 254, 255):
                word = rng.randbytes(n);case(word, 0, word)
            for k in range(1, 128):
                maximum = 255-2*k
                for length in sorted({1, maximum, max(1, maximum//2), max(1, maximum-1)}):
                    for data in (bytes(length), b'\xff'*length, rng.randbytes(length),
                                 bytes(1 if i % 2 else 128 for i in range(length))):
                        clean = encode(data, k);case(clean, k, clean)
                        for errors in sorted({1, k, max(1, k//2)}):
                            damage(clean, k, rng.sample(range(len(clean)), errors))
                        # Explicit data/parity boundaries, including first/last bytes.
                        damage(clean, k, [0]);damage(clean, k, [length-1])
                        damage(clean, k, [length]);damage(clean, k, [len(clean)-1])
                if maximum > 1:
                    # Syndrome of a SINGLE error in an omitted coefficient.
                    # A full-length decoder could "fix" that zero; this shortened
                    # word must be rejected, with no writes to caller data.
                    parity = encode(b'\x00\x01', k)[2:]
                    case(b'\x00'+parity, k)
                if k in (1, 2, 8, 32, 64, 126):
                    short = encode(b'\x91', k)
                    padded = encode(b'\x91' + bytes(maximum-1), k)
                    assert short[1:] == padded[maximum:]
            # Exhaust every nonzero byte substitution at each position of a
            # short and a full k=1 word, not just bit flips or random magnitudes.
            for data in (b'\x37', bytes(range(253))):
                clean = encode(data, 1)
                for position in range(len(clean)):
                    for value in range(1, 256):
                        damaged = bytearray(clean);damaged[position] ^= value
                        case(damaged, 1, clean, 1)
            # k=1, m=1: independent bounded-distance decoding by comparing
            # with ALL 256 possible messages (including beyond-radius inputs).
            codebook = [encode(bytes([message]), 1) for message in range(256)]
            for _ in range(2048):
                received = rng.randbytes(3)
                nearest = [(sum(a != b for a, b in zip(received, candidate)), candidate)
                           for candidate in codebook]
                distance, candidate = min(nearest)
                if distance <= 1:
                    assert sum(d <= 1 for d, _ in nearest) == 1
                    case(received, 1, candidate, distance)
                else:
                    case(received, 1)
            # At k=127 the code is a repetition of one byte. Test every
            # message, the full correction radius, and an intentional valid
            # miscorrection beyond that radius: 128 vs 127 copies.
            for value in range(256):
                clean = bytes([value])*255;assert encode(bytes([value]), 127) == clean
                damaged = bytes([value ^ 1])*127 + bytes([value])*128
                case(damaged, 127, clean, 127)
            case(b'\x01'*128 + b'\x00'*127, 127, b'\x01'*255, 127)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace') + result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP RS oracle: {count} vectors, all capabilities 1..127, full/short words, all byte substitutions at k=1')


if __name__ == '__main__':
    main()
