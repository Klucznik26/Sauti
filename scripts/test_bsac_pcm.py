#!/usr/bin/env python3
"""Compare native BSAC PCM with external ISO PCM and published Scala WAVs.
The reference supplies only expected outputs; the native decoder chooses its
own models, decodes arithmetic symbols and schedules all selected layers.
Requires local Scala samples; no media is downloaded or bundled.
"""
import argparse
import array
import math
import wave
import sys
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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--samples', type=Path, required=True)
    p.add_argument('--prefix', default='')
    p.add_argument('--oracle', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    p.add_argument('--native', type=Path, default=ROOT / 'build/bsac_pcm')
    args = p.parse_args()
    manifest = json.loads((ROOT / 'tests/data/bsac_external_manifest.json').read_text())['files']
    total = 0
    if sys.byteorder != 'little':
        p.error('PCM reference comparison currently requires a little-endian host')
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-spectrum-') as tmp:
        work = Path(tmp)
        actual = work / 'native.f32'
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            data = (args.samples / (args.prefix + name + '.mp4')).read_bytes()
            if hashlib.sha256(data).hexdigest() != manifest[name + '.mp4']['sha256']:
                raise AssertionError('sample hash changed')
            wav_data = (args.samples / (args.prefix + name + '.wav')).read_bytes()
            if hashlib.sha256(wav_data).hexdigest() != manifest[name + '.wav']['sha256']:
                raise AssertionError('published WAV hash changed')
            frames, asc, meta = VM.extract(data)
            au_path, asc_path = work / 'in.aus', work / 'in.asc'
            au_path.write_bytes(b''.join(struct.pack('>I', len(frame)) + frame for frame in frames))
            asc_path.write_bytes(asc)
            for target in (0, 16):
                subprocess.run([str(args.oracle.resolve()), str(au_path), str(meta['sample_rate']),
                                str(meta['channels']), str(meta['block']), str(target),
                                str(work / 'spec'), str(work / 'pcm')],
                               check=True, capture_output=True, timeout=60)
                subprocess.run([str(args.native.resolve()), str(asc_path), str(au_path), str(actual)],
                               env=dict(os.environ, BSAC_TARGET=str(target), BSAC_VERIFY_HISTORY='1'), check=True, timeout=60)
                reference = array.array('d'); reference.frombytes((work / 'pcm').read_bytes())
                decoded = array.array('f'); decoded.frombytes(actual.read_bytes())
                count = len(frames)
                if len(reference) != len(decoded) or len(decoded) != count * meta['block']:
                    raise AssertionError('PCM length mismatch')
                energy = sum((x / 32768.0)**2 for x in reference)
                error = sum((x / 32768.0 - y)**2 for x, y in zip(reference, decoded))
                if not all(math.isfinite(x) for x in decoded) or not energy or error/energy > 1e-11:
                    raise AssertionError(f'{name} target={target}: PCM differs from ISO')
                snr = 10 * math.log10(energy/error) if error else math.inf
                if target == 0:
                    with wave.open(str(args.samples / (args.prefix + name + '.wav')), 'rb') as wav:
                        published = array.array('h', wav.readframes(wav.getnframes()))
                    if len(published) != len(decoded):
                        raise AssertionError('published WAV length mismatch')
                    largest = max(abs(x - max(-32768, min(32767, round(y * 32768.0))))
                                  for x, y in zip(published, decoded))
                    if largest > 1:
                        raise AssertionError('native PCM differs from published WAV by more than 1 LSB')
                if name == 'harp32' and target == 0:
                    repeated = work / 'repeated.f32'
                    subprocess.run([str(args.native.resolve()), str(asc_path), str(au_path), str(repeated)],
                                   env=dict(os.environ, BSAC_TARGET='0', BSAC_VERIFY_HISTORY='1'), check=True, timeout=60)
                    if actual.read_bytes() != repeated.read_bytes():
                        raise AssertionError('reset/new instance does not reproduce PCM')
                total += count
                print(f'PASS {name} target={target}: {count} frames, {snr:.2f} dB vs ISO', flush=True)
    print(f'PASS native BSAC PCM: {total} frames')


if __name__ == '__main__':
    main()
