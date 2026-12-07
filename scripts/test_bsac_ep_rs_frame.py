#!/usr/bin/env python3
"""Synthetic complete noninterleaved RS EP frames; not protected PCM tests."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_config import encode as config_encode
from test_bsac_ep_frame_header import expanded, protected, protected_header, RS_RATES, CRCS, DYNAMIC_CRCS
from test_bsac_ep_rs_class import class_encode, transmitted_bits, symbol_error
from test_bsac_ep_crc import remainder


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_rs_frame_cases')
    a = p.parse_args();rng = random.Random(14496320021203);count = 0
    def cl(body=b'abc', fec=1, rate=1, **fields):
        return dict(body=body, fec=fec, rate=rate, length=len(body)*8, **fields)
    with tempfile.TemporaryDirectory(prefix='sauti-ep-rs-frame-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(sets, choice=0, offset=0, stuffing=1, damage=0, bad_group=None,
                     trim=0, extra=b'', header_errors=False, expected_status=None,
                     rs_miscorrection=False, header_bad_crc=False, bad_padding=False, **options):
                nonlocal count
                config, cbits, _ = config_encode(sets, offset=7-offset, stuffing=stuffing, **options)
                variants = expanded(sets);source, selected = variants[choice]
                first = sum(len(classes) for classes, _ in sets[:source])
                order = [c.get('order', j) for j, c in enumerate(sets[source][0])]
                bad_order = sorted(order) != list(range(len(order))) if sets[source][1] else False
                if sets[source][1] and not bad_order:
                    selected = sorted(selected, key=lambda item: order.index(item[0]-first))
                attrs = '';groups = [];pending = [];current_rate = 0;pending_size = 0;crc_errors = []
                crc_count = 0;bad_crc = False
                def crc_width(c):
                    return DYNAMIC_CRCS[c.get('vcrc', 0)] if c.get('ce', 0) else CRCS[c.get('crc', 0)]
                for index, c in selected:
                    if c.get('le', 0) and c.get('lb', 0):
                        attrs += f'{len(c["body"])*8:0{c["lb"]}b}'
                    if c.get('re', 0):
                        attrs += f'{c.get("vrate", 0):03b}'
                    if c.get('ce', 0):
                        attrs += f'{c.get("vcrc", 0):03b}'
                    current_rate = RS_RATES[c.get('vrate', 0)] if c.get('re', 0) else c['rate']
                    width_crc = crc_width(c);encoded = ''.join(f'{v:08b}' for v in c['body'])
                    if c['body'] and width_crc:
                        crc = remainder(int.from_bytes(c['body'], 'big'), width_crc) ^ ((1 << width_crc)-1)
                        if c.get('bad_crc', False):
                            crc ^= 1;bad_crc = True
                        if c.get('crc_error', False):
                            crc_errors.append((pending_size+len(encoded))//8)
                        encoded += f'{crc:0{width_crc}b}';crc_count += 1
                    pending.append(encoded);pending_size += len(encoded)
                    if c['fec'] != 2:
                        groups.append((''.join(pending), current_rate, crc_errors, bool(c.get('le', 0) and not c.get('lb', 0))))
                        pending = [];pending_size = 0;crc_errors = []
                assert not pending
                pred = protected(choice, (len(variants)-1).bit_length())
                width = len(attrs)+(3 if stuffing else 0)
                encoded_length = len(protected_header(0, width, options.get('header', 0), options.get('hr', 0), options.get('hc', 0)))
                def wire_size(bits, rate, unknown):
                    if not rate:
                        return len(bits)
                    octets = (len(bits)+7)//8
                    parts = (octets+254-2*rate)//(255-2*rate)
                    return (8*octets if unknown else len(bits))+16*rate*parts
                wire_length = sum(wire_size(bits, rate, unknown) for bits, rate, _, unknown in groups)
                pad = (-(len(pred)+encoded_length+wire_length)) % 8
                if stuffing:
                    attrs += f'{pad:03b}'
                attrib = protected_header(int(attrs, 2) if attrs else 0, width, options.get('header', 0),
                                          options.get('hr', 0), options.get('hc', 0), header_bad_crc)
                header = pred+attrib;header_changed = 0
                if header_errors:
                    if pred:
                        pred = f'{int(pred, 2)^1:0{len(pred)}b}';header_changed += 1
                    if attrib:
                        attrib = f'{int(attrib, 2)^1:0{len(attrib)}b}';header_changed += 1
                    header = pred+attrib
                wire = '';largest = 0;corrected = 0
                for group, (bits, rate, forced_crc, unknown) in enumerate(groups):
                    padded = bits+('1' if bad_padding else '0')*(-len(bits)%8)
                    if bad_padding: assert rate and len(bits)%8 and not unknown
                    body = bytes(int(padded[i:i+8], 2) for i in range(0, len(padded), 8))
                    clean, chunks = class_encode(body, rate);part = bytearray(clean);data_pos = 0
                    for j, length in enumerate(chunks):
                        parity_pos = len(body)+2*rate*j
                        if group == bad_group and j == len(chunks)-1:
                            assert rate == 1
                            part[parity_pos] ^= 2;part[parity_pos+1] ^= 1
                        else:
                            positions = list(range(data_pos, data_pos+length))+list(range(parity_pos, parity_pos+2*rate))
                            errors = rate if damage == 'limit' else min(damage, rate)
                            for position in rng.sample(positions, errors):
                                part[position] ^= symbol_error(rng, position, len(bits));corrected += 1
                        data_pos += length
                    for position in forced_crc:
                        assert not damage and rate > 0
                        part[position] ^= (1 << (-len(bits)%8) if position == len(body)-1 else 1);corrected += 1
                    if rs_miscorrection:
                        assert group == 0 and rate == 127 and len(body) == 2
                        part[0] ^= 1
                        for i in range(127):
                            part[len(body)+i] ^= 1
                    largest = max(largest, len(clean));wire += transmitted_bits(part, len(bits), unknown) if rate else bits
                if trim:
                    wire = wire[:-8*trim]
                wire += ''.join(f'{v:08b}' for v in extra)
                frame = header + wire + '1'*pad
                # For unsupported header sizes, still supply a byte-length frame.
                frame += '0'*(-len(frame) % 8)
                status = 1
                if options.get('it', 0) or options.get('frames', 1) != 1 or any(
                        c['fec'] == 0 for _, c in selected) or any(k and len(bits)%8 and unknown for bits, k, _, unknown in groups):
                    status = -2
                if header_bad_crc:
                    status = 0
                if bad_order:
                    status = -1
                if expected_status is not None:
                    status = expected_status
                full_status = 0 if status == 1 and (bad_group is not None or bad_crc or rs_miscorrection or bad_padding) else status
                output = b''.join(c['body'] for _, c in sorted(selected)) if status == 1 else b''
                scratch = len(output)+2*largest if status == 1 else 0
                end = offset+len(frame);input_bits = '10100101'[:offset]+frame+'11001'
                bit_count = len(input_bits);input_bits += '0'*(-bit_count % 8)
                data = bytes(int(input_bits[i:i+8], 2) for i in range(0, len(input_bits), 8))
                values = (len(config), cbits, 7-offset, len(data), bit_count, offset, len(frame),
                          status & 0xffffffff, full_status & 0xffffffff, len(output),
                          len(groups), corrected, header_changed, scratch, end, len(frame) <= 8192, crc_count)
                f.write(struct.pack('>17I', *values));f.write(config);f.write(data);f.write(output);count += 1
            for rate in range(128):
                for offset in (0, 7):
                    case([([cl(b'x', rate=rate)], 0)], offset=offset, damage='limit', header_errors=True)
            for rate in range(128):
                case([([cl(b'u', rate=rate, le=1, lb=0)], 0)], offset=rate%8, damage='limit')
            for length in (0, 1, 252, 253, 254, 505, 506, 507, 760):
                for offset in range(8):
                    case([([cl(rng.randbytes(length))], 0)], offset=offset, damage=1)
                    case([([cl(rng.randbytes(length), le=1, lb=0)], 0)], offset=offset, damage=1)
            # Static header without any signaling or stuffing.
            case([([cl(b'hello')], 0)], stuffing=0, damage=1)
            case([([], 0)], stuffing=0)
            case([([cl(b'', rate=127)], 0)])
            # One joined group followed by independent groups, reordered into
            # a different canonical class order for output.
            joined = [cl(b'AA', fec=1, rate=2, order=1), cl(b'BB', fec=2, rate=2, order=0),
                      cl(b'CC', rate=8, order=3), cl(b'DD', rate=1, order=2)]
            for offset in range(8):
                case([(joined, 1)], offset=offset, damage='limit', header_errors=True)
                for choice in (0, 1, 2):
                    case([([cl(b'0', opt=1), cl(b'1')], 0), (joined, 1)], choice,
                         offset=offset, damage=1, header_errors=True)
            case([([cl(b'prefix', fec=2), cl(b'rest', le=1, lb=0)], 0)], damage=1)
            for rate, prefix, tail in ((1, 200, 100), (1, 253, 0), (64, 60, 100)):
                for unknown in (False, True):
                    last = cl(rng.randbytes(tail), rate=rate, **(dict(le=1, lb=0) if unknown else {}))
                    case([([cl(rng.randbytes(prefix), fec=2, rate=rate), last], 0)],
                         offset=3, damage='limit', header_errors=True)
            # A byte-aligned basic header can also omit stuffing signaling.
            case([([cl(b'a', le=1, lb=5)], 0), ([cl(b'bb', le=1, lb=5)], 0)],
                 choice=1, stuffing=0, damage=1, header_errors=True)
            for first_type in (1, 2):
                case([([cl(b'LAST', le=1, lb=0, order=1),
                         cl(b'FIRST', fec=first_type, order=0)], 1)], offset=7, damage=1)
            for selector in range(8):
                case([([cl(b'abc', re=1, vrate=selector)], 0)], damage=1, header_errors=True)
            for bad_group in (0, 1):
                case([([cl(b'first'), cl(b'last')], 0)], damage=1, bad_group=bad_group)
            # Holes in the inverse layout are invalid, not rounded data sizes.
            for remaining in (1, 2):
                case([([cl(b'', le=1, lb=0)], 0)], extra=b'X'*remaining, expected_status=0)
            case([([cl(b'x', rate=127, le=1, lb=0)], 0)], trim=1, expected_status=0)
            case([([cl(b'abc', fec=2), cl(b'', le=1, lb=0)], 0)], trim=1, expected_status=0)
            case([([cl(b'a')], 0)], extra=b'junk', expected_status=0)
            case([([cl(b'a')], 0)], trim=1, expected_status=0)
            case([([cl(b'a', crc=8)], 0)])
            case([([cl(b'a', fec=0, rate=0)], 0)])
            case([([cl(b'a')], 0)], it=1)
            case([([cl(b'a')], 0)], frames=2)
            case([([cl(b'a', le=1, lb=15)], 0)])
            case([([cl(b'a', fec=2, rate=1), cl(b'b', rate=2)], 0)], expected_status=0)
            case([([cl(b'a', le=1, lb=0), cl(b'b')], 0)], expected_status=0)
            case([([cl(b'a', order=0), cl(b'b', order=0)], 1)])
            case([([cl(b'a', order=2), cl(b'b', order=0)], 1)])
            for selector in (8, 16, 17, 18):
                for rate in (0, 1, 8, 127):
                    for offset in range(8):
                        case([([cl(b'crc', rate=rate, crc=selector)], 0)], offset=offset,
                             damage=1, header_errors=True)
                        case([([cl(b'crc', rate=rate, crc=selector, le=1, lb=0)], 0)],
                             offset=offset, damage=1)
                case([([cl(b'repair CRC', crc=selector, crc_error=True)], 0)])
                case([([cl(b'invalid CRC', crc=selector, bad_crc=True)], 0)])
                case([([cl(b'invalid CRC', rate=0, crc=selector, bad_crc=True)], 0)])
                # Both CRC and information cross the first RS data-part boundary.
                for length in (249, 253, 254):
                    case([([cl(rng.randbytes(length), crc=selector)], 0)], offset=5, damage=1)
            for selector in range(19):
                case([([cl(b'', crc=selector)], 0)])
                case([([cl(b'', crc=selector, le=1, lb=0)], 0)])
                if CRCS[selector] % 8:
                    case([([cl(b'x', crc=selector)], 0)])
                    case([([cl(b'x', crc=selector, le=1, lb=0)], 0)])
            for selector in range(8):
                case([([cl(b'dynamic CRC', ce=1, vcrc=selector)], 0)], damage=1, header_errors=True)
                case([([cl(b'', ce=1, vcrc=selector)], 0)])
                case([([cl(b'', ce=1, vcrc=selector, le=1, lb=0)], 0)])
            for choice in (0, 1):
                case([([cl(b'optional', crc=8, opt=1), cl(b'mandatory', crc=16)], 0)], choice,
                     damage=1, header_errors=True)
            case([([cl(b'prefix', fec=2, crc=18), cl(b'', crc=8, le=1, lb=0)], 0)], damage=1)
            case([([cl(b'prefix', fec=2, crc=8), cl(b'last', crc=16, le=1, lb=0)], 0)], damage=1)
            crc_group = [cl(b'output first', crc=8, order=1, le=1, lb=0),
                         cl(b'process first', fec=2, crc=18, order=0)]
            case([(crc_group, 1)], damage=1, offset=7)
            for bad_first in (True, False):
                for joined in (False, True):
                    case([([cl(b'first', fec=2 if joined else 1, crc=8, bad_crc=bad_first),
                             cl(b'last', crc=16, bad_crc=not bad_first)], 0)], damage=1)
            # Empty until-end has no CRC; a CRC-only remaining segment is invalid.
            case([([cl(b'', rate=0, crc=8, le=1, lb=0)], 0)], extra=b'X', expected_status=0)
            case([([cl(b'x', rate=127, crc=8)], 0)], rs_miscorrection=True)
            for rate in range(25):
                for crc in (0, 5, 16, 18):
                    case([([cl(b'long', le=1, lb=15, crc=8)], 0)], header=1, hr=rate, hc=crc,
                         offset=(rate+crc) % 8, damage=1)
            for crc in (1, 5, 8, 16, 17, 18):
                case([([cl(b'long', le=1, lb=15, crc=16)], 0)], header=1, hr=24, hc=crc,
                     header_errors=True, damage=1)
                case([([cl(b'long', le=1, lb=15)], 0)], header=1, hr=24, hc=crc, header_bad_crc=True)
            case([([cl(b'long', le=1, lb=15)], 0)], header_bad_crc=True)
            for _ in range(50):
                rate = rng.choice((0, 1, 2, 8, 64, 127));n = rng.randrange(1, 5)
                permutation = list(range(n));rng.shuffle(permutation)
                source_classes = [cl(rng.randbytes(rng.randrange(5 if rate == 127 else 32)), rate=rate,
                                     opt=rng.randrange(2), order=permutation[j]) for j in range(n)]
                reordered = rng.randrange(2)
                if rng.randrange(2):
                    last = permutation[-1] if reordered else n-1
                    source_classes[last].update(le=1, lb=0)
                options_count = len(expanded([(source_classes, reordered)]))
                case([(source_classes, reordered)], choice=rng.randrange(options_count),
                     offset=rng.randrange(8), damage=1, header_errors=True)
            # Arbitrary CRC widths with no parity: the wire has no octet padding.
            for crc, offset, unknown in itertools.product(range(19), range(8), range(2)):
                case([([cl(b'bit CRC', rate=0, crc=crc, **(dict(le=1, lb=0) if unknown else {}))], 0)], offset=offset)
            # Positive RS operates on the complete group, not on member boundaries.
            for rate, unknown in itertools.product(range(1, 128), range(2)):
                a_crc, b_crc = ((1, 7), (3, 5), (9, 15), (11, 13))[rate%4]
                case([([cl(b'A', fec=2, rate=rate, crc=a_crc),
                         cl(b'BC', rate=rate, crc=b_crc, **(dict(le=1, lb=0) if unknown else {}))], 0)],
                     offset=rate%8, damage='limit')
            for a_crc, b_crc in ((1, 7), (2, 6), (3, 5), (4, 4), (5, 3), (6, 2), (7, 1), (9, 15), (11, 13)):
                for rate, bad in itertools.product((0, 1), range(2)):
                    case([([cl(b'A', fec=2, rate=rate, crc=a_crc, bad_crc=bad==0),
                             cl(b'BC', rate=rate, crc=b_crc, bad_crc=bad==1, le=1, lb=0)], 0)], damage=1)
            for size in (249, 250, 251, 252, 253, 506):
                case([([cl(rng.randbytes(size), fec=2, crc=3),
                         cl(b'B', crc=5, le=1, lb=0)], 0)], damage=1)
            for rate in (0, 1):
                for choice in range(2):
                    # Optional CRC-3 removal now leaves a supported partial CRC-5 symbol.
                    case([([cl(b'A', rate=rate, fec=2, crc=3, opt=1),
                             cl(b'B', rate=rate, crc=5)], 0)], choice, damage=1)
                case([([cl(b'last', rate=rate, crc=5, order=2, le=1, lb=0),
                         cl(b'prefix', rate=rate, fec=2, crc=3, order=1),
                         cl(b'first', rate=0, crc=7, order=0)], 1)], offset=7, damage=1)
                case([([cl(b'prefix', rate=rate, fec=2, crc=8),
                         cl(b'', rate=rate, crc=3, le=1, lb=0)], 0)], damage=1)
                case([([cl(bytes([j]), rate=rate, fec=1 if j==62 else 2,
                           crc=6 if j==62 else 3) for j in range(63)], 0)], damage=1)
                for bad_first in (False, True):
                    case([([cl(b'first', rate=0, crc=3, bad_crc=bad_first),
                             cl(b'last', rate=rate, fec=2, crc=3),
                             cl(b'tail', rate=rate, crc=5, le=1, lb=0, bad_crc=not bad_first)], 0)], damage=1)
            # Fixed-length partial RS groups: all correction capabilities and
            # all omitted-padding widths; physical errors never hit virtual bits.
            for k, crc in itertools.product(range(1, 128), range(1, 8)):
                case([([cl(b'RS', rate=k, crc=crc)], 0)], offset=k%8,
                     damage='limit', header_errors=True)
            for k, crc, offset in itertools.product((1, 8, 127), range(1, 8), range(8)):
                case([([cl(b'phase', rate=k, crc=crc)], 0)], offset=offset, damage=1)
            for length, k in itertools.product((0, 249, 250, 252, 253, 254, 505, 506), (1, 8, 64)):
                case([([cl(rng.randbytes(length), fec=2, rate=k, crc=3),
                         cl(b'B', rate=k, crc=6)], 0)], offset=5, damage='limit')
            for bad_first in (True, False):
                case([([cl(b'first', fec=2, crc=3, bad_crc=bad_first),
                         cl(b'last', crc=6, bad_crc=not bad_first)], 0)], damage=1)
            for k, crc, offset in itertools.product((1, 127), range(1, 8), range(8)):
                case([([cl(b'zero padding', rate=k, crc=crc)], 0)],
                     offset=offset, bad_padding=True)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP RS frame oracle: {count} vectors, all capabilities, bit offsets, grouped/reordered/optional classes, until_end and long headers')


if __name__ == '__main__':
    main()
