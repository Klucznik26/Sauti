#!/usr/bin/env python3
"""Source-frame concatenation with modes 0/1/2, class restructuring and FEC."""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_config import encode as config_encode
from test_bsac_ep_frame_header import expanded, protected, CRCS
from test_bsac_ep_crc import remainder
from test_bsac_ep_srcpc import pack, messages
from test_bsac_ep_srcpc_sequence import encode_sequence
from test_bsac_ep_rs_class import class_encode, transmitted_bits, symbol_error
from test_bsac_ep_interleave import interleave
from test_bsac_ep_interleave_rs import interleave_rs


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_concat_frame_cases')
    args = p.parse_args();rng = random.Random(14496320021211);count = 0
    def cl(parts, **fields):
        parts = [''.join(f'{v:08b}' for v in part) if isinstance(part, bytes) else part for part in parts]
        assert len(set(map(len, parts))) == 1
        return dict(dict(parts=parts, length=len(parts[0]), fec=0, rate=8), **fields)
    with tempfile.TemporaryDirectory(prefix='sauti-ep-concat-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(sets, frames=2, choice=0, offset=0, stuffing=1, damage=0, flips=(),
                     header_errors=False, extra='', expected_status=None, bad_group=None, recover=False, **options):
                nonlocal count
                config, cbits, _ = config_encode(sets, offset=7-offset, stuffing=stuffing, frames=frames, **options)
                variants = expanded(sets);source, selected = variants[choice]
                first = sum(len(cls) for cls, _ in sets[:source])
                if sets[source][1]:
                    order = [c.get('order', j) for j, c in enumerate(sets[source][0])]
                    selected = sorted(selected, key=lambda row: order.index(row[0]-first))
                source_group = [];unsupported_chain = False
                for _, c in selected:
                    if c['fec']:
                        source_group.append(c)
                        if c['fec'] == 1:
                            unsupported_chain |= len(source_group)>1 and any(not item.get('cat', 0) for item in source_group)
                            source_group = []
                    else:
                        assert not source_group
                assert not source_group
                units = [];bad_crc = False
                for index, c in selected:
                    assert len(c['parts']) == frames
                    groups = [''.join(c['parts'])] if c.get('cat', 0) else c['parts']
                    for unit_index, information in enumerate(groups):
                        crc = CRCS[c.get('crc', 0)];body = information
                        if body and crc:
                            check = remainder(int(body, 2), crc)^((1<<crc)-1)
                            if c.get('bad_crc', -1) == unit_index:
                                check ^= 1;bad_crc = True
                            body += f'{check:0{crc}b}'
                        units.append((c, body))
                parts = [body for c, body in units if not c['fec']]
                rates = [c['rate'] for c, body in units if not c['fec']]
                terms = [c.get('term', 0) for c, body in units if not c['fec']]
                src_wire, final, phase, rate = encode_sequence(parts, rates, terms, 0, 0, 0)
                received = list(src_wire)
                for bit in flips:
                    received[bit] = '1' if received[bit] == '0' else '0'
                if recover:
                    expected = ''.join(parts);candidates = []
                    for possible in messages(len(expected)):
                        split = [];where = 0
                        for part in parts:
                            split.append(possible[where:where+len(part)]);where += len(part)
                        coded = encode_sequence(split, rates, terms, 0, 0, 0)[0]
                        candidates.append((sum(x!=y for x, y in zip(coded, received)), possible))
                    best = min(v[0] for v in candidates)
                    assert [message for score, message in candidates if score == best] == [expected]
                src_wire = ''.join(received);at = 0;src_index = 0;unit_wires = ['']*len(units)
                largest = 0;groups = 0;corrected = 0;pending = [];controls = [];mixed_controls = False;partial_fec = False;group_first = 0
                for unit, (c, body) in enumerate(units):
                    if not c['fec']:
                        assert not pending
                        end = len(encode_sequence(parts[:src_index+1], rates[:src_index+1], terms[:src_index+1], 0, 0, 0)[0])
                        unit_wires[unit] = src_wire[at:end];at = end;src_index += 1
                    else:
                        if not pending:
                            group_first = unit
                        pending.append(body);controls.append(c.get('inter', 0))
                        if c['fec'] != 1:
                            continue
                        mixed_controls |= len(set(controls))>1
                        pending_bits = ''.join(pending);clean = pack(pending_bits);partial_fec |= bool(c['rate'] and len(pending_bits)%8);coded, chunks = class_encode(clean, c['rate']);coded = bytearray(coded);start = 0
                        for part, length in enumerate(chunks):
                            parity_start = len(clean)+2*c['rate']*part
                            positions = list(range(start, start+length))+list(range(parity_start, parity_start+2*c['rate']))
                            if groups == bad_group and part == len(chunks)-1:
                                assert c['rate'] == 1
                                coded[parity_start] ^= 2;coded[parity_start+1] ^= 1
                            else:
                                changes = c['rate'] if damage == 'limit' else min(damage, c['rate'])
                                for pos in rng.sample(positions, changes):
                                    coded[pos] ^= symbol_error(rng, pos, len(pending_bits));corrected += 1
                            start += length
                        largest = max(largest, len(coded));unit_wires[group_first] = pending_bits if not c['rate'] else transmitted_bits(coded, len(pending_bits), bool(options.get("it", 0)));groups += 1
                        pending = [];controls = []
                assert not pending
                wire = ''.join(unit_wires)+extra
                pred = protected(choice, (len(variants)-1).bit_length())
                attr_len = len(protected(0, 3)) if stuffing else 0;pad = (-(len(pred)+attr_len+len(wire)))%8
                attrib = protected(pad, 3) if stuffing else ''
                header_changed = 0
                if header_errors:
                    if pred:
                        pred = pred[:-1]+str(1-int(pred[-1]));header_changed += 1
                    if attrib:
                        attrib = attrib[:-1]+str(1-int(attrib[-1]));header_changed += 1
                mode = options.get('it', 0)
                if mode:
                    body = ''.join(part for part, (c, _) in zip(unit_wires, units) if mode == 2 and c.get('inter', 0) == 3)
                    for part, (c, _) in reversed(list(zip(unit_wires, units))):
                        switch = c.get('inter', 0)
                        if mode == 1 or switch in (1, 2):
                            width = max(1, len(part)) if mode == 2 and switch == 1 else 28
                            body = (interleave_rs(part, body) if len(part)%8 == 0 else interleave(part, body, 28)) if c['fec'] else interleave(part, body, width)
                    if mode == 2:
                        body += ''.join(part for part, (c, _) in zip(unit_wires, units) if not c.get('inter', 0))
                    if extra:
                        body += extra
                    body += '1'*pad
                    body = interleave(attrib, body, len(attrib) if attrib else 1)
                    frame = interleave(pred, body, len(pred) if pred else 1)
                else:
                    frame = pred+attrib+wire+'1'*pad
                assert len(frame)%8 == 0
                status = 1
                if frames == 1 or len(units)>441 or unsupported_chain or (mode == 2 and mixed_controls):
                    status = -2
                elif any(c.get('le', 0) or c.get('re', 0) or c.get('ce', 0) for cls, _ in sets for c in cls):
                    status = -1
                elif partial_fec and mode:
                    status = -2
                elif extra or (not stuffing and pad):
                    status = 0
                if any(c['fec'] and len(part)%8 and (mode == 1 or (mode == 2 and c.get('inter', 0) == 1)) for part, (c, _) in zip(unit_wires, units)):
                    status = -2
                if expected_status is not None:
                    status = expected_status
                wanted = 0 if (bad_crc or bad_group is not None) and status == 1 else status
                canonical = sorted(selected)
                source_bits = sum(c['length'] for _, c in canonical)
                output = b''.join(pack(''.join(c['parts'][frame] for _, c in canonical)) for frame in range(frames)) if status == 1 else b''
                total_bits = source_bits*frames
                stage_bytes = (total_bits+7)//8;decoded = (sum(map(len, parts))+7)//8
                steps = sum(len(part)+4*term for part, term in zip(parts, terms) if part)
                fec_scratch = stage_bytes+(len(src_wire)+7)//8+decoded+max(decoded+2*steps, 2*largest)
                decode_scratch = fec_scratch
                if mode:
                    frame_bytes = len(frame)//8;class_bytes = (len(wire)+7)//8
                    interleave_work = 3*class_bytes
                    if mode == 2:
                        region = sum(len(part) for part, (c, _) in zip(unit_wires, units) if c.get('inter', 0))
                        interleave_work = class_bytes+3*((region+7)//8)
                    decode_scratch = max(3*frame_bytes, 2*frame_bytes+interleave_work+fec_scratch)
                scratch = stage_bytes+decode_scratch if status == 1 else 0
                end = offset+len(frame);source_input = '10100101'[:offset]+frame+'11001';data = pack(source_input)
                values = (len(config), cbits, 7-offset, len(data), len(source_input), offset, len(frame),
                          status & 0xffffffff, wanted & 0xffffffff, len(output), total_bits, len(flips), header_changed,
                          scratch, end, len(frame)<=8192, sum(bool(body) and bool(CRCS[c.get('crc', 0)]) for c, body in units),
                          len(src_wire), final, rate, phase, groups, corrected, frames, source_bits, (source_bits+7)//8, len(units))
                f.write(struct.pack('>27I', *values));f.write(config);f.write(data);f.write(output);count += 1
            for frames, rate, cat, term in itertools.product(range(2, 8), range(25), range(2), range(2)):
                case([([cl(['10101' if j%2 else '01010' for j in range(frames)], rate=rate, cat=cat, term=term, crc=5)], 0)], frames, offset=rate%8)
            for frames, k, cat in itertools.product(range(2, 8), range(128), range(2)):
                case([([cl([bytes([j+1]) for j in range(frames)], fec=1, rate=k, cat=cat, crc=8)], 0)], frames, offset=k%8, damage='limit')
            for frames, flags, pad_source in itertools.product(range(2, 8), itertools.product(range(2), repeat=3), range(2)):
                case([([cl(['101' if j%2 else '010' for j in range(frames)], cat=flags[0], crc=5, order=1, term=1),
                         cl([bytes([j+1]) for j in range(frames)], cat=flags[1], fec=1, rate=1, crc=16, order=2),
                         cl([('0110101' if j%2 else '1001010') if pad_source else ('01101' if j%2 else '10010') for j in range(frames)], cat=flags[2], crc=18, order=0)], 1)], frames, damage=1)
            for crc, cat, frames in itertools.product(range(19), range(2), (2, 7)):
                case([([cl(['10101']*frames, cat=cat, crc=crc, rate=24, term=1)], 0)], frames, flips=(0,))
                case([([cl(['']*frames, cat=cat, crc=crc, term=1)], 0)], frames)
            for cat, fec in itertools.product(range(2), range(2)):
                frames = 3
                for bad in range(1 if cat else frames):
                    case([([cl([b'X']*frames if fec else ['101']*frames, fec=fec, rate=8, crc=8, cat=cat, bad_crc=bad)], 0)], frames, damage=1)
            for choice in range(4):
                case([([cl(['101']*3, cat=1, opt=1, order=1), cl([b'R']*3, fec=1, rate=1, opt=1, order=2),
                         cl(['01101']*3, cat=1, crc=18, order=0)], 1)], 3, choice, damage=1, header_errors=True)
            for count_classes, cat in ((9, 0), (10, 0), (63, 1)):
                case([([cl(['101']*7, cat=cat, rate=j%25, term=j%2, crc=j%19) for j in range(count_classes)], 0)], 7)
            for length in (0, 1, 252, 253, 254):
                case([([cl([rng.randbytes(length) for _ in range(3)], fec=1, rate=1, cat=1, crc=16)], 0)], 3, damage=1)
            for crc, cat in itertools.product(range(19), range(2)):
                case([([cl([b'']*7, fec=1, rate=127, cat=cat, crc=crc)], 0)], 7)
                case([([cl([b'R']*3, fec=1, rate=1, cat=cat, crc=crc)], 0)], 3, damage=1)
            case([([cl(['101']*7, cat=int(j==9)) for j in range(10)], 0)], 7)
            case([([cl(['10101'*13107]*7, rate=0, cat=1, crc=18)], 0)], 7)
            case([([], 0)], 7, stuffing=0)
            case([([cl(['10101010']*2, rate=0)], 0)], 2, stuffing=0)
            case([([cl(['101']*2)], 0)], 2, extra='0'*8)
            for field in ('le', 're', 'ce'):
                case([([cl(['101']*2, **{field: 1})], 0)], 2)
            case([([cl(['101']*2)], 0), ([cl(['101']*2, le=1, lb=0)], 0)], 2)
            case([([cl([b'R']*2, fec=2, rate=1), cl([b'S']*2, fec=1, rate=1)], 0)], 2)
            case([([cl(['101']*2)], 0)], 2, it=1)
            case([([cl(['101'])], 0)], 1)
            for mode in (1, 2):
                for frames, rate, cat, term in itertools.product(range(2, 8), range(25), range(2), range(2)):
                    case([([cl(['10101' if j%2 else '01010' for j in range(frames)], rate=rate, cat=cat,
                               term=term, crc=5, inter=(rate+frames)%4)], 0)], frames, offset=rate%8, it=mode)
                for frames, k, cat in itertools.product(range(2, 8), range(128), range(2)):
                    case([([cl([bytes([j+1]) for j in range(frames)], fec=1, rate=k, cat=cat, crc=8,
                               inter=(0, 1, 3)[(k+cat)%3])], 0)], frames, offset=k%8, damage='limit', it=mode)
                for choice in range(4):
                    case([([cl(['101']*3, cat=1, opt=1, order=1, inter=2),
                             cl([bytes([j+1]) for j in range(3)], fec=1, rate=1, opt=1, order=2, inter=0),
                             cl(['01101']*3, cat=1, crc=18, order=0, inter=3)], 1)],
                         3, choice, damage=1, header_errors=True, it=mode)
                for crc, cat in itertools.product(range(19), range(2)):
                    case([([cl(['10101']*3, cat=cat, crc=crc, rate=24, term=1, inter=1)], 0)], 3, flips=(0,), it=mode)
                    case([([cl([b'']*7, fec=1, rate=127, cat=cat, crc=crc, inter=3)], 0)], 7, it=mode)
                for bad, cat in itertools.product(range(3), range(2)):
                    if cat and bad:
                        continue
                    case([([cl(['101']*3, crc=5, inter=3),
                             cl([b'X']*3, fec=1, rate=1, crc=16, cat=cat, bad_crc=bad, inter=1)], 0)],
                         3, damage=1, it=mode)
                for count_classes, cat in ((9, 0), (10, 0), (63, 1)):
                    case([([cl(['101']*7, cat=cat, rate=j%25, term=j%2, crc=j%19, inter=j%4)
                            for j in range(count_classes)], 0)], 7, it=mode)
                case([([cl(['10101'*13107]*7, rate=0, cat=1, crc=18, inter=2)], 0)], 7, it=mode)
                case([([], 0)], 7, stuffing=0, it=mode)
                case([([cl(['101']*2, inter=1)], 0)], 2, extra='0'*8, it=mode)
                case([([cl(['101']*2, le=1)], 0)], 2, it=mode)
                case([([cl([b'R']*2, fec=2, rate=1), cl([b'S']*2, fec=1, rate=1)], 0)], 2, it=mode)
            for frames, cats, switches in itertools.product((2, 7), itertools.product(range(2), repeat=3),
                                                          itertools.product(range(4), (0, 1, 3), range(4))):
                case([([cl(['101' if j%2 else '010' for j in range(frames)], cat=cats[0], crc=5, term=1, inter=switches[0]),
                         cl([bytes([j+1]) for j in range(frames)], cat=cats[1], fec=1, rate=1, crc=16, inter=switches[1]),
                         cl(['0110101' if j%2 else '1001010' for j in range(frames)], cat=cats[2], crc=18, inter=switches[2])], 0)],
                     frames, damage=1, it=2, offset=sum(switches)%8)
            for mode, frames, cat, switch in itertools.product((1, 2), (2, 7), range(2), range(4)):
                case([([cl([bytes([j+1]) for j in range(frames)], rate=0, cat=cat, inter=switch)], 0)],
                     frames, stuffing=0, it=mode)
            for mode, cat in itertools.product((1, 2), range(2)):
                case([([cl(['101']*3, rate=24, term=1, crc=5, cat=cat, bad_crc=0 if cat else 2, inter=2)], 0)], 3, it=mode)
            # Full 63-source-class syntax, up to 441 restructured coding classes.
            for mode, frames, mixed in itertools.product(range(3), range(2, 8), range(2)):
                source_classes = []
                for j in range(63):
                    is_rs = mixed and j%3 == 1
                    length = j%3+1
                    parts = [bytes([(frame+j)%256]) if is_rs else f'{(frame+j)%(1<<length):0{length}b}' for frame in range(frames)]
                    source_classes.append(cl(parts, fec=int(is_rs), rate=2 if is_rs else (j*7)%25,
                                             term=j%2, crc=(8, 16, 18)[j%3] if is_rs else j%19,
                                             cat=j%2 if mixed else 0, inter=(0, 1, 3)[(j//3)%3] if is_rs else j%4, order=62-j))
                case([(source_classes, 1)], frames, offset=frames%8, damage=1, it=mode)
            for mode, count_classes in itertools.product(range(3), (10, 32, 63)):
                case([([cl([bytes([(j+frame)%256]) for frame in range(7)], fec=1, rate=1, crc=8,
                           inter=(0, 1, 3)[j%3]) for j in range(count_classes)], 0)],
                     7, it=mode, damage='limit')
            for mode in range(3):
                # Query must reach the final metadata entry and full decode the final CRC.
                for bad_last in (False, True):
                    case([([cl([f'{(j+frame)%8:03b}' for frame in range(7)], rate=24, crc=8, term=1,
                               inter=j%4, bad_crc=6 if bad_last and j==62 else -1)
                            for j in range(63)], 0)], 7, it=mode)
                case([([cl(['']*7, rate=j%25, term=1, crc=j%19, inter=j%4) for j in range(63)], 0)], 7, it=mode)
                optional = [cl([f'{(j+frame)%8:03b}' for frame in range(7)], rate=j%25, crc=5,
                               opt=int(j in (0, 62)), inter=j%4, order=62-j) for j in range(63)]
                for choice in range(1, 5):
                    case([([cl(['101']*7, cat=1)], 0), (optional, 1)], 7, choice, it=mode, header_errors=True)
            # Joined source classes retain RS-chain boundaries after restructuring.
            controls = ((0, 0), (1, 0), (2, 0), (2, 1), (2, 3))
            for frames, k, (mode, switch) in itertools.product(range(2, 8), range(128), controls):
                pattern = (frames+k)%4
                members = []
                for j in range(3):
                    empty = pattern == j
                    fragments = [b'' if empty else bytes([(frame+j+1)%256]) for frame in range(frames)]
                    members.append(cl(fragments, fec=1 if j==2 else 2, rate=k, cat=1,
                                      crc=5 if empty else (8, 16, 18)[j], inter=switch))
                case([([cl(['101' if j%2 else '010' for j in range(frames)], crc=5, inter=2),
                         *members, cl(['0110101' if j%2 else '1001010' for j in range(frames)],
                                      rate=24, crc=18, term=1, cat=1, inter=3)], 0)],
                     frames, it=mode, offset=(frames+k)%8, damage='limit')
            for mode, switch in controls:
                for bad in range(3):
                    case([([cl([bytes([frame+j]) for frame in range(3)], fec=1 if j==2 else 2,
                               rate=1, cat=1, crc=(8, 16, 18)[j], inter=switch, bad_crc=0 if j==bad else -1)
                            for j in range(3)], 0)], 3, it=mode, damage=1)
                case([([cl([b'first']*3, fec=1, rate=1, cat=1, inter=switch), cl(['101']*3, inter=2),
                         cl([b'R']*3, fec=2, rate=1, cat=1, crc=8, inter=switch),
                         cl([b'S']*3, fec=1, rate=1, cat=1, crc=16, inter=switch)], 0)], 3, it=mode, bad_group=1)
                for length in (0, 1, 82, 83, 84, 252, 253, 254):
                    case([([cl([rng.randbytes(length) for _ in range(3)], fec=2, rate=1, cat=1, crc=16, inter=switch),
                             cl([b'R']*3, fec=1, rate=1, cat=1, crc=8, inter=switch)], 0)], 3, it=mode, damage=1)
                for choice in range(4):
                    case([([cl([b'last']*3, fec=1, rate=8, cat=1, crc=16, inter=switch, order=1),
                             cl([b'A']*3, fec=2, rate=8, cat=1, crc=8, inter=switch, order=2, opt=1),
                             cl([b'B']*3, fec=2, rate=8, cat=1, crc=18, inter=switch, order=0, opt=1)], 1)],
                         3, choice, it=mode, offset=7, damage='limit', header_errors=True)
                for empty in (False, True):
                    case([([cl([b'' if empty or j%5==0 else bytes([(frame+j)%256]) for frame in range(7)],
                               fec=1 if j==62 else 2, cat=1, rate=3, crc=(8, 16, 18)[j%3], inter=switch)
                            for j in range(63)], 0)], 7, it=mode, damage='limit')
                # Later SRCPC parity can recover the earlier unprotected joined class.
                case([([cl(['1010', '0101'], rate=0, cat=1, inter=3),
                         cl([b'R']*2, fec=2, rate=1, cat=1, crc=8, inter=switch),
                         cl([b'S']*2, fec=1, rate=1, cat=1, crc=16, inter=switch),
                         cl(['1', '0'], rate=24, term=1, cat=1, inter=2)], 0)],
                     2, it=mode, flips=(1,), damage=1, recover=True)
            for mode in range(3):
                # Large independent SRCPC expansion coexists with a joined RS chain.
                source_classes = [cl([f'{(j+frame)%8:03b}' for frame in range(7)], rate=j%25,
                                     crc=j%19, term=j%2, inter=j%4) for j in range(61)]
                source_classes += [cl([bytes([frame+j]) for frame in range(7)], fec=2 if j==0 else 1,
                                      rate=1, cat=1, crc=8 if j==0 else 16, inter=1) for j in range(2)]
                case([(source_classes, 0)], 7, it=mode, damage=1)
                for a_cat, b_cat in ((0, 0), (0, 1), (1, 0)):
                    case([([cl([b'R']*2, fec=2, rate=1, cat=a_cat),
                             cl([b'S']*2, fec=1, rate=1, cat=b_cat)], 0)], 2, it=mode)
            for first_switch, last_switch in itertools.product((0, 1, 3), repeat=2):
                if first_switch != last_switch:
                    case([([cl([b'R']*2, fec=2, rate=1, cat=1, inter=first_switch),
                             cl([b'S']*2, fec=1, rate=1, cat=1, inter=last_switch)], 0)], 2, it=2)
            for frames, cat, crc, (mode, switch) in itertools.product(range(2, 8), range(2), range(19), ((0, 0), (2, 0), (2, 3))):
                case([([cl(['101']*frames, cat=1, rate=24, crc=5, term=1, inter=2),
                         cl([bytes([j+1]) for j in range(frames)], fec=1, rate=0, cat=cat, crc=crc, inter=switch)], 0)],
                     frames, it=mode, offset=frames%8)
            for mode, switch in ((0, 0), (1, 0), (2, 0), (2, 1), (2, 3)):
                for frames, pair in itertools.product((2, 7), ((1, 7), (3, 5), (4, 4), (9, 15), (3, 3))):
                    case([([cl([b'A']*frames, fec=2, rate=0, cat=1, crc=pair[0], inter=switch),
                             cl([b'B']*frames, fec=1, rate=0, cat=1, crc=pair[1], inter=switch)], 0)], frames, it=mode)
                for choice in range(2):
                    case([([cl([b'A']*3, fec=2, rate=0, cat=1, crc=3, opt=1, inter=switch),
                             cl([b'B']*3, fec=1, rate=0, cat=1, crc=5, inter=switch)], 0)], 3, choice, it=mode)
            for mode, switch, cat in itertools.product((0, 2), (0, 3), range(2)):
                case([([cl([b'R']*7, fec=1, rate=0, crc=5, cat=cat, bad_crc=0 if cat else 6, inter=switch)], 0)], 7, it=mode)
            for mode, switch in ((1, 0), (2, 1)):
                case([([cl([b'R']*3, fec=1, rate=0, crc=5, inter=switch)], 0)], 3, it=mode)
            for k, (mode, switch) in itertools.product(range(1, 128), ((0, 0), (1, 0), (2, 0), (2, 1), (2, 3))):
                frames = 2+k%6
                a_crc, b_crc = ((1, 7), (3, 5), (9, 15), (11, 13))[k%4]
                case([([cl([bytes([j]) for j in range(frames)], fec=2, rate=k, cat=1, crc=a_crc, inter=switch),
                         cl([bytes([j+1]) for j in range(frames)], fec=1, rate=k, cat=1, crc=b_crc, inter=switch)], 0)],
                     frames, it=mode, offset=k%8, damage='limit')
            for mode, switch in ((0, 0), (1, 0), (2, 0), (2, 1), (2, 3)):
                for bad in range(2):
                    case([([cl([b'A']*7, fec=2, rate=1, cat=1, crc=3, inter=switch, bad_crc=0 if bad==0 else -1),
                             cl([b'B']*7, fec=1, rate=1, cat=1, crc=5, inter=switch, bad_crc=0 if bad==1 else -1)], 0)],
                         7, it=mode, damage=1)
            # Noninterleaved concatenation reuses the same partial-symbol
            # planner for joined and independent source-class copies.
            for frames, cat, k, crc in itertools.product(range(2, 8), range(2), (1, 8, 127), range(1, 8)):
                case([([cl([bytes([j+1]) for j in range(frames)], fec=1, rate=k,
                             crc=crc, cat=cat)], 0)], frames, offset=frames%8, damage='limit')
            for frames, bad in itertools.product((2, 7), range(2)):
                case([([cl([b'A']*frames, fec=2, rate=1, cat=1, crc=3, bad_crc=0 if bad==0 else -1),
                         cl([b'B']*frames, fec=1, rate=1, cat=1, crc=6, bad_crc=0 if bad==1 else -1)], 0)],
                     frames, damage=1)
        result = subprocess.run([str(args.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP concatenation oracle: {count} vectors, 2..7 source frames, modes 0/1/2, joined/independent CRC/FEC and byte-padded source output')


if __name__ == '__main__':
    main()
