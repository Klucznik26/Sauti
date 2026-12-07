#!/usr/bin/env python3
"""Multipart EP RS classes: all data followed by each part's parity.

Uses the independent carryless polynomial encoder from test_bsac_ep_rs.
Tests layout, shortening, per-part correction, and late-failure atomicity.
"""
import argparse
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_rs import encode


def class_encode(data, k):
    if not k or not data:
        return bytes(data), []
    maximum = 255-2*k
    chunks = [data[i:i+maximum] for i in range(0, len(data), maximum)]
    parity = [encode(chunk, k)[len(chunk):] for chunk in chunks]
    return bytes(data) + b''.join(parity), [len(chunk) for chunk in chunks]


def transmitted_bits(encoded, data_bits, keep_padding=False):
    """Independent wire construction: omit virtual bits before all parity."""
    bits = ''.join(f'{value:08b}' for value in encoded)
    if keep_padding:
        return bits
    data_bytes = (data_bits+7)//8
    return bits[:data_bits] + bits[8*data_bytes:]


def symbol_error(rng, position, data_bits):
    """A nonzero change only in bits actually carried by the wire."""
    padding = -data_bits % 8
    if padding and position == (data_bits+7)//8-1:
        return rng.randrange(1, 1 << (8-padding)) << padding
    return rng.randrange(1, 256)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_rs_class_cases')
    a = p.parse_args();rng = random.Random(14496320021202);count = 0
    assert class_encode(b'\x01\x02', 127)[0] == b'\x01\x02' + b'\x01'*254 + b'\x02'*254
    with tempfile.TemporaryDirectory(prefix='sauti-ep-rs-class-') as name:
        path = Path(name) / 'vectors.bin'
        with path.open('wb') as f:
            def case(data, k, errors=0, bad_part=None):
                nonlocal count
                clean, chunks = class_encode(data, k);received = bytearray(clean);changes = 0
                data_offset = 0
                for part, length in enumerate(chunks):
                    # Enumerate actual wire positions belonging to this word,
                    # rather than treating the entire class as adjacent words.
                    positions = list(range(data_offset, data_offset+length))
                    parity_start = len(data)+2*k*part
                    positions += list(range(parity_start, parity_start+2*k))
                    if part == bad_part:
                        # k=1: these two parity substitutions give S1=0,S2=6,
                        # impossible for a single nonzero byte error anywhere.
                        assert k == 1
                        received[parity_start] ^= 2;received[parity_start+1] ^= 1
                    else:
                        for position in rng.sample(positions, errors):
                            received[position] ^= rng.randrange(1, 256);changes += 1
                    data_offset += length
                valid = bad_part is None
                f.write(struct.pack('>7I', len(data), k, len(clean), len(chunks), valid,
                                    changes if valid else 0, len(clean) <= 1024))
                f.write(received);f.write(clean if valid else received);count += 1
            for k in range(128):
                maximum = 255-2*k
                lengths = {0, 1, maximum, maximum+1, max(0, maximum-1),
                           2*maximum-1, 2*maximum, 2*maximum+1, 3*maximum+1}
                for length in sorted(lengths):
                    data = rng.randbytes(length)
                    case(data, k)
                    if k and length:
                        for errors in sorted({1, k}):
                            case(data, k, errors=errors)
            # Bad first/middle/last words, with correctable damage in all others.
            # The last case must leave earlier corrected words uncommitted.
            for length in (3*253, 2*253+1):
                for bad_part in range(3):
                    case(rng.randbytes(length), 1, errors=1, bad_part=bad_part)
            for k, length in ((0, 65535), (1, 65535), (8, 65535), (64, 8192), (127, 64)):
                case(rng.randbytes(length), k, errors=k)
            # Empty classes carry no parity, even with nonzero capability.
            for k in (0, 1, 64, 127):
                case(b'', k)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace') + result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP RS class oracle: {count} vectors, all capabilities 0..127, exact multiples, shortened last parts and late failures')


if __name__ == '__main__':
    main()
