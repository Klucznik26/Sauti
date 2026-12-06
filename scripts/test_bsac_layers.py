#!/usr/bin/env python3
"""Compare native BSAC layer plans with independent ISO VM calculations.
Requires local Scala samples; synthetic cases also exercise grouped short
windows, stereo and 960 samples. This does not claim synthetic PCM coverage.
"""
import argparse
import hashlib
import importlib.util
import itertools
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


def compare(expected, actual, label):
    count = 0
    with expected.open() as a, actual.open() as b:
        for i, (left, right) in enumerate(itertools.zip_longest(a, b)):
            if left is None or right is None or json.loads(left) != json.loads(right):
                raise AssertionError(f'{label}: layer mismatch at case/frame {i}')
            count += 1
    if not count:
        raise AssertionError(f'{label}: empty comparison')
    return count


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--oracle', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    p.add_argument('--reference-cases', type=Path, default=ROOT / 'build/bsac-reference/bsac_layer_ref')
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_layers')
    p.add_argument('--native-cases', type=Path, default=ROOT / 'build/bsac_layer_cases')
    args = p.parse_args()
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    total = 0
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-layers-') as tmp:
        work = Path(tmp)
        expected, actual = work / 'ref.jsonl', work / 'native.jsonl'
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('sample hash changed')
            frames, asc, meta = VM.extract(data)
            au_path, asc_path = work / 'in.aus', work / 'in.asc'
            au_path.write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            asc_path.write_bytes(asc)
            for target in (0, 16):
                env = dict(os.environ, BSAC_REF_LAYER_TRACE=str(expected))
                subprocess.run([str(args.oracle.resolve()), str(au_path), str(meta['sample_rate']),
                                str(meta['channels']), str(meta['block']), str(target),
                                str(work / 'spec'), str(work / 'pcm')],
                               check=True, env=env, capture_output=True, timeout=60)
                with actual.open('w') as out:
                    subprocess.run([str(args.native.resolve()), str(asc_path), str(au_path)],
                                   env=dict(os.environ, BSAC_TARGET=str(target)), check=True, stdout=out, timeout=60)
                count = compare(expected, actual, name)
                if count != len(frames):
                    raise AssertionError('missing plan observations')
                total += count
                print(f'PASS {name} target={target}: {count} complete layer plans', flush=True)
        cases = work / 'cases.txt'
        count = 0
        with cases.open('w') as out:
            # The old VM has no 7350-Hz tables. Zero-base short regions and
            # zero-band frames are tested natively, avoiding its negative-index
            # accesses in geometry/budget calculation for empty base layers.
            for rate, block, ch, seq, sba, top, typ in itertools.product(
                    range(12), (1024, 960), (1, 2), range(4), range(2), (0, 7, 24, 63), (0, 31)):
                for grouping in ((0, 0x55, 0x7f) if seq == 2 else (0,)):
                    for base in ((16, 24) if seq == 2 else (1, 5, 16)):
                        case = (rate, block, ch, seq, grouping, base, top, 8 if seq == 2 else 20,
                                typ, 31 - typ, 0, 15, 2047, 192, 0, sba)
                        out.write(' '.join(map(str, case)) + '\n')
                        count += 1
        subprocess.run([str(args.reference_cases.resolve()), str(cases), str(expected)], check=True, timeout=60)
        with actual.open('w') as out:
            subprocess.run([str(args.native_cases.resolve()), str(cases)], check=True, stdout=out, timeout=60)
        if compare(expected, actual, 'synthetic cases') != count:
            raise AssertionError('missing synthetic plans')
        print(f'PASS {count} synthetic plans: 12 rates, mono/stereo, all windows, 1024/960, both SBA modes', flush=True)
    print(f'PASS native BSAC layers: {total} audio-frame plans + {count} synthetic plans')


if __name__ == '__main__':
    main()
