#!/usr/bin/env python3
"""Compare complete native BSAC quantized spectra and side information to ISO.
The reference supplies only expected outputs; the native decoder chooses its
own models, decodes arithmetic symbols and schedules all selected layers.
Requires local Scala samples; no media is downloaded or bundled.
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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--oracle', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_spectrum')
    args = p.parse_args()
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    total = 0
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-spectrum-') as tmp:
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
                env = dict(os.environ, BSAC_REF_SPECTRUM_TRACE=str(expected))
                subprocess.run([str(args.oracle.resolve()), str(au_path), str(meta['sample_rate']),
                                str(meta['channels']), str(meta['block']), str(target),
                                str(work / 'spec'), str(work / 'pcm')],
                               check=True, env=env, capture_output=True, timeout=60)
                with actual.open('w') as out:
                    subprocess.run([str(args.native.resolve()), str(asc_path), str(au_path)],
                                   env=dict(os.environ, BSAC_TARGET=str(target)), check=True, stdout=out, timeout=60)
                count = 0
                with expected.open() as a, actual.open() as b:
                    for i, (left, right) in enumerate(itertools.zip_longest(a, b)):
                        if left is None or right is None or json.loads(left) != json.loads(right):
                            raise AssertionError(f'{name} target={target}: spectral mismatch at frame {i}')
                        count += 1
                if count != len(frames):
                    raise AssertionError('missing spectral observations')
                total += count
                print(f'PASS {name} target={target}: {count} complete spectra and side information', flush=True)
    print(f'PASS native BSAC spectrum: {total} frames, {total * 1024} quantized coefficients')


if __name__ == '__main__':
    main()
