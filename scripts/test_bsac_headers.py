#!/usr/bin/env python3
"""Compare native BSAC side information with an independently instrumented VM.
No external source is edited: the oracle linker wraps sam_GetBits and observes
only reads up to the arithmetic payload. Input media remain outside the repo.
"""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('vm', ROOT / 'tools/bsac_vm_dump_aus.py')
VM = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VM)


def reference_vectors(text, channels):
    lines = iter(text.splitlines())
    rows = []
    for first in lines:
        if first != f'FRAME {len(rows)}':
            raise AssertionError('missing or unordered reference frame')
        consumed = 0

        def get(width):
            nonlocal consumed
            bits, value = map(int, next(lines).split())
            if bits != width or not 0 <= value < (1 << width):
                raise AssertionError('unexpected reference field width or value')
            consumed += width
            return value

        row = [get(11), get(4), get(1), get(6), get(2) + 1]
        row += [get(8) for _ in range(channels)]
        row.append(get(5))
        for _ in range(channels):
            row += [get(5), get(3), get(3), get(4)]
        if get(1):
            raise AssertionError('reserved ICS bit')
        sequence, shape = get(2), get(1)
        short = sequence == 2
        row += [sequence, shape, get(4 if short else 6)]
        groups = [1]
        if short:
            for _ in range(7):
                if get(1):
                    groups[-1] += 1
                else:
                    groups.append(1)
        row += [len(groups)] + groups
        pns = get(1)
        row += [pns, get(6) if pns else 63, get(2) if channels == 2 else 0]
        for _ in range(channels):
            present = get(1)
            row.append(present)
            if present:
                for _ in range(8 if short else 1):
                    count = get(1 if short else 2)
                    row.append(count)
                    resolution = get(1) + 3 if count else 0
                    for _ in range(count):
                        length, order = get(4 if short else 6), get(3 if short else 5)
                        direction, compress = (get(1), get(1)) if order else (0, 0)
                        row += [length, order, resolution, direction, compress]
                        for _ in range(order):
                            width = resolution - compress
                            value = get(width)
                            row.append(value - (1 << width) if value & (1 << (width - 1)) else value)
            row.append(get(1))  # LTP flag
        end = next(lines)
        if end != f'END {consumed}':
            raise AssertionError('reference payload boundary mismatch')
        row.append(consumed)
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--prefix', default='')
    parser.add_argument('--oracle', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    parser.add_argument('--probe', type=Path, default=ROOT / 'build/bsac_headers')
    args = parser.parse_args()
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    total = 0
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-header-') as tmp:
        work = Path(tmp)
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('sample hash changed')
            frames, asc, meta = VM.extract(data)
            au_path, asc_path, trace = work / 'in.aus', work / 'in.asc', work / 'trace'
            au_path.write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            asc_path.write_bytes(asc)
            env = dict(os.environ, BSAC_REF_HEADER_TRACE=str(trace))
            subprocess.run([str(args.oracle.resolve()), str(au_path), str(meta['sample_rate']),
                            str(meta['channels']), str(meta['block']), '0', str(work / 'spec'), str(work / 'pcm')],
                           check=True, env=env, capture_output=True, timeout=30)
            actual = subprocess.run([str(args.probe.resolve()), str(asc_path), str(au_path)],
                                    check=True, capture_output=True, text=True, timeout=30)
            rows = [json.loads(line) for line in actual.stdout.splitlines()]
            expected = reference_vectors(trace.read_text(), meta['channels'])
            if len(rows) != len(frames) or rows != expected:
                mismatch = next((i for i, (a, b) in enumerate(zip(rows, expected)) if a != b), 'count')
                raise AssertionError(f'{name}: native/reference mismatch at {mismatch}')
            total += len(rows)
            print(f'PASS {name}: {len(rows)} native headers and payload boundaries match ISO', flush=True)
    print(f'PASS native BSAC syntax: {total} frames')


if __name__ == '__main__':
    main()
