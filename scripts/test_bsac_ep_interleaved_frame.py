#!/usr/bin/env python3
"""Synthetic complete mode-1/2 frames; independent forward interleaving and FEC."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_config import encode as config_encode
from test_bsac_ep_frame_header import expanded, protected, protected_header, RATES, RS_RATES, CRCS, DYNAMIC_CRCS
from test_bsac_ep_crc import remainder
from test_bsac_ep_srcpc import pack, messages
from test_bsac_ep_srcpc_sequence import encode_sequence
from test_bsac_ep_rs_class import class_encode
from test_bsac_ep_interleave import interleave
from test_bsac_ep_interleave_rs import interleave_rs


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_interleaved_frame_cases')
    a = p.parse_args();rng = random.Random(14496320021207);count = 0
    def cl(body='1011010', rate=8, **fields):
        if isinstance(body, bytes):
            body = ''.join(f'{v:08b}' for v in body)
        return dict(dict(body=body, fec=0, rate=rate, length=len(body)), **fields)
    with tempfile.TemporaryDirectory(prefix='sauti-ep-frame-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(sets, choice=0, offset=0, stuffing=1, flips=(), damage=0,
                     bad_group=None, expected_status=None, oracle=False, recover=False, trim=0, extra='', header_errors=False, header_bad_crc=False, **options):
                nonlocal count
                config, cbits, _ = config_encode(sets, offset=7-offset, stuffing=stuffing, **dict(dict(it=1), **options))
                variants = expanded(sets);source, selected = variants[choice]
                first = sum(len(classes) for classes, _ in sets[:source])
                order = [c.get('order', j) for j, c in enumerate(sets[source][0])]
                if sets[source][1]:
                    selected = sorted(selected, key=lambda item: order.index(item[0]-first))
                attrs = '';parts = [];rates = [];terms = [];widths = [];bad_crc = False
                src_classes = [];src_parts = [];src_rates = [];src_terms = []
                for j, (index, c) in enumerate(selected):
                    if c.get('le', 0) and c.get('lb', 0):
                        attrs += f'{len(c["body"]):0{c["lb"]}b}'
                    if c.get('re', 0):
                        attrs += f'{c.get("vrate", 0):03b}'
                    if c.get('ce', 0):
                        attrs += f'{c.get("vcrc", 0):03b}'
                    table = RS_RATES if c['fec'] else RATES
                    rate = table[c.get('vrate', 0)] if c.get('re', 0) else c['rate']
                    term = c.get('term', 0)
                    width = DYNAMIC_CRCS[c.get('vcrc', 0)] if c.get('ce', 0) else CRCS[c.get('crc', 0)]
                    widths.append(width);part = c['body'];rates.append(rate);terms.append(term)
                    if part and width:
                        crc = remainder(int(part, 2), width) ^ ((1 << width)-1)
                        if c.get('bad_crc', False):
                            crc ^= 1;bad_crc = True
                        part += f'{crc:0{width}b}'
                    parts.append(part)
                    if not c['fec']:
                        src_classes.append(j);src_parts.append(part);src_rates.append(rate);src_terms.append(term)
                src_wire, final, phase, rate = encode_sequence(src_parts, src_rates, src_terms, 0, 0, 0)
                received = list(src_wire)
                for bit in flips:
                    received[bit] = '1' if received[bit] == '0' else '0'
                src_wire = ''.join(received);distance = len(flips);wanted = 0 if bad_crc or bad_group is not None else 1
                if oracle:
                    assert not any(widths[j] for j in src_classes)
                    candidates = []
                    for possible in messages(sum(map(len, src_parts))):
                        split = [];at = 0
                        for part in src_parts:
                            split.append(possible[at:at+len(part)]);at += len(part)
                        coded, state, _, _ = encode_sequence(split, src_rates, src_terms, 0, 0, 0)
                        candidates.append((sum(x != y for x, y in zip(coded, src_wire)), possible, state))
                    distance = min(v[0] for v in candidates);winners = [v for v in candidates if v[0] == distance]
                    wanted = int(len(winners) == 1)
                    if recover:
                        assert wanted and winners[0][1] == ''.join(src_parts)
                    if wanted:
                        _, possible, final = winners[0];at = 0
                        for j in src_classes:
                            index, c = selected[j];size = len(c['body'])
                            selected[j] = (index, dict(c, body=possible[at:at+size]));at += size
                wires = ['']*len(selected);previous = 0
                for k, j in enumerate(src_classes):
                    length = len(encode_sequence(src_parts[:k+1], src_rates[:k+1], src_terms[:k+1], 0, 0, 0)[0])
                    wires[j] = src_wire[previous:length];previous = length
                pending = [];controls = [];mixed_chain = False;group_first = 0;groups = 0;largest = 0;corrected = 0;partial_fec = False
                for j, (_, c) in enumerate(selected):
                    if not c['fec']:
                        assert not pending
                        continue
                    if not pending:
                        group_first = j
                    pending.append(parts[j]);controls.append(c.get('inter', 0))
                    if c['fec'] == 1:
                        mixed_chain |= len(set(controls)) > 1
                        pending_bits = ''.join(pending);body = pack(pending_bits);k = rates[j];partial_fec |= bool(k and len(pending_bits)%8);wire, chunks = class_encode(body, k)
                        wire = bytearray(wire);data_pos = 0
                        for chunk, length in enumerate(chunks):
                            parity_pos = len(body)+2*k*chunk
                            if groups == bad_group and chunk == len(chunks)-1:
                                assert k == 1
                                wire[parity_pos] ^= 2;wire[parity_pos+1] ^= 1
                            else:
                                positions = list(range(data_pos, data_pos+length))+list(range(parity_pos, parity_pos+2*k))
                                changes = k if damage == 'limit' else min(damage, k)
                                for pos in rng.sample(positions, changes):
                                    wire[pos] ^= rng.randrange(1, 256);corrected += 1
                            data_pos += length
                        largest = max(largest, len(wire));wires[group_first] = pending_bits if not k else ''.join(f'{v:08b}' for v in wire)
                        pending = [];controls = [];groups += 1
                assert not pending
                wire = ''.join(wires)
                if trim:
                    wire = wire[:-trim]
                wire += extra
                pred = protected(choice, (len(variants)-1).bit_length())
                width = len(attrs)+(3 if stuffing else 0)
                encoded_length = len(protected_header(0, width, options.get('header', 0), options.get('hr', 0), options.get('hc', 0)))
                pad = (-(len(pred)+encoded_length+len(wire))) % 8 if stuffing else 0
                if stuffing:
                    attrs += f'{pad:03b}'
                attrib = protected_header(int(attrs, 2) if attrs else 0, width, options.get('header', 0),
                                          options.get('hr', 0), options.get('hc', 0), header_bad_crc)
                header_changed = 0
                if header_errors:
                    if pred:
                        pred = pred[:-1]+str(1-int(pred[-1]));header_changed += 1
                    if attrib:
                        attrib = attrib[:-1]+str(1-int(attrib[-1]));header_changed += 1
                # Apply class layers BEFORE stuffing, then both header layers.
                mode = options.get('it', 1)
                if mode == 2:
                    concatenated = [part for part, (_, c) in zip(wires, selected) if c.get('inter', 0) == 3]
                    outside = [part for part, (_, c) in zip(wires, selected) if c.get('inter', 0) == 0]
                    interleaved = ''.join(concatenated)
                    for part, (_, c) in reversed(list(zip(wires, selected))):
                        switch = c.get('inter', 0)
                        if switch in (1, 2):
                            interleaved = (interleave_rs(part, interleaved) if len(part)%8 == 0 else interleave(part, interleaved, 28)) if c['fec'] else interleave(part, interleaved, max(1, len(part)) if switch == 1 else 28)
                    interleaved += ''.join(outside)
                else:
                    interleaved = ''
                    for part, (_, c) in reversed(list(zip(wires, selected))):
                        interleaved = (interleave_rs(part, interleaved) if len(part)%8 == 0 else interleave(part, interleaved, 28)) if c['fec'] else interleave(part, interleaved, 28)
                if trim or extra:
                    interleaved = wire  # malformed size fixture; layout must reject
                interleaved += '1'*pad
                interleaved = interleave(attrib, interleaved, len(attrib) if width <= 16 and attrib else 28)
                frame = interleave(pred, interleaved, len(pred) if pred else 1);assert len(frame) % 8 == 0
                status = -2 if options.get('it', 1) not in (1, 2) or options.get('frames', 1) != 1 or (mode == 2 and mixed_chain) or partial_fec else 1
                if any(c['fec'] and len(part)%8 and (mode == 1 or c.get('inter', 0) == 1) for part, (_, c) in zip(wires, selected)):
                    status = -2
                if header_bad_crc:
                    status = 0
                if expected_status is not None:
                    status = expected_status
                if status != 1:
                    wanted = status
                output_bits = ''.join(c['body'] for _, c in sorted(selected)) if status == 1 else ''
                output = pack(output_bits)
                steps = sum(len(part)+4*term for part, term in zip(src_parts, src_terms) if part)
                decoded = (sum(map(len, src_parts))+7)//8
                scratch = len(output)+(len(src_wire)+7)//8+decoded+max(decoded+2*steps, 2*largest) if status == 1 else 0
                if status == 1:
                    frame_bytes = len(frame)//8
                    class_bytes = (len(wire)+7)//8
                    interleave_work = 3*class_bytes
                    if mode == 2:
                        region = sum(len(part) for part, (_, c) in zip(wires, selected) if c.get('inter', 0))
                        interleave_work = class_bytes+3*((region+7)//8)
                    scratch = max(3*frame_bytes, 2*frame_bytes+interleave_work+scratch)
                end = offset+len(frame);input_bits = '10100101'[:offset]+frame+'11001';data = pack(input_bits)
                values = (len(config), cbits, 7-offset, len(data), len(input_bits), offset, len(frame),
                          status & 0xffffffff, wanted & 0xffffffff, len(output), len(output_bits), distance, header_changed,
                          scratch, end, len(frame) <= 8192,
                          sum(bool(part) and bool(width) for part, width in zip(parts, widths)),
                          len(src_wire), final, rate, phase, groups, corrected)
                f.write(struct.pack('>23I', *values));f.write(config);f.write(data);f.write(output);count += 1
            for rs, src in itertools.product(range(128), range(25)):
                case([([cl('101', src, crc=5), cl(b'R', rate=rs, fec=1, crc=8),
                         cl('01101', (src+7)%25, crc=18, term=rs%2)], 0)], offset=(rs+src)%8, damage='limit')
            for last_fec, rate, crc in itertools.product((0, 1), (0, 1, 8, 24), range(19)):
                if last_fec and CRCS[crc]%8:
                    continue
                last = cl(b'LAST' if last_fec else '10101', rate, fec=last_fec, crc=crc, le=1, lb=0, term=1)
                case([([cl('101', rate=3), cl(b'RS', rate=2, fec=2, crc=8),
                         cl(b'chain', rate=2, fec=1, crc=18), cl('011', rate=16), last], 0)], damage=1)
                last = dict(last, body='', length=0)
                case([([cl('101', rate=3), cl(b'RS', rate=2, fec=1), last], 0)], damage=1)
            for ta, tb, ra, rb in itertools.product(range(2), range(2), (0, 3, 8, 24), (0, 3, 8, 24)):
                case([([cl('101', ra, term=ta), cl(b'X', rate=1, fec=1), cl('01', rb, term=tb)], 0)],
                     flips=(0,), damage=1, oracle=True)
            # A later SRCPC class must resolve the earlier path even across RS.
            case([([cl('10100101', rate=0), cl(b'RS', fec=1, rate=1),
                     cl('1', rate=24, term=1)], 0)], flips=(1,), damage=1, oracle=True, recover=True)
            for tail in (b'', b'x', b'last'*70):
                case([([cl('101', rate=3), cl(b'prefix', fec=2, rate=1, crc=8),
                         cl(tail, fec=1, rate=1, crc=16, le=1, lb=0)], 0)], damage=1)
            for choice in range(3):
                case([([cl('1', opt=1), cl(b'R', fec=1, rate=1)], 0),
                      ([cl(b'R', fec=1, rate=1), cl('101', crc=5)], 0)], choice, damage=1)
            # until_end exceeds the 16-bit fixed-length field.
            case([([cl(b'R', fec=1, rate=1),
                     cl('10100101'*8193, rate=8, crc=18, term=1, le=1, lb=0)], 0)], damage=1)
            for last_fec in (0, 1):
                classes = [cl(b'last' if last_fec else '10101', rate=8, fec=last_fec, le=1, lb=0, order=1, crc=8),
                           cl(b'RS', rate=2, fec=1, order=2, crc=16), cl('101', rate=3, order=0, crc=5)]
                case([(classes, 1)], offset=7, damage=1)
            for choice in range(4):
                case([([cl('101', opt=1, order=2), cl(b'RS', rate=1, fec=1, opt=1, order=1),
                         cl('10111', term=1, crc=18, order=0)], 1)], choice, damage=1)
            for bad_fec, first in itertools.product((0, 1), (False, True)):
                bad = cl(b'bad' if bad_fec else '101', rate=8, fec=bad_fec, crc=8, bad_crc=True)
                good = cl('101', rate=24, crc=18)
                case([([bad, good] if first else [good, bad], 0)], damage=1)
            for bad_group in (0, 1):
                case([([cl(b'first', rate=1, fec=1), cl('101', rate=24, crc=5),
                         cl(b'last', rate=1, fec=1)], 0)], bad_group=bad_group)
            for length in (0, 1, 252, 253, 254, 506):
                case([([cl('101', rate=3), cl(rng.randbytes(length), rate=1, fec=1, crc=16),
                         cl('01101', rate=24, crc=18, term=1)], 0)], damage=1)
            for crc in range(19):
                case([([cl('101', crc=crc, rate=24, term=1), cl(b'X', rate=1, fec=1)], 0)], flips=(0,), damage=1)
                case([([cl('', fec=1, rate=127, crc=crc), cl('', crc=crc, term=1)], 0)])
            for selector in range(8):
                case([([cl('101', re=1, vrate=selector, ce=1, vcrc=selector, le=1, lb=15),
                         cl(b'RS', fec=1, re=1, vrate=selector, ce=1, vcrc=selector)], 0)])
            for hr, hc in itertools.product((0, 8, 24), (0, 5, 16, 18)):
                case([([cl('101', le=1, lb=15, re=1, vrate=7), cl(b'RS', fec=1, rate=1)], 0)], header=1, hr=hr, hc=hc)
            for offset in range(8):
                case([([], 0), ([cl('101', le=1, lb=15, crc=5), cl(b'RS', fec=1, rate=1, crc=16)], 0)],
                     choice=1, offset=offset, header=1, hr=24, hc=5, header_errors=True, damage=1)
            for hc in (1, 5, 18):
                case([([cl('101', le=1, lb=15, crc=5), cl(b'RS', fec=1, rate=1)], 0)],
                     header=1, hr=24, hc=hc, header_bad_crc=True)
            case([([cl('10101010', rate=0)], 0)], stuffing=0)
            case([([cl(b'RS', rate=1, fec=1, crc=16)], 0)], stuffing=0, damage=1)
            case([([], 0)], stuffing=0)
            case([([cl('', rate=0, le=1, lb=0, crc=8)], 0)], extra='0'*8, expected_status=0)
            case([([cl('101', rate=0), cl('', fec=1, rate=1, le=1, lb=0)], 0)], extra='0'*8, expected_status=0)
            case([([cl('101', rate=0), cl(b'RS', fec=1, rate=1)], 0)], trim=1, expected_status=0)
            case([([cl('101', rate=0), cl(b'RS', fec=1, rate=1)], 0)], extra='0', expected_status=0)
            case([([cl('101')], 0)], it=2)
            case([([cl('101')], 0)], frames=2)
            for reordered in (0, 1):
                case([([cl(b'R' if j%3==1 else '101'[:j%4], rate=1 if j%3==1 else j%25,
                           fec=int(j%3==1), crc=8 if j%3==1 else j%19, term=j%2, order=62-j)
                        for j in range(63)], reordered)], damage=1)
            # Mode 2: every RS/SRCPC rate pair, with different switch owners.
            for rs, src in itertools.product(range(128), range(25)):
                case([([cl('101', src, crc=5, inter=rs%4),
                         cl(b'R', rate=rs, fec=1, crc=8, inter=(0, 1, 3)[src%3]),
                         cl('01101', (src+7)%25, crc=18, term=rs%2, inter=(rs+src)%4)], 0)],
                     it=2, offset=(rs+src)%8, damage='limit')
            # All legal switches, including no active recursive layers and empty X/Y.
            for a_sw, r_sw, b_sw, term, empty in itertools.product(range(4), (0, 1, 3), range(4), range(2), range(3)):
                case([([cl('' if empty == 1 else '101', rate=3, crc=5, term=term, inter=a_sw),
                         cl(b'' if empty == 2 else b'RS', fec=1, rate=1, crc=16, inter=r_sw),
                         cl('' if empty == 2 else '01101', rate=24, crc=18, term=1-term, inter=b_sw)], 0)],
                     it=2, offset=(a_sw+r_sw+b_sw)%8, damage=1)
            for fec in (0, 1):
                for switch, crc, empty in itertools.product((0, 1, 3) if fec else range(4), (0, 8, 18), range(2)):
                    tail = b'' if empty else b'last'
                    last = cl(tail if fec else ('' if empty else '10101'), fec=fec, rate=8, crc=crc,
                              le=1, lb=0, inter=switch, order=1, term=1)
                    case([([last, cl(b'RS', fec=1, rate=1, crc=16, inter=0, order=2),
                             cl('101', rate=3, crc=5, inter=3, order=0)], 1)], it=2, damage=1, offset=7)
            for choice in range(4):
                case([([cl('101', opt=1, order=1, inter=2), cl(b'RS', fec=1, rate=1, opt=1, order=2, inter=0),
                         cl('11001', crc=18, order=0, inter=3)], 1)], choice, it=2, damage=1)
            for switches in itertools.product(range(4), (0, 1, 3), range(4)):
                case([([cl('101', rate=3, inter=switches[0]), cl(b'RS', fec=1, rate=1, inter=switches[1]),
                         cl('01', rate=24, term=1, inter=switches[2])], 0)], it=2, flips=(0,), damage=1, oracle=True)
            for bad_first, switch in itertools.product(range(2), range(4)):
                case([([cl('101', rate=8, crc=5, bad_crc=bad_first==1, inter=switch),
                         cl(b'RS', fec=1, rate=1, crc=16, bad_crc=bad_first==0, inter=3)], 0)], it=2, damage=1)
            for offset in range(8):
                case([([], 0), ([cl('101', le=1, lb=15, crc=5, inter=1),
                                 cl(b'RS', fec=1, rate=1, crc=16, inter=0)], 0)],
                     choice=1, offset=offset, it=2, header=1, hr=24, hc=5, header_errors=True, damage=1)
            for selector in range(8):
                case([([cl('101', re=1, vrate=selector, ce=1, vcrc=selector, le=1, lb=15, inter=selector%4),
                         cl(b'RS', fec=1, re=1, vrate=selector, ce=1, vcrc=selector, inter=3)], 0)], it=2)
            for switch in range(4):
                case([([cl('101', rate=3, inter=1), cl(b'RS', fec=1, rate=1, inter=3),
                         cl('10100101'*8193, rate=8, crc=18, term=1, le=1, lb=0, inter=switch)], 0)], it=2, damage=1)
            for empty in (False, True):
                for reordered in (0, 1):
                    case([([cl((b'' if empty else b'R') if j%3==1 else ('' if empty else '101'[:j%4]),
                               rate=1 if j%3==1 else j%25, fec=int(j%3==1), crc=8 if j%3==1 else j%19,
                               inter=(0, 1, 3)[j%3] if j%3==1 else j%4, term=j%2, order=62-j)
                            for j in range(63)], reordered)], it=2, damage=1)
            for it in (1, 2):
                case([([], 0)], it=it, stuffing=0)
                case([([cl(b'R', fec=2, rate=1, inter=3), cl(b'S', fec=1, rate=1, inter=0)], 0)], it=it)
            case([([cl('101')], 0)], it=0)
            # RS chains are encoded/interleaved as one class, with per-member CRC.
            controls = ((1, 0), (2, 0), (2, 1), (2, 3))
            for k, (it, switch), pattern in itertools.product(range(128), controls, range(4)):
                chain_first = b'' if pattern == 1 else b'A';chain_second = b'' if pattern == 2 else b'BC'
                tail = b'' if pattern == 3 else b'D'
                case([([cl('101', rate=3, crc=5, inter=2),
                         cl(chain_first, fec=2, rate=k, crc=8 if chain_first else 5, inter=switch),
                         cl(chain_second, fec=2, rate=k, crc=16 if chain_second else 5, inter=switch),
                         cl(tail, fec=1, rate=k, crc=18 if tail else 5, inter=switch,
                            **(dict(le=1, lb=0) if pattern >= 2 else {}))], 0)],
                     it=it, offset=(k+pattern)%8, damage='limit')
            for it, switch in controls:
                for bad in range(3):
                    case([([cl(b'A', fec=2, rate=1, crc=8, inter=switch, bad_crc=bad==0),
                             cl(b'B', fec=2, rate=1, crc=16, inter=switch, bad_crc=bad==1),
                             cl(b'C', fec=1, rate=1, crc=18, inter=switch, bad_crc=bad==2)], 0)], it=it, damage=1)
                case([([cl(b'first', fec=1, rate=1, inter=switch), cl('101', rate=24, crc=5, inter=2),
                         cl(b'A', fec=2, rate=1, crc=8, inter=switch),
                         cl(b'B', fec=1, rate=1, crc=16, inter=switch)], 0)], it=it, bad_group=1)
                for a_size, b_size in ((249, 4), (250, 4), (253, 1), (506, 3)):
                    case([([cl(rng.randbytes(a_size), fec=2, rate=1, crc=8, inter=switch),
                             cl(rng.randbytes(b_size), fec=1, rate=1, crc=16, inter=switch, le=1, lb=0)], 0)], it=it, damage=1)
                for choice in range(4):
                    case([([cl(b'last', fec=1, rate=8, crc=16, le=1, lb=0, inter=switch, order=1),
                             cl(b'A', fec=2, rate=8, crc=8, opt=1, inter=switch, order=2),
                             cl(b'B', fec=2, rate=8, crc=18, opt=1, inter=switch, order=0)], 1)],
                         choice, it=it, offset=7, damage='limit')
                for empty in (False, True):
                    case([([cl(b'' if empty or j%5==0 else bytes([j]), fec=1 if j==62 else 2,
                               rate=3, crc=(8, 16, 18)[j%3], inter=switch, order=62-j)
                            for j in range(63)], 0)], it=it, damage='limit')
                for extra_bytes in (1, 2):
                    case([([cl(b'X'*253, fec=2, rate=1, inter=switch),
                             cl(b'', fec=1, rate=1, inter=switch, le=1, lb=0)], 0)],
                         it=it, extra='0'*(8*extra_bytes), expected_status=0)
            for selector in range(8):
                k = RS_RATES[selector]
                case([([cl(b'A', fec=2, re=1, vrate=selector, crc=8, inter=1),
                         cl(b'B', fec=2, rate=k, crc=16, inter=1),
                         cl(b'C', fec=1, re=1, vrate=selector, crc=18, inter=1)], 0)], it=2, damage='limit')
            for switch in (0, 1, 3):
                case([([cl('10100101', rate=0, inter=3),
                         cl(b'R', fec=2, rate=1, inter=switch), cl(b'S', fec=1, rate=1, inter=switch),
                         cl('1', rate=24, term=1, inter=2)], 0)], it=2, flips=(1,), damage=1, oracle=True, recover=True)
            for a_switch, b_switch, empty in itertools.product((0, 1, 3), (0, 1, 3), range(2)):
                if a_switch != b_switch:
                    case([([cl(b'' if empty else b'A', fec=2, rate=1, inter=a_switch),
                             cl(b'B', fec=1, rate=1, inter=b_switch)], 0)], it=2)
            for crc, switch, offset, unknown in itertools.product(range(19), (0, 3), (0, 7), range(2)):
                case([([cl('101', rate=3, crc=5, inter=2),
                         cl(b'CRC', fec=1, rate=0, crc=crc, inter=switch, **(dict(le=1, lb=0) if unknown else {}))], 0)],
                     it=2, offset=offset)
            for a_crc, b_crc in ((1, 7), (2, 6), (3, 5), (4, 4), (5, 3), (6, 2), (7, 1), (9, 15), (11, 13), (3, 3)):
                for mode, switch in ((1, 0), (2, 0), (2, 1), (2, 3)):
                    case([([cl('101', rate=8, crc=5, inter=2),
                             cl(b'A', fec=2, rate=0, crc=a_crc, inter=switch),
                             cl(b'BC', fec=1, rate=0, crc=b_crc, inter=switch, le=1, lb=0)], 0)], it=mode)
            for crc in (1, 3, 5, 9, 15):
                for mode, switch in ((1, 0), (2, 1)):
                    case([([cl(b'CRC', fec=1, rate=0, crc=crc, inter=switch)], 0)], it=mode)
                for switch in (0, 3):
                    case([([cl(b'bad', fec=1, rate=0, crc=crc, bad_crc=True, inter=switch),
                             cl(b'RS', fec=1, rate=1, crc=16, inter=1)], 0)], it=2, damage=1)
            case([([cl(b'prefix', fec=2, rate=0, crc=3, inter=3),
                     cl(b'', fec=1, rate=0, crc=5, inter=3, le=1, lb=0)], 0)], it=2)
            for k, (mode, switch) in itertools.product(range(1, 128), ((1, 0), (2, 0), (2, 1), (2, 3))):
                a_crc, b_crc = ((1, 7), (3, 5), (9, 15), (11, 13))[k%4]
                case([([cl('101', rate=3, crc=5, inter=2),
                         cl(b'A', fec=2, rate=k, crc=a_crc, inter=switch),
                         cl(b'BC', fec=1, rate=k, crc=b_crc, inter=switch, **(dict(le=1, lb=0) if k%2 else {}))], 0)],
                     it=mode, offset=k%8, damage='limit')
            for mode, switch in ((1, 0), (2, 0), (2, 1), (2, 3)):
                for bad in range(2):
                    case([([cl(b'A', fec=2, rate=1, crc=3, inter=switch, bad_crc=bad==0),
                             cl(b'BC', fec=1, rate=1, crc=5, inter=switch, bad_crc=bad==1, le=1, lb=0)], 0)], it=mode, damage=1)
                for size in (250, 251, 252, 253):
                    case([([cl(rng.randbytes(size), fec=2, rate=1, crc=3, inter=switch),
                             cl(b'B', fec=1, rate=1, crc=5, inter=switch, le=1, lb=0)], 0)], it=mode, damage=1)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP mode-1/2 frame oracle: {count} vectors, all RS/SRCPC rate pairs, CRC, joint paths across RS, until_end, class order and RS chains')


if __name__ == '__main__':
    main()
