#!/usr/bin/env python3
"""Independent SRCPC equations, literal puncturing/tails, nearest-word oracle.

Python uses unsimplified recursive-register equations; C uses simplified
outputs and a Viterbi trellis. Short noisy blocks are compared with ALL
possible information sequences, rejecting equal-distance minima.
"""
import argparse
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT

ROWS = [
    'FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF',
    '00 80 88 A8 AA EA EE FE FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF FF',
    '00 00 00 00 00 00 00 00 00 80 88 A8 AA EA EE FE FF FF FF FF FF FF FF FF FF',
    '00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 80 88 A8 AA EA EE FE FF',
]
PUNCTURE = tuple(zip(*(tuple(int(v, 16) for v in row.split()) for row in ROWS)))
TAILS = ('0000', '1101', '1010', '0111', '0100', '1001', '1110', '0011',
         '1000', '0101', '0010', '1111', '1100', '0001', '0110', '1011')


def encode(message, rate, phase, initial, terminated):
    memory = [(initial >> i) & 1 for i in range(4)];wire = [];column = phase
    def emit(u):
        nonlocal memory, column
        m1, m2, m3, m4 = memory
        feedback = m4 ^ m2 ^ m1;recursive = u ^ feedback
        outputs = (u, m4 ^ m3 ^ recursive, m4 ^ m3 ^ m2 ^ recursive, m4 ^ m3 ^ m1 ^ recursive)
        wire.extend(str(bit) for lane, bit in enumerate(outputs) if PUNCTURE[rate][lane] & (128 >> column))
        memory = [recursive, m1, m2, m3];column = (column+1) % 8
    for bit in message:
        emit(int(bit))
    if terminated:
        state = sum(bit << i for i, bit in enumerate(memory))
        for bit in TAILS[state]:
            emit(int(bit))
        assert memory == [0, 0, 0, 0]
    return ''.join(wire), sum(bit << i for i, bit in enumerate(memory)), column


def pack(bits):
    padded = bits+'0'*(-len(bits) % 8)
    return bytes(int(padded[i:i+8], 2) for i in range(0, len(padded), 8))


def messages(length):
    return [f'{v:0{length}b}' if length else '' for v in range(1 << length)]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_srcpc_cases')
    a = p.parse_args();rng = random.Random(14496320021204);count = 0
    assert len(PUNCTURE) == 25 and all(sum(v.bit_count() for v in row) == 8+r for r, row in enumerate(PUNCTURE))
    assert encode('10', 24, 0, 0, False)[0] == '11110110'
    assert encode('1', 24, 0, 0, True)[0] == '11111001101001111111'
    assert encode('1', 0, 0, 0, True)[0] == '11101'
    with tempfile.TemporaryDirectory(prefix='sauti-ep-srcpc-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(message, rate, phase, initial, terminated, offset=0, received=None, oracle=False, distance=0):
                nonlocal count
                clean, final, final_phase = encode(message, rate, phase, initial, terminated)
                if received is None:
                    received = clean
                assert len(received) == len(clean)
                wanted = 1;expected = message
                if oracle:
                    candidates = []
                    for possible in messages(len(message)):
                        wire, state, _ = encode(possible, rate, phase, initial, terminated)
                        candidates.append((sum(a != b for a, b in zip(wire, received)), possible, state))
                    best = min(v[0] for v in candidates);winners = [v for v in candidates if v[0] == best]
                    wanted = int(len(winners) == 1);distance, expected, final = winners[0]
                source = '10100101'[:offset]+received+'11001';bit_count = len(source)
                steps = len(message)+4*terminated;work = (len(message)+7)//8+2*steps
                values = (len(message), offset, bit_count, rate, phase, initial, terminated, wanted,
                          distance, final, final_phase, work, len(clean), len(clean) <= 256)
                f.write(struct.pack('>14I', *values));f.write(pack(source));f.write(pack(expected));count += 1
            for rate in range(25):
                for terminated in (0, 1):
                    for length in range(7):
                        for message in messages(length):
                            case(message, rate, (rate+length) % 8, (int(message or '0', 2)+rate) % 16,
                                 terminated, offset=(rate+length) % 8)
            # Full state/phase coverage, including every tail-table entry.
            for rate in range(25):
                for phase in range(8):
                    for initial in range(16):
                        for terminated in (0, 1):
                            for length in (0, 1, 5, 8, 9, 16, 17):
                                message = ''.join(rng.choice('01') for _ in range(length))
                                case(message, rate, phase, initial, terminated, offset=initial % 8)
                            message = '1011'
                            clean, _, _ = encode(message, rate, phase, initial, terminated)
                            # Exhaustive nearest-word reference for noisy blocks.
                            for errors in (1, 2):
                                damaged = list(clean)
                                for position in rng.sample(range(len(clean)), errors):
                                    damaged[position] = '1' if damaged[position] == '0' else '0'
                                case(message, rate, phase, initial, terminated, offset=phase,
                                     received=''.join(damaged), oracle=True)
            # Exhaust received space for selected short profiles.
            for rate, length, terminated in ((0, 3, 1), (8, 2, 1), (24, 3, 0)):
                message = '0'*length;n = len(encode(message, rate, 3, 7, terminated)[0])
                assert n <= 12
                for received in messages(n):
                    case(message, rate, 3, 7, terminated, offset=7, received=received, oracle=True)
            for rate in range(25):
                for terminated in (0, 1):
                    for length in (127, 128, 129, 255, 256, 257, 1023, 4096):
                        message = ''.join(rng.choice('01') for _ in range(length))
                        case(message, rate, 7, 15, terminated, offset=7)
            # With all four outputs present, first diverging input flips all
            # four transmitted bits: one-bit errors have a unique original path.
            message = ''.join(rng.choice('01') for _ in range(65536))
            clean, _, _ = encode(message, 24, 3, 7, 1)
            case(message, 24, 3, 7, 1, offset=7)
            damaged = list(clean);position = len(clean)//2
            damaged[position] = '1' if damaged[position] == '0' else '0'
            case(message, 24, 3, 7, 1, offset=7, received=''.join(damaged), distance=1)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP SRCPC oracle: {count} vectors, all 25 rates, 16 states, eight phases, terminated/open ends and exhaustive nearest words')


if __name__ == '__main__':
    main()
