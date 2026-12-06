#!/usr/bin/env python3
"""Independent systematic BCH/Golay oracle, ISO 14496-3 + Cor.1:2002.

Python arbitrary-precision long division and syndrome-leader maps versus C's
bounded-weight search. Every correctable error pattern at every shortening;
all clean messages; random received words including undecodable syndromes.
"""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT

CODES = (
    (3, 4, (3, 1, 0), 1, 3),
    (5, 7, (8, 7, 6, 4, 0), 2, 5),
    (8, 12, (11, 9, 7, 6, 5, 1, 0), 3, 7),
    (13, 16, (15, 11, 10, 9, 8, 7, 5, 3, 2, 1, 0), 3, 7),
)


def mod(value, polynomial):
    while value.bit_length() >= polynomial.bit_length():
        value ^= polynomial << (value.bit_length() - polynomial.bit_length())
    return value


def encode(value, polynomial):
    value <<= polynomial.bit_length() - 1
    return value | mod(value, polynomial)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_header_cases')
    a = p.parse_args(); rng = random.Random(1449632002)
    count = patterns = 0
    with tempfile.TemporaryDirectory(prefix='sauti-ep-header-') as name:
        path = Path(name) / 'vectors.bin'
        with path.open('wb') as f:
            def case(bits, n, word, result, information=0, weight=0):
                nonlocal count
                f.write(struct.pack('>6I', bits, n, word, result, information, weight));count += 1
            # Literal systematic layouts, independent of the C bit extraction.
            # ab | aabb: 00|0000, 01|0011, 10|1100, 11|1111.
            for bits, codewords in ((1, (0b000, 0b111)),
                                    (2, (0b000000, 0b010011, 0b101100, 0b111111))):
                n = 3 * bits
                assert min((a ^ b).bit_count() for a, b in itertools.combinations(codewords, 2)) == 3
                for original, clean in enumerate(codewords):
                    for flipped in range(1 << n):
                        word = clean ^ flipped
                        distances = [(word ^ candidate).bit_count() for candidate in codewords]
                        best = min(distances)
                        assert distances.count(best) == 1
                        recovered = distances.index(best)
                        case(bits, n, word, 1, recovered, best)
                        # One error in each independent triplet is recoverable,
                        # even though its whole-field Hamming weight can be two.
                        if bits == 1:
                            correctable = flipped.bit_count() <= 1
                        else:
                            correctable = ((flipped & 0b101100).bit_count() <= 1 and
                                           (flipped & 0b010011).bit_count() <= 1)
                        if correctable:
                            assert recovered == original
            for low, high, exponents, radius, distance in CODES:
                polynomial = sum(1 << x for x in exponents); parity = max(exponents)
                # Independently establish minimum distance of the entire full code.
                assert min(encode(v, polynomial).bit_count() for v in range(1, 1 << high)) == distance
                assert encode(1, polynomial) == polynomial
                for bits in range(low, high + 1):
                    n = bits + parity; leaders = {0: 0}
                    for weight in range(1, radius + 1):
                        for positions in itertools.combinations(range(n), weight):
                            error = sum(1 << position for position in positions)
                            syndrome = mod(error, polynomial)
                            assert syndrome not in leaders, 'ambiguous correction radius'
                            leaders[syndrome] = error
                    patterns += len(leaders)
                    for message in range(1 << bits):
                        case(bits, n, encode(message, polynomial), 1, message, 0)
                    # Linearity makes these patterns valid for every message.
                    for message in (0, (1 << bits) - 1, rng.getrandbits(bits)):
                        clean = encode(message, polynomial)
                        for error in leaders.values():
                            case(bits, n, clean ^ error, 1, message, error.bit_count())
                    # All received words of the smallest codes, random words otherwise.
                    words = range(1 << n) if n <= 7 else (rng.getrandbits(n) for _ in range(3000))
                    for word in words:
                        error = leaders.get(mod(word, polynomial))
                        if error is None:
                            case(bits, n, word, 0)
                        else:
                            case(bits, n, word, 1, (word ^ error) >> parity, error.bit_count())
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=120)
        assert result.returncode == 0, result.stdout.decode(errors='replace') + result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP header oracle: {patterns} error patterns, all 14 shortenings plus exhaustive repetition words, full-code minimum distances 3/5/7/7 verified')


if __name__ == '__main__':
    main()
