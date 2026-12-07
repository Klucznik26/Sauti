#!/usr/bin/env python3
"""Encode RS with virtual zero padding, then omit that padding on the wire."""
import argparse
import random
import struct
import subprocess
import tempfile
from pathlib import Path
from test_bsac_vm import ROOT
from test_bsac_ep_rs_class import class_encode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_rs_bits_cases')
    args = parser.parse_args()
    rng = random.Random(14496320011207)
    with tempfile.TemporaryDirectory(prefix='sauti-ep-rs-bits-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as output:
            def case(bits, k, offset, damaged=False, bad_padding=False):
                raw = ''.join(str(rng.randrange(2)) for _ in range(bits))
                padding = -bits % 8
                padded = raw + ('1' if bad_padding else '0') * padding
                data = bytes(int(padded[j:j+8], 2) for j in range(0, len(padded), 8))
                encoded, chunks = class_encode(data, k)
                received = bytearray(encoded)
                changed = 0
                for part, length in enumerate(chunks):
                    parity = len(data)+2*k*part
                    if damaged == "parity":
                        # Damage up to k parity bytes per shortened word.
                        # No generated error is hidden in the omitted zeros.
                        for pos in rng.sample(range(parity, parity+2*k), k):
                            received[pos] ^= rng.randrange(1, 256)
                            changed += 1
                if damaged == "data" and data:
                    # A separate data-symbol case, with no parity errors.
                    received = bytearray(encoded)
                    received[0] ^= 0x80
                    changed = 1
                wire = ''.join(f'{v:08b}' for v in received[:len(data)])[:bits]
                wire += ''.join(f'{v:08b}' for v in received[len(data):])
                framed = '10100101'[:offset] + wire + '11001'
                count = len(framed)
                framed += '0' * (-count % 8)
                packed = bytes(int(framed[j:j+8], 2) for j in range(0, len(framed), 8))
                expected = bytes(int((raw+'0'*padding)[j:j+8], 2) for j in range(0, len(padded), 8))
                output.write(struct.pack('>8I', bits, k, offset, count, len(wire), 2*len(encoded),
                                         0 if bad_padding else 1, changed))
                output.write(packed)
                output.write(expected)
            for k in range(128):
                for remainder in range(8):
                    case(8+remainder, k, remainder)
                    if k:
                        case(8+remainder, k, 7-remainder, damaged="data")
                case(0, k, k % 8)
            for k in (1, 2, 8, 64, 127):
                maximum = 255-2*k
                for size in (maximum, maximum+1, 2*maximum+1):
                    for remainder in range(1, 8):
                        for offset in range(8):
                            case(8*size-remainder, k, offset)
                            case(8*size-remainder, k, offset, damaged="parity")
            for k in (1, 2, 64, 127):
                for remainder in range(1, 8):
                    case(8+remainder, k, remainder, bad_padding=True)
        subprocess.run([str(args.native.resolve()), str(path)], check=True)


if __name__ == '__main__':
    main()
