#!/usr/bin/env python3
"""Differential EP configuration syntax tests, not protected audio conformance."""
import argparse
from pathlib import Path
import random
import subprocess
import tempfile
from test_bsac_vm import ROOT


def encode(sets, it=0, stuffing=0, frames=1, header=0, hr=0, hc=0, rs=0, offset=0):
    bits = '10100101'[:offset]
    def put(v, n):
        nonlocal bits
        assert 0 <= v < 1 << n
        bits += f'{v:0{n}b}'
    put(len(sets), 8);put(it, 2);put(stuffing, 3);put(frames, 3)
    lines = []
    total = 0
    for classes, reordered in sets:
        put(len(classes), 6)
        lines.append(f'S {len(classes)} {reordered}')
        values = []
        for j, k in enumerate(classes):
            le, re, ce = k.get('le', 0), k.get('re', 0), k.get('ce', 0)
            cat = k.get('cat', 0) if frames != 1 else 0
            fec = k.get('fec', 0);term = k.get('term', 0) if fec == 0 else 0
            inter = k.get('inter', 0) if it == 2 else 0
            opt = k.get('opt', 0);lb = k.get('lb', 0) if le else 0;length = k.get('length', 64) if not le else 0
            rate = k.get('rate', 0) if not re else 0;crc = k.get('crc', 0) if not ce else 0
            put(le, 1);put(re, 1);put(ce, 1)
            if frames != 1:put(cat, 1)
            put(fec, 2)
            if fec == 0:put(term, 1)
            if it == 2:put(inter, 2)
            put(opt, 1);put(lb if le else length, 4 if le else 16)
            if not re:put(rate, 7 if fec else 5)
            if not ce:put(crc, 5)
            values.append([le, re, ce, cat, fec, term, inter, opt, lb, length, rate, crc, k.get('order', j) if reordered else j])
        put(reordered, 1)
        if reordered:
            for k in values:put(k[-1], 6)
        lines.extend('C ' + ' '.join(map(str, k)) for k in values)
        total += len(classes)
    put(header, 1)
    if header:put(hr, 5);put(hc, 5)
    put(rs, 7)
    end = len(bits)
    expected = f'{end} {len(sets)} {it} {stuffing} {frames} {header} {hr if header else 0} {hc if header else 0} {rs} {total}\n' + ''.join(line + '\n' for line in lines)
    bits += '0' * (-len(bits) % 8)
    return bytes(int(bits[i:i+8], 2) for i in range(0, len(bits), 8)), end, expected


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_ep_config_cases')
    p.add_argument('--reference', type=Path, default=ROOT / 'build/bsac-reference/bsac_ep_config_ref')
    a = p.parse_args();rng = random.Random(22032001);count = rejected = checked = 0

    def run(command):
        r = subprocess.run([str(x) for x in command], capture_output=True, timeout=120)
        assert r.returncode == 0, f'{command}: {r.stdout.decode(errors="replace")} {r.stderr.decode(errors="replace")}'
        return r.stdout.decode()

    with tempfile.TemporaryDirectory(prefix='sauti-ep-config-') as name:
        path = Path(name) / 'config.bin'
        def check(sets, exhaustive=False, **kwargs):
            nonlocal count, checked
            data, bits, expected = encode(sets, **kwargs);path.write_bytes(data)
            command = [a.native.resolve(), path, bits, kwargs.get('offset', 0)]
            if exhaustive:command += ['check']
            assert run(command) == expected
            assert run([a.reference.resolve(), path, bits, kwargs.get('offset', 0)]) == expected
            count += 1
            if exhaustive:checked += bits - kwargs.get('offset', 0)

        for offset in range(8):
            for fec in range(3):
                for escapes in range(8):
                    cl = dict(le=escapes & 1, re=escapes >> 1 & 1, ce=escapes >> 2,
                              fec=fec, term=1, inter=1, opt=1, cat=1, lb=15,
                              length=65528, rate=24 if fec == 0 else 127, crc=18, order=1)
                    check([([cl, dict(fec=1, rate=127, crc=17, order=0)], 1)], exhaustive=True,
                          it=offset % 3, frames=1 if offset % 2 else 7, header=1,
                          hr=24, hc=18, rs=127, stuffing=offset % 2, offset=offset)
        for case in range(160):
            sets = []
            for _ in range(rng.randrange(9)):
                n = rng.randrange(9);order = list(range(n));rng.shuffle(order)
                classes = []
                for j in range(n):
                    fec = rng.randrange(3)
                    classes.append(dict(le=rng.randrange(2), re=rng.randrange(2), ce=rng.randrange(2),
                                        cat=rng.randrange(2), fec=fec, term=rng.randrange(2),
                                        inter=rng.choice((0, 1, 3) if fec else (0, 1, 2, 3)), opt=rng.randrange(2),
                                        lb=rng.randrange(16), length=rng.randrange(8192) * 8,
                                        rate=rng.randrange(128 if fec else 25), crc=rng.randrange(19), order=order[j]))
                sets.append((classes, rng.randrange(2)))
            check(sets, exhaustive=case < 8, it=rng.randrange(3), frames=rng.randrange(1, 8),
                  stuffing=rng.randrange(2), header=rng.randrange(2), hr=rng.randrange(25),
                  hc=rng.randrange(19), rs=rng.randrange(128), offset=case % 8)
        check([], exhaustive=True, header=1, hr=24, hc=18, rs=127, offset=7)
        check([([], 1)], exhaustive=True, offset=3)
        check([([dict(length=65535, rate=24, crc=18)] * 63, 0)] * 255, rs=127, offset=7)
        for bad in (dict(it=3), dict(stuffing=2), dict(stuffing=7), dict(frames=0),
                    dict(header=1, hr=25), dict(header=1, hc=19)):
            data, bits, _ = encode([([{}], 0)], **bad);path.write_bytes(data)
            assert run([a.native.resolve(), path, bits, 0]) == 'REJECT\n';rejected += 1
        for cl, it in ((dict(fec=3), 0), (dict(fec=0, rate=25), 0), (dict(crc=19), 0),
                       (dict(fec=1, inter=2), 2), (dict(fec=2, inter=2), 2)):
            data, bits, _ = encode([([cl], 0)], it=it);path.write_bytes(data)
            assert run([a.native.resolve(), path, bits, 0]) == 'REJECT\n';rejected += 1
        print(f'EP config: {count} ISO/Python/native agreements, {checked} atomic bit truncations, {rejected} reserved-field rejections')


if __name__ == '__main__':
    main()
