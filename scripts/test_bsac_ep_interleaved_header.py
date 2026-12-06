#!/usr/bin/env python3
"""EP header deinterleaving + FEC/CRC, with an independent forward matrix."""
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
from test_bsac_ep_interleave import interleave
from test_bsac_ep_interleave_rs import interleave_rs


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT/'build/bsac_ep_interleaved_header_cases')
    a = p.parse_args();rng = random.Random(14496320021210);count = 0
    with tempfile.TemporaryDirectory(prefix='sauti-ep-dispersed-header-') as name:
        path = Path(name)/'vectors.bin'
        with path.open('wb') as f:
            def case(sets, choice=0, it=1, offset=0, stuffing=1, payload='101001101',
                     error_pred=False, error_attr=False, bad_crc=False, invalid_choice=False,
                     trim=0, expected_status=None, stuff_override=None, **options):
                nonlocal count
                config, cbits, _ = config_encode(sets, offset=7-offset, it=it, stuffing=stuffing, **options)
                total = sum(1 << sum(c.get('opt', 0) for c in cls) for cls, _ in sets)
                if total == 65536:
                    source = 0;selected = [(j, c) for j, c in enumerate(sets[0][0]) if not(choice >> j & 1)]
                elif invalid_choice:
                    source = 0;selected = []
                else:
                    source, selected = expanded(sets)[choice]
                first = sum(len(cls) for cls, _ in sets[:source])
                bad_order = any(reordered and sorted(c.get('order', j) for j, c in enumerate(cls)) != list(range(len(cls))) for cls, reordered in sets)
                if sets[source][1] and not bad_order:
                    order = [c.get('order', j) for j, c in enumerate(sets[source][0])]
                    selected = sorted(selected, key=lambda row: order.index(row[0]-first))
                attrs = '';rows = []
                for index, c in selected:
                    le = c.get('le', 0);lb = c.get('lb', 0)
                    length = c.get('vlength', 0) if le else c.get('length', 64)
                    rate = (RS_RATES if c.get('fec', 0) else RATES)[c.get('vrate', 0)] if c.get('re', 0) else c.get('rate', 0)
                    crc = DYNAMIC_CRCS[c.get('vcrc', 0)] if c.get('ce', 0) else CRCS[c.get('crc', 0)]
                    if le and lb:
                        attrs += f'{length:0{lb}b}'
                    if c.get('re', 0):
                        attrs += f'{c.get("vrate", 0):03b}'
                    if c.get('ce', 0):
                        attrs += f'{c.get("vcrc", 0):03b}'
                    rows.append((index, length, int(le and not lb), rate, crc, c.get('fec', 0)))
                pred = protected(choice, (total-1).bit_length())
                width = len(attrs)+(3 if stuffing else 0)
                attr_len = len(protected_header(0, width, options.get('header', 0), options.get('hr', 0), options.get('hc', 0)))
                pad = (-(len(pred)+attr_len+len(payload)))%8
                if stuffing:
                    stuff = pad if stuff_override is None else stuff_override
                    attrs += f'{stuff:03b}';payload += '1'*pad
                else:
                    stuff = 0;payload += '0'*pad
                attrib = protected_header(int(attrs, 2) if attrs else 0, width, options.get('header', 0), options.get('hr', 0), options.get('hc', 0), bad_crc)
                changed = 0
                if error_pred and pred:
                    pred = pred[:-1]+str(1-int(pred[-1]));changed += 1
                if error_attr and attrib:
                    attrib = attrib[:-1]+str(1-int(attrib[-1]));changed += 1
                wire = interleave(attrib, payload, len(attrib) if width <= 16 and attrib else 28)
                wire = interleave(pred, wire, len(pred) if pred else 1)
                if trim:
                    wire = wire[:-trim]
                assert len(wire)%8 == 0
                status = 1
                if bad_order:
                    status = -1
                elif invalid_choice or bad_crc or trim or len(payload)<stuff or any(row[2] for row in rows[:-1]):
                    status = 0
                elif it == 0:
                    status = -2
                for j, row in enumerate(rows):
                    if row[5] and row[1]%8 and not row[2]:
                        status = 0
                    if row[5] == 2 and (j+1 == len(rows) or not rows[j+1][5] or row[3] != rows[j+1][3]):
                        status = 0
                if expected_status is not None:
                    status = expected_status
                if status != 1:
                    rows = [];payload = ''
                data_bits = '10100101'[:offset]+wire+'11001';data = bytes(int((data_bits+'0'*7)[i:i+8], 2) for i in range(0, len(data_bits), 8))
                body = bytes(int((payload+'0'*7)[i:i+8], 2) for i in range(0, len(payload), 8))
                values = (len(config), cbits, 7-offset, len(data), len(data_bits), offset,
                          status & 0xffffffff, total, choice, source, len(rows), stuff, changed,
                          offset+len(wire), len(wire)<=8192, len(wire), len(pred)+len(attrib), len(payload), len(body))
                f.write(struct.pack('>19I', *values));f.write(config);f.write(data)
                for row in rows:
                    f.write(struct.pack('>6I', *row))
                f.write(body);count += 1
            for it, offset, stuffing in itertools.product((1, 2), range(8), range(2)):
                case([([dict(length=7)], 0)], it=it, offset=offset, stuffing=stuffing)
                case([([], 0)], it=it, offset=offset, stuffing=stuffing, payload='')
                case([([dict(le=1, lb=0)], 0)], it=it, offset=offset, stuffing=stuffing)
            for rate, crc, it in itertools.product(range(25), range(19), (1, 2)):
                case([([dict(le=1, lb=15, vlength=71)], 0)], it=it, header=1, hr=rate, hc=crc, offset=(rate+crc)%8)
            for width in range(17):
                cls = [] if not width else [dict(le=1, lb=min(width, 15), vlength=1)]
                if width == 16:
                    cls.append(dict(le=1, lb=1, vlength=1))
                for it in (1, 2):
                    case([(cls, 0), (cls, 0)], choice=1, it=it, stuffing=0, error_pred=True, error_attr=True)
            for choice in range(4):
                case([([dict(le=1, lb=15, vlength=123, opt=1, order=1),
                         dict(re=1, vrate=7, opt=1, order=2), dict(ce=1, vcrc=7, order=0)], 1)], choice, it=2)
            for count_optional in range(1, 17):
                for it, choice in itertools.product((1, 2), (0, (1 << count_optional)-1)):
                    case([([dict(opt=1) for _ in range(count_optional)], 0)], choice, it=it,
                         error_pred=True, error_attr=True)
            for choice in (0, 1, 2, 32767, 65535):
                case([([dict(opt=1, re=1, vrate=j%8) for j in range(16)], 0)], choice, it=2)
            for choice in range(3):
                case([([dict(le=1, lb=15, vlength=31)], 0), ([dict(length=64, fec=1)], 0),
                      ([dict(length=16, re=1, vrate=1, fec=2), dict(length=8, rate=1, fec=1)], 0)], choice, it=2, error_pred=True)
            for crc in (1, 5, 8, 16, 17, 18):
                case([([dict(le=1, lb=15, vlength=5)], 0)], header=1, hr=24, hc=crc, error_attr=True)
                case([([dict(le=1, lb=15, vlength=5)], 0)], header=1, hr=24, hc=crc, bad_crc=True)
            case([([dict(le=1, lb=15, vlength=5)], 0)], bad_crc=True)
            for it in (1, 2):
                case([([dict(le=1, lb=15, vlength=32767, re=1, vrate=7, ce=1, vcrc=7)]*63, 0)], it=it, payload='10101'*100)
                # Header Y can itself be an already interleaved class sequence.
                body = interleave('1010101', interleave_rs('1010000101010101', '1010011'), 28)
                case([([dict(length=7), dict(fec=1, length=16), dict(length=7)], 0)], it=it, payload=body)
                case([([dict(le=1, lb=15, vlength=3)], 0)], it=it, trim=8)
            case([([dict(length=64)], 0)], payload='', stuff_override=7)
            case([([], 0), ([], 0), ([], 0)], choice=3, invalid_choice=True)
            case([([dict(fec=2, length=8)], 0)])
            case([([dict(fec=1, length=7)], 0)])
            case([([dict(le=1, lb=0), dict(length=64)], 0)])
            case([([dict(order=0), dict(order=0)], 1)])
            case([([dict(length=8)], 0)], it=0)
        result = subprocess.run([str(a.native.resolve()), str(path)], capture_output=True, timeout=180)
        assert result.returncode == 0, result.stdout.decode(errors='replace')+result.stderr.decode(errors='replace')
        print(result.stdout.decode().strip())
        print(f'EP dispersed header oracle: {count} vectors, modes 1/2, block/SRCPC, CRC, optional/reordered sets and preserved body')


if __name__ == '__main__':
    main()
