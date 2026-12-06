#!/usr/bin/env python3
"""Joint SRCPC across class boundaries: period-owner masks and brute ML oracle."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_srcpc import encode, PUNCTURE, pack, messages


def encode_sequence(parts, rates, terms, phase, initial_rate, initial_state):
    # First form complete mother-code symbols, including each class's own tail.
    symbols = [];owners = [];state = initial_state
    for message, rate, term in zip(parts, rates, terms):
        if not message:
            continue
        full, state, _ = encode(message, 24, 0, state, term)
        symbols.extend(full[i:i+4] for i in range(0, len(full), 4))
        owners.extend([rate]*(len(full)//4))
    # A period's first column fixes its owner. No mask changes within a period.
    result = [];effective = initial_rate
    for t, symbol in enumerate(symbols):
        column = (phase+t) % 8
        if column == 0:
            effective = owners[t]
        result.extend(bit for lane, bit in enumerate(symbol) if PUNCTURE[effective][lane] & (128 >> column))
    return ''.join(result), state, (phase+len(symbols)) % 8, effective


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_srcpc_sequence_cases')
    a = p.parse_args();rng = random.Random(14496320021205);count = 0
    assert len(encode_sequence(['1', '0'], [24, 8], [0, 0], 7, 0, 0)[0]) == 3
    assert len(encode_sequence(['1'], [24], [1], 7, 0, 0)[0]) == 17
    assert len(encode_sequence(['1010101', '', '0'], [0, 24, 8], [0, 1, 0], 0, 0, 0)[0]) == 8
    with tempfile.TemporaryDirectory(prefix='sauti-ep-srcpc-seq-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(parts, rates, terms, phase=0, initial_rate=0, initial=0, offset=0, received=None, oracle=False):
                nonlocal count
                clean, final, final_phase, final_rate = encode_sequence(parts, rates, terms, phase, initial_rate, initial)
                if received is None:
                    received = clean
                assert len(received) == len(clean)
                expected = ''.join(parts);wanted = 1;distance = 0
                if oracle:
                    candidates = []
                    for possible in messages(len(expected)):
                        split = [];at = 0
                        for part in parts:
                            split.append(possible[at:at+len(part)]);at += len(part)
                        coded, state, _, _ = encode_sequence(split, rates, terms, phase, initial_rate, initial)
                        candidates.append((sum(x != y for x, y in zip(coded, received)), possible, state))
                    best = min(v[0] for v in candidates);winners = [v for v in candidates if v[0] == best]
                    wanted = int(len(winners) == 1);distance, expected, final = winners[0]
                steps = sum(len(part)+4*term for part, term in zip(parts, terms) if part)
                work = (len(expected)+7)//8+2*steps
                source = '10100101'[:offset]+received+'11001';bits = len(source)
                values = (len(parts), len(expected), len(clean), work, phase, initial_rate, initial, bits,
                          offset, wanted, distance, final, final_phase, final_rate, len(clean) <= 256)
                f.write(struct.pack('>15I', *values))
                for part, rate, term in zip(parts, rates, terms):
                    f.write(struct.pack('>3I', len(part), rate, term))
                f.write(pack(source));f.write(pack(expected));count += 1
            for a_rate, b_rate in itertools.product(range(25), repeat=2):
                for phase, ta, tb in itertools.product(range(8), range(2), range(2)):
                    case(['101', '0110101'], [a_rate, b_rate], [ta, tb], phase,
                         initial_rate=(a_rate+7)%25, initial=(a_rate+b_rate+phase)%16, offset=phase)
            for ar, br in itertools.product((0, 3, 8, 16, 24), repeat=2):
                for phase, ta, tb, initial in itertools.product(range(8), range(2), range(2), (0, 15)):
                    parts = ['101', '01'];rates = [ar, br];terms = [ta, tb]
                    wire = encode_sequence(parts, rates, terms, phase, 8, initial)[0]
                    variants = ['0'*len(wire)]
                    for flips in (1, 2):
                        damaged = list(wire)
                        for pos in rng.sample(range(len(wire)), flips):
                            damaged[pos] = '1' if damaged[pos] == '0' else '0'
                        variants.append(''.join(damaged))
                    for received in variants:
                        case(parts, rates, terms, phase, initial_rate=8, initial=initial, offset=phase,
                             received=received, oracle=True)
            # Later strong parity can resolve an earlier unprotected, wrong
            # greedy decision. Verify the joint winner against all 512 messages.
            parts = ['10100101', '1'];rates = [0, 24];terms = [0, 1]
            wire = encode_sequence(parts, rates, terms, 0, 0, 0)[0]
            found = False
            for pos in range(8):
                damaged = wire[:pos]+('1' if wire[pos] == '0' else '0')+wire[pos+1:]
                candidates = []
                for possible in messages(9):
                    coded = encode_sequence([possible[:8], possible[8:]], rates, terms, 0, 0, 0)[0]
                    candidates.append((sum(x != y for x, y in zip(coded, damaged)), possible))
                winners = [v for v in candidates if v[0] == min(w[0] for w in candidates)]
                if len(winners) == 1 and winners[0][1] == ''.join(parts):
                    assert damaged[:8] != parts[0]  # greedy rate 8/8 would output these wrong bits
                    case(parts, rates, terms, received=damaged, oracle=True);found = True;break
            assert found
            for phase in range(8):
                case([], [], [], phase, 17, 9)
                case(['', '', ''], [0, 24, 8], [1, 0, 1], phase, 17, 9)
                case(['1010101', '', '0', ''], [0, 24, 8, 24], [0, 1, 0, 1], phase, 0, 9)
            for n in (1, 2, 8, 63, 64, 65, 127, 128, 440, 441):
                parts = [''.join(rng.choice('01') for _ in range(j%6)) for j in range(n)]
                rates = [(j*7)%25 for j in range(n)];terms = [j%2 for j in range(n)]
                case(parts, rates, terms, phase=7, initial_rate=3, initial=15, offset=7)
            for rate, phase, term in itertools.product(range(25), range(8), range(2)):
                parts = ['101', '00101', '1100101']
                joined = ''.join(parts)
                assert encode_sequence(parts, [rate]*3, [0, 0, term], phase, rate, 7)[0] == encode(joined, rate, phase, 7, term)[0]
                case(parts, [rate]*3, [0, 0, term], phase, rate, 7, offset=phase)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP joint SRCPC oracle: {count} vectors, all rate pairs and phases, tails, empty classes, nearest words and a greedy-decoder counterexample')


if __name__ == '__main__':
    main()
