#!/usr/bin/env python3
"""Replay independent ISO BSAC arithmetic traces through the native decoder.
Uses local Scala samples only; no reference sources/models/media are bundled.
Checks both all-layer and 16 kb/s/channel decoding, then synthetic context
switches that the available non-SBA mono audio fixtures do not cover.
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


def replay(executable, trace):
    result = subprocess.run([str(executable.resolve()), str(trace)],
                            capture_output=True, text=True, timeout=60)
    if result.returncode:
        raise AssertionError(result.stderr)
    return json.loads(result.stdout)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--prefix', default='')
    parser.add_argument('--oracle', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    parser.add_argument('--contexts', type=Path, default=ROOT / 'build/bsac-reference/bsac_arith_ref')
    parser.add_argument('--replay', type=Path, default=ROOT / 'build/bsac_arith_replay')
    args = parser.parse_args()
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    totals = dict(frames=0, multi=0, binary=0, stores=0)
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-arith-') as tmp:
        work = Path(tmp)
        trace = work / 'arith.trace'
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('sample hash changed')
            frames, _, meta = VM.extract(data)
            au_path = work / 'in.aus'
            au_path.write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            for target in (0, 16):
                env = dict(os.environ, BSAC_REF_ARITH_TRACE=str(trace))
                subprocess.run([str(args.oracle.resolve()), str(au_path), str(meta['sample_rate']),
                                str(meta['channels']), str(meta['block']), str(target),
                                str(work / 'spec'), str(work / 'pcm')],
                               check=True, env=env, capture_output=True, timeout=60)
                result = replay(args.replay, trace)
                if result['frames'] != meta['frames'] or not result['multi'] or not result['binary']:
                    raise AssertionError('incomplete arithmetic trace')
                for key in totals:
                    totals[key] += result[key]
                print(f'PASS {name} target={target}: {result["multi"]} multi, {result["binary"]} binary symbols', flush=True)
        subprocess.run([str(args.contexts.resolve()), str(trace)], check=True, timeout=60)
        contexts = replay(args.replay, trace)
        if contexts != dict(frames=2, multi=8192, binary=8192, stores=8192):
            raise AssertionError('incomplete context exercise')
        print('PASS 64 contexts: 8192 interleaved save/restore cycles, 16384 symbols', flush=True)
    print('PASS native BSAC arithmetic: ' + json.dumps(totals))


if __name__ == '__main__':
    main()
