#!/usr/bin/env python3
"""Synthetic EP header interpretation oracle (ISO 14496-3, Cor.1:2002).

Materializes small optional-set expansions independently of the C selector;
encodes selection/attributes separately using Python polynomial division.
Not an external EP encoder or protected-PCM conformance test.
"""
import argparse
import itertools
from pathlib import Path
import random
import struct
import subprocess
import tempfile
from test_bsac_vm import ROOT
from test_bsac_ep_config import encode as config_encode
from test_bsac_ep_header import CODES, encode as cyclic_encode
from test_bsac_ep_srcpc import encode as srcpc_encode
from test_bsac_ep_crc import remainder

RATES = (0, 3, 4, 6, 8, 12, 16, 24)
RS_RATES = (0, 1, 2, 4, 8, 16, 32, 64)
CRCS = (*range(17), 24, 32)
DYNAMIC_CRCS = (0, 6, 8, 10, 12, 14, 16, 32)


def protected(value, bits):
    if bits == 0:
        return ''
    if bits == 1:
        return ('000', '111')[value]
    if bits == 2:
        return ('000000', '010011', '101100', '111111')[value]
    for low, high, exponents, _, _ in CODES:
        if low <= bits <= high:
            polynomial = sum(1 << x for x in exponents)
            n = bits + max(exponents)
            return f'{cyclic_encode(value, polynomial):0{n}b}'
    raise ValueError(bits)



def protected_header(value, bits, header=0, hr=0, hc=0, bad_crc=False):
    if bits <= 16:
        assert not bad_crc
        return protected(value, bits)
    width = CRCS[hc] if header else 4
    rate = hr if header else 8
    message = f'{value:0{bits}b}'
    if width:
        crc = remainder(value, width) ^ ((1 << width)-1)
        if bad_crc:
            crc ^= 1
        message += f'{crc:0{width}b}'
    else:
        assert not bad_crc
    return srcpc_encode(message, rate, 0, 0, 1)[0]


def expanded(sets):
    result = []; first = 0
    for source, (classes, _) in enumerate(sets):
        options = [i for i, cl in enumerate(classes) if cl.get('opt', 0)]
        # Iterate a Boolean Cartesian product with the first optional class
        # changing fastest, rather than duplicating native index arithmetic.
        for reversed_mask in itertools.product((True, False), repeat=len(options)):
            keep = dict(zip(options, reversed(reversed_mask)))
            selected = [(first + j, cl) for j, cl in enumerate(classes) if keep.get(j, True)]
            result.append((source, selected))
        first += len(classes)
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_frame_header_cases')
    a = p.parse_args(); rng = random.Random(1449632009); count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-ep-frame-header-') as name:
        path = Path(name) / 'vectors.bin'
        with path.open('wb') as f:
            def case(sets, choice=0, offset=0, cfg_offset=0, stuffing=0, stuff_value=0,
                     error_pred=0, error_attr=0, invalid_choice=False, unsupported=False,
                     uncorrectable=None, header_bad_crc=False,
                     **kwargs):
                nonlocal count
                config, cbits, _ = config_encode(sets, offset=cfg_offset, stuffing=stuffing, **kwargs)
                total = sum(1 << sum(cl.get('opt', 0) for cl in cls) for cls, _ in sets)
                pred_bits = (total - 1).bit_length()
                if total > 65536:
                    assert unsupported
                    source, selected = 0, []
                else:
                    # Large boundary cases select without materializing 65536 sets.
                    if total == 65536:
                        assert len(sets) == 1
                        source = 0
                        selected = [(j, cl) for j, cl in enumerate(sets[0][0]) if not (choice >> j & 1)]
                    elif invalid_choice:
                        source, selected = 0, []
                    else:
                        source, selected = expanded(sets)[choice]
                bad_order = any(sorted(cl.get('order', j) for j, cl in enumerate(cls)) != list(range(len(cls)))
                                for cls, reorder in sets if reorder)
                if sets[source][1] and not bad_order:
                    # Independent inverse lookup: stable-sort surviving canonical
                    # classes by their position in the signaled traversal list.
                    first = sum(len(cls) for cls, _ in sets[:source])
                    order = [cl.get('order', j) for j, cl in enumerate(sets[source][0])]
                    selected = sorted(selected, key=lambda row: order.index(row[0] - first))
                attrs = ''; rows = []
                for index, cl in selected:
                    le, re, ce = cl.get('le', 0), cl.get('re', 0), cl.get('ce', 0)
                    lb = cl.get('lb', 0)
                    length = cl.get('vlength', 0) if le else cl.get('length', 64)
                    rate = (RS_RATES if cl.get('fec', 0) else RATES)[cl.get('vrate', 0)] if re else cl.get('rate', 0)
                    crc = DYNAMIC_CRCS[cl.get('vcrc', 0)] if ce else CRCS[cl.get('crc', 0)]
                    if le and lb:
                        attrs += f'{length:0{lb}b}'
                    if re:
                        attrs += f'{cl.get("vrate", 0):03b}'
                    if ce:
                        attrs += f'{cl.get("vcrc", 0):03b}'
                    rows.append((index, length, int(le and not lb), rate, crc, cl.get('fec', 0)))
                if stuffing:
                    attrs += f'{stuff_value:03b}'
                status = 1
                if bad_order:
                    status = -1
                elif invalid_choice or uncorrectable:
                    status = 0
                elif (unsupported or
                      kwargs.get('it', 0)):
                    status = -2
                elif any(row[2] for row in rows[:-1]):
                    status = 0
                # Independent grouping oracle: collect complete RS groups,
                # then compare all rates within each group as a set.
                groups = []; pending = []; bad_chain = False
                for row in rows:
                    if row[5] == 0:
                        if pending:
                            bad_chain = True;pending = []
                    else:
                        pending.append(row)
                        if row[5] == 1:
                            groups.append(pending);pending = []
                bad_chain |= bool(pending) or any(len({row[3] for row in group}) != 1 for group in groups)
                unaligned = any(row[5] and not row[2] and row[1] % 8 for row in rows)
                if status == 1 and (bad_chain or unaligned):
                    status = 0
                if header_bad_crc and status == 1:
                    status = 0
                if status != 1:
                    rows = []
                pred = protected(choice, pred_bits) if pred_bits <= 16 else ''
                attrib = protected_header(int(attrs, 2) if attrs else 0, len(attrs), kwargs.get('header', 0),
                                          kwargs.get('hr', 0), kwargs.get('hc', 0), header_bad_crc)
                if uncorrectable:
                    width = pred_bits if uncorrectable == 'pred' else len(attrs)
                    valid = [int(protected(message, width), 2) for message in range(1 << width)]
                    radius = next(t for low, high, _, t, _ in CODES if low <= width <= high)
                    n = len(protected(0, width))
                    # Brute-force distance, independent of syndrome search.
                    error = next(word for word in range(1 << n)
                                 if min((word ^ code).bit_count() for code in valid) > radius)
                    if uncorrectable == 'pred':
                        error_pred = error
                    else:
                        error_attr = error
                if error_pred:
                    pred = f'{int(pred, 2) ^ error_pred:0{len(pred)}b}'
                if error_attr:
                    attrib = f'{int(attrib, 2) ^ error_attr:0{len(attrib)}b}'
                prefix = '10100101'[:offset]; wire = prefix + pred + attrib
                end = len(wire); wire += '10110'  # payload is ignored
                bits = len(wire); wire += '0' * (-bits % 8)
                data = bytes(int(wire[i:i+8], 2) for i in range(0, len(wire), 8))
                values = (len(config), cbits, cfg_offset, len(data), bits, offset, status & 0xffffffff,
                          total, choice, source, len(rows), stuff_value if stuffing else 0,
                          error_pred.bit_count() + error_attr.bit_count(), end, status == 1)
                f.write(struct.pack('>15I', *values));f.write(config);f.write(data)
                for row in rows:
                    f.write(struct.pack('>6I', *row))
                count += 1

            # Explicit corrected ISO example: ABCDE, BCDE, ABDE, BDE,
            # ABCD, BCD, ABD, BD, FG, G. Each retained class has a unique length.
            example = [([dict(opt=j % 2 == 0, length=j + 1) for j in range(5)], 0),
                       ([dict(opt=1, length=6), dict(length=7)], 0)]
            literal = ([0, 1, 2, 3, 4], [1, 2, 3, 4], [0, 1, 3, 4], [1, 3, 4],
                       [0, 1, 2, 3], [1, 2, 3], [0, 1, 3], [1, 3], [5, 6], [6])
            assert [list(index for index, _ in active) for _, active in expanded(example)] == list(literal)
            for choice in range(10):
                for offset in range(8):
                    case(example, choice, offset, cfg_offset=7-offset)
            for classes in ([], [dict(length=0)], [dict(length=65535, rate=24, crc=18)]):
                case([(classes, 0)])
            # Every short attribute length and all selector mappings.
            for lb in range(1, 16):
                for value in (0, (1 << lb) - 1, rng.getrandbits(lb)):
                    for offset in range(8):
                        case([([dict(le=1, lb=lb, vlength=value)], 0)], offset=offset)
                        case([([dict(le=1, lb=lb, vlength=value)], 0)], offset=offset, error_attr=1)
            for rate, crc in itertools.product(range(8), repeat=2):
                for offset in (0, 7):
                    case([([dict(re=1, ce=1, vrate=rate, vcrc=crc)], 0)], offset=offset,
                         stuffing=1, stuff_value=(rate+crc) % 8, error_attr=3)
            for crc in range(19):
                case([([dict(crc=crc)], 0)])
            # Zero-width until-end is retained, never silently resolved to empty.
            case([([dict(le=1, lb=0, re=1, vrate=7)], 0)])
            case([([dict(le=1, lb=0), dict(length=7)], 0)])
            for choice in (0, 1):
                case([([dict(le=1, lb=0), dict(length=7, opt=1)], 0)], choice)
            for n in (2, 3, 4, 5, 8, 9, 16, 17, 128, 255):
                sets = [([dict(length=j)], 0) for j in range(n)]
                for choice in (0, n-1):
                    case(sets, choice, error_pred=1)
                if n & (n-1):
                    case(sets, n, invalid_choice=True)
            for choice in (0, 65534, 65535):
                case([([dict(opt=1, length=j+1) for j in range(16)], 0)], choice)
            case([([dict(opt=1) for _ in range(17)], 0)], unsupported=True)
            case([([dict(opt=1) for _ in range(16)], 0), ([], 0)], unsupported=True)
            for it in (1, 2):
                case([([dict()], 0)], it=it)
            case([([dict()], 1)])
            for fec in (1, 2):
                case([([dict(fec=fec, rate=7)], 0)])
            for offset in range(8):
                case([([dict(length=j)], 0) for j in range(8)], offset=offset, uncorrectable='pred')
                case([([dict(le=1, lb=5, vlength=7)], 0)], offset=offset, uncorrectable='attrib')
            for choice in (0, 1):
                case([([dict(fec=1, opt=1), dict(length=7)], 0)], choice)
                case([([dict(length=7)], 0), ([dict(length=9)], 1)], choice)
            case([([dict(length=j) for j in range(63)], 0)])
            case([([dict(length=j) for j in range(63)], 0) for _ in range(255)], 254)
            # Extended-header flag still uses basic FEC for <=16-bit fields.
            case([([dict(le=1, lb=15, vlength=12345)], 0)], header=1, hr=24, hc=18)
            case([([dict(le=1, lb=15), dict(re=1)], 0)], header=1, hr=0, hc=0)
            # A non-self-inverse permutation distinguishes direct traversal
            # from inverse/destination mapping; fields have different widths.
            traversal = [2, 0, 3, 1]
            reordered = [dict(le=1, lb=j+1, vlength=(1 << j)+1 if j else 1,
                              opt=j in (0, 2), order=traversal[j]) for j in range(4)]
            canonical = expanded([(reordered, 1)])
            wanted_order = ([2, 0, 3, 1], [2, 3, 1], [0, 3, 1], [3, 1])
            for choice, (_, active) in enumerate(canonical):
                order = sorted((index for index, _ in active), key=traversal.index)
                assert order == wanted_order[choice]
                for offset in range(8):
                    case([(reordered, 1)], choice, offset=offset, cfg_offset=7-offset,
                         error_pred=1, error_attr=1)
            # Exhaust all permutations of five distinct dynamic class lengths.
            for permutation in itertools.permutations(range(5)):
                cls = [dict(le=1, lb=3, vlength=j+1, order=permutation[j]) for j in range(5)]
                case([(cls, 1)], offset=sum(permutation[::2]) % 8)
            for choice in range(1, 5):
                case([([dict(length=1), dict(length=2)], 0), (reordered, 1)], choice,
                     error_pred=1, error_attr=1)
            for choice in (0, 65534, 65535):
                case([([dict(opt=1, length=j+1, order=15-j) for j in range(16)], 1)], choice)
            # until-end is about the final PROCESSED class, not canonical index.
            case([([dict(le=1, lb=0, order=1), dict(length=7, order=0)], 1)])
            case([([dict(length=7, order=1), dict(le=1, lb=0, order=0)], 1)])
            for choice in (0, 1):
                case([([dict(le=1, lb=0, order=1), dict(length=7, order=0),
                         dict(opt=1, length=9, order=2)], 1)], choice)
            for cls in ([dict(order=0), dict(order=0)],
                        [dict(order=2), dict(order=0)], [dict(order=63)]):
                for offset in (0, 7):
                    case([(cls, 1)], offset=offset)
            for last in (61, 63):
                cls = [dict(order=j) for j in range(63)];cls[-1]['order'] = last
                case([(cls, 1)])
            # Invalid mapping is rejected even in an unselected source set.
            case([([dict()], 0), ([dict(order=1)], 1)], choice=0)
            case([([dict(order=j) for j in range(63)], 1)])
            case([([dict(order=62-j, length=j) for j in range(63)], 1)])
            case([([dict(order=0), dict(order=0, opt=1)], 1)], choice=1)
            # All extended header rates and static CRC widths. 14+3=17 bits
            # crosses the basic/SRCPC boundary and exercises nonbyte CRC positions.
            long_class = dict(le=1, lb=14, vlength=1234, re=1, vrate=7)
            assert len(protected_header(0, 17)) == 50
            for rate, crc in itertools.product(range(25), range(19)):
                case([([long_class], 0)], header=1, hr=rate, hc=crc, offset=(rate+crc) % 8)
            for crc in range(19):
                case([([long_class], 0)], header=1, hr=24, hc=crc, error_attr=1)
                if crc:
                    case([([long_class], 0)], header=1, hr=24, hc=crc, header_bad_crc=True)
            case([([long_class], 0)], header_bad_crc=True)
            case([([long_class], 0)], error_attr=1)
            # Values beyond a 32-bit accumulator, all flags, 63-class maximum.
            for n in (2, 3, 8, 63):
                cls = [dict(le=1, lb=15, vlength=(j*31+17) % 32768, re=1,
                            vrate=j%8, ce=1, vcrc=(j+3)%8, order=n-1-j) for j in range(n)]
                case([(cls, 1)], header=1, hr=24, hc=18, stuffing=1, error_attr=1, offset=7)
                case([(cls, 1)], header=1, hr=24, hc=18, stuffing=1, header_bad_crc=True)
            for choice in range(4):
                cls = [dict(long_class, opt=1), dict(long_class, opt=1), dict(re=1, vrate=4)]
                case([(cls, 0)], choice, stuffing=1, header=1, hr=24, hc=16, error_pred=1)
            # RS static capability is a count, not a SRCPC rate index.
            for capability in range(128):
                case([([dict(fec=1, rate=capability, length=8)], 0)])
                case([([dict(fec=2, rate=capability), dict(fec=1, rate=capability)], 0)])
            for length in range(256):
                case([([dict(fec=1, rate=1, length=length)], 0)])
            for length in (32760, 32767):
                case([([dict(fec=1, le=1, lb=15, vlength=length)], 0)], error_attr=1)
            for length in (65528, 65535):
                case([([dict(fec=1, rate=127, length=length)], 0)])
            for selector, crc in itertools.product(range(8), repeat=2):
                for offset in (0, 7):
                    for length in (0, 8, 248):
                        case([([dict(fec=1, re=1, vrate=selector, ce=1, vcrc=crc,
                                     le=1, lb=8, vlength=length)], 0)], offset=offset, error_attr=3)
            for rs, srcpc in itertools.product(range(8), repeat=2):
                case([([dict(fec=1, re=1, vrate=rs), dict(re=1, vrate=srcpc)], 0)])
                case([([dict(fec=2, re=1, vrate=rs), dict(fec=1, rate=RS_RATES[srcpc])], 0)])
            case([([dict(fec=2, rate=4), dict(fec=2, re=1, vrate=3), dict(fec=1, rate=4)], 0)])
            case([([dict(fec=2, rate=4), dict(fec=2, rate=4), dict(fec=1, rate=5)], 0)])
            case([([dict(fec=2), dict(), dict(fec=1)], 0)])
            case([([dict(fec=1), dict(fec=2)], 0)])
            case([([dict(fec=1), dict(fec=1), dict(), dict(fec=2), dict(fec=1)], 0)])
            # Reordering determines which RS classes are adjacent in the frame.
            case([([dict(fec=1, rate=4, order=1), dict(fec=2, rate=4, order=0), dict(order=2)], 1)])
            case([([dict(fec=1, rate=4), dict(fec=2, rate=4), dict()], 0)])
            for choice in (0, 1):
                case([([dict(fec=2, rate=4), dict(fec=1, opt=1, rate=4), dict(fec=1, rate=4)], 0)], choice)
                case([([dict(fec=2, rate=4), dict(opt=1), dict(fec=1, rate=4)], 0)], choice)
                case([([dict(fec=1), dict(fec=2, opt=1)], 0)], choice)
            for fec in (1, 2):
                case([([dict(fec=fec, le=1, lb=0)], 0)])
            for crc in range(19):
                case([([dict(fec=1, crc=crc)], 0)])
            # Each RS class must be aligned; an aligned total is insufficient.
            case([([dict(fec=2, length=1), dict(fec=1, length=7)], 0)])
            for choice in (0, 1):
                case([([dict(fec=1, opt=1, re=1, vrate=7), dict(re=1, vrate=3)], 0)], choice,
                     error_pred=1, error_attr=1)
            # Build RS groups in processing order, then scatter them into
            # configuration order. This independently exercises mixed groups.
            for _ in range(200):
                processing = []
                for _ in range(rng.randrange(1, 4)):
                    selector = rng.randrange(8);size = rng.randrange(1, 4)
                    for part in range(size):
                        processing.append(dict(fec=1 if part == size-1 else 2,
                                               re=rng.randrange(2), vrate=selector, rate=RS_RATES[selector],
                                               length=8*rng.randrange(256), crc=rng.randrange(19)))
                    if rng.randrange(2):
                        processing.append(dict(length=rng.randrange(64), rate=rng.randrange(25)))
                order = list(range(len(processing)));rng.shuffle(order)
                canonical = [None] * len(processing)
                for target, cl in zip(order, processing):
                    canonical[target] = cl
                for j, cl in enumerate(canonical):
                    cl['order'] = order[j]
                case([(canonical, 1)], offset=rng.randrange(8), stuffing=rng.randrange(2),
                     stuff_value=rng.randrange(8))
            for _ in range(500):
                sets = []
                for _ in range(rng.randrange(1, 5)):
                    classes = []
                    for _ in range(rng.randrange(5)):
                        lb = rng.randrange(1, 10)
                        classes.append(dict(le=rng.randrange(2), re=rng.randrange(2), ce=rng.randrange(2),
                                            lb=lb, length=rng.randrange(65536), vlength=rng.randrange(1 << lb),
                                            rate=rng.randrange(25), crc=rng.randrange(19), opt=rng.randrange(2),
                                            vrate=rng.randrange(8), vcrc=rng.randrange(8)))
                    order = list(range(len(classes)));rng.shuffle(order)
                    for j, cl in enumerate(classes):
                        cl['order'] = order[j]
                    sets.append((classes, rng.randrange(2)))
                options = expanded(sets)
                case(sets, rng.randrange(len(options)), offset=rng.randrange(8),
                     stuffing=rng.randrange(2), stuff_value=rng.randrange(8))
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=120)
        assert result.returncode == 0, result.stdout.decode(errors='replace') + result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP interpretation oracle: {count} vectors, corrected optional-class order, permutations, SRCPC/RS rates and chains, block/SRCPC headers')


if __name__ == '__main__':
    main()
