#!/usr/bin/env python3
"""Independent synthetic SRCPC-only EP frames; no protected PCM conformance claim."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_config import encode as config_encode
from test_bsac_ep_frame_header import expanded, protected, protected_header, RATES, CRCS, DYNAMIC_CRCS
from test_bsac_ep_crc import remainder
from test_bsac_ep_srcpc import pack, messages
from test_bsac_ep_srcpc_sequence import encode_sequence


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_srcpc_frame_cases')
    a = p.parse_args();rng = random.Random(14496320021206);count = 0
    def cl(body='1011010', rate=8, **fields):
        return dict(dict(body=body, fec=0, rate=rate, length=len(body)), **fields)
    with tempfile.TemporaryDirectory(prefix='sauti-ep-srcpc-frame-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(sets, choice=0, offset=0, stuffing=1, flips=(), wire_override=None,
                     expected_status=None, oracle=False, **options):
                nonlocal count
                config, cbits, _ = config_encode(sets, offset=7-offset, stuffing=stuffing, **options)
                variants = expanded(sets);source, selected = variants[choice]
                first = sum(len(classes) for classes, _ in sets[:source])
                order = [c.get('order', j) for j, c in enumerate(sets[source][0])]
                if sets[source][1]:
                    selected = sorted(selected, key=lambda item: order.index(item[0]-first))
                attrs = '';parts = [];rates = [];terms = [];widths = [];bad_crc = False
                for index, c in selected:
                    if c.get('le', 0) and c.get('lb', 0):
                        attrs += f'{len(c["body"]):0{c["lb"]}b}'
                    if c.get('re', 0):
                        attrs += f'{c.get("vrate", 0):03b}'
                    if c.get('ce', 0):
                        attrs += f'{c.get("vcrc", 0):03b}'
                    rates.append(RATES[c.get('vrate', 0)] if c.get('re', 0) else c['rate'])
                    terms.append(c.get('term', 0))
                    width = DYNAMIC_CRCS[c.get('vcrc', 0)] if c.get('ce', 0) else CRCS[c.get('crc', 0)]
                    widths.append(width);part = c['body']
                    if part and width:
                        crc = remainder(int(part, 2), width) ^ ((1 << width)-1)
                        if c.get('bad_crc', False):
                            crc ^= 1;bad_crc = True
                        part += f'{crc:0{width}b}'
                    parts.append(part)
                wire, final, phase, rate = encode_sequence(parts, rates, terms, 0, 0, 0)
                clean = wire
                if wire_override is not None:
                    wire = wire_override
                received = list(wire)
                for bit in flips:
                    received[bit] = '1' if received[bit] == '0' else '0'
                wire = ''.join(received)
                distance = len(flips);wanted = 0 if bad_crc else 1
                if oracle:
                    assert not any(widths)
                    candidates = []
                    for possible in messages(sum(map(len, parts))):
                        split = [];at = 0
                        for part in parts:
                            split.append(possible[at:at+len(part)]);at += len(part)
                        coded, state, _, _ = encode_sequence(split, rates, terms, 0, 0, 0)
                        candidates.append((sum(x != y for x, y in zip(coded, wire)), possible, state))
                    distance = min(v[0] for v in candidates)
                    winners = [v for v in candidates if v[0] == distance]
                    wanted = int(len(winners) == 1)
                    if wanted:
                        _, possible, final = winners[0];at = 0;replacement = []
                        for index, c in selected:
                            replacement.append((index, dict(c, body=possible[at:at+len(c['body'])])))
                            at += len(c['body'])
                        selected = replacement
                pred = protected(choice, (len(variants)-1).bit_length())
                width = len(attrs)+(3 if stuffing else 0)
                encoded_length = len(protected_header(0, width, options.get('header', 0), options.get('hr', 0), options.get('hc', 0)))
                pad = (-(len(pred)+encoded_length+len(wire))) % 8 if stuffing else 0
                if stuffing:
                    attrs += f'{pad:03b}'
                attrib = protected_header(int(attrs, 2) if attrs else 0, width, options.get('header', 0),
                                          options.get('hr', 0), options.get('hc', 0))
                frame = pred+attrib+wire+'1'*pad
                assert len(frame) % 8 == 0
                status = -2 if options.get('it', 0) or options.get('frames', 1) != 1 or any(c['fec'] for _, c in selected) else 1
                if expected_status is not None:
                    status = expected_status
                if status != 1:
                    wanted = status
                output_bits = ''.join(c['body'] for _, c in sorted(selected)) if status == 1 else ''
                output = pack(output_bits)
                steps = sum(len(part)+4*term for part, term in zip(parts, terms) if part)
                decoded = (sum(map(len, parts))+7)//8
                scratch = len(output)+2*decoded+2*steps if status == 1 else 0
                end = offset+len(frame);input_bits = '10100101'[:offset]+frame+'11001';data = pack(input_bits)
                values = (len(config), cbits, 7-offset, len(data), len(input_bits), offset, len(frame),
                          status & 0xffffffff, wanted & 0xffffffff, len(output), len(output_bits), distance, 0,
                          scratch, end, len(frame) <= 8192,
                          sum(bool(part) and bool(width) for part, width in zip(parts, widths)),
                          len(clean), final, rate, phase)
                f.write(struct.pack('>21I', *values));f.write(config);f.write(data);f.write(output);count += 1
            for rate, crc, term in itertools.product(range(25), range(19), range(2)):
                case([([cl(rate=rate, crc=crc, term=term)], 0)], offset=(rate+crc+term)%8)
                case([([cl(rate=rate, crc=crc, term=term, le=1, lb=0)], 0)], offset=(rate+crc)%8)
            for crc in range(19):
                for unknown in (False, True):
                    case([([cl(rate=24, crc=crc, term=1, **(dict(le=1, lb=0) if unknown else {}))], 0)], flips=(0,))
                    case([([cl('', rate=24, crc=crc, term=1, **(dict(le=1, lb=0) if unknown else {}))], 0)])
                if crc:
                    for position in (0, 1):
                        case([([cl(crc=crc, bad_crc=position==0), cl(crc=crc, bad_crc=position==1)], 0)])
            for ar, br, ta, tb in itertools.product((0, 3, 8, 16, 24), (0, 3, 8, 16, 24), range(2), range(2)):
                case([([cl('101', ar, term=ta, crc=5), cl('01101', br, term=tb, crc=17, le=1, lb=0)], 0)])
                case([([cl('101', ar, term=ta), cl('01', br, term=tb)], 0)], flips=(0,), oracle=True)
            for length in (0, 1, 7, 8, 9, 15, 16, 17, 31, 255, 1024, 65535):
                body = ''.join(rng.choice('01') for _ in range(length))
                for unknown in (False, True):
                    case([([cl(body, rate=16, term=1, crc=18, **(dict(le=1, lb=0) if unknown else {}))], 0)], offset=7)
            for selector in range(8):
                case([([cl(re=1, vrate=selector, ce=1, vcrc=selector, le=1, lb=15)], 0)])
            for choice in range(4):
                case([([cl('1', opt=1, order=2), cl('001', opt=1, order=1, crc=5),
                         cl('0110101', order=0, crc=18)], 1)], choice, offset=choice)
            for offset in range(8):
                case([([cl('10011', order=1, crc=5, le=1, lb=0),
                         cl('010', order=0, crc=18, term=1)], 1)], offset=offset)
                case([([cl('10100101', rate=0), cl('1', rate=24, term=1)], 0)], offset=offset, flips=(0,), oracle=True)
            case([([cl('10101010', rate=0)], 0)], stuffing=0)
            case([([], 0)], stuffing=0)
            case([([cl('', term=1)], 0)])
            for reordered in (0, 1):
                case([([cl('10101'[:j%6], rate=j%25, term=j%2, crc=j%19, order=62-j)
                        for j in range(63)], reordered)])
            for hr, hc in itertools.product((0, 3, 8, 16, 24), (0, 5, 16, 18)):
                case([([cl(le=1, lb=15, re=1, vrate=7, crc=18, term=1)], 0)], header=1, hr=hr, hc=hc)
            for c, wire in ((cl('', rate=0, crc=8, le=1, lb=0), '0'*8),
                            (cl('', rate=0, term=1, le=1, lb=0), '0'*4),
                            (cl('1', rate=0), ''), (cl('1', rate=0), '00')):
                case([([c], 0)], wire_override=wire, expected_status=0)
            case([([cl('10101010', fec=1)], 0)])
            case([([cl()], 0)], it=1)
            case([([cl()], 0)], frames=2)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP SRCPC frame oracle: {count} vectors, all rates and CRC widths, until_end, reordered/optional classes and joint noisy decoding')


if __name__ == '__main__':
    main()
