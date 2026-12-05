#!/usr/bin/env python3
"""Validate the external BSAC oracle against Scala Technology's six BSAC WAVs.

Data source: https://www.scalatech.co.uk/bsac.htm (local files only; this script
never downloads or redistributes media). Keep bitstream/NAME.mp4 and
wav/NAME_bsac.wav in one directory as NAME.mp4 and NAME.wav, respectively.
Usage: test_bsac_reference.py --samples DIR [--prefix bsac-] [--oracle PATH]
"""
import argparse
import array
import importlib.util
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import wave

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('bsac_vm', ROOT / 'tools/bsac_vm_dump_aus.py')
VM = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(VM)


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def rejected(data):
    try:
        VM.extract(data)
    except ValueError:
        return
    raise AssertionError('malformed transport was accepted')


def decode(oracle, au_path, meta, target, prefix):
    spec, pcm = prefix.with_suffix('.spec'), prefix.with_suffix('.pcm')
    result = subprocess.run([str(oracle), str(au_path), str(meta['sample_rate']),
                             str(meta['channels']), str(meta['block']), str(target),
                             str(spec), str(pcm)], capture_output=True, text=True, timeout=30)
    require(result.returncode == 0, result.stderr)
    expected = meta['frames'] * meta['block'] * meta['channels'] * 8
    require(spec.stat().st_size == expected and pcm.stat().st_size == expected, 'output length')
    samples = array.array('d')
    samples.frombytes(pcm.read_bytes())
    require(all(math.isfinite(x) for x in samples), 'nonfinite PCM')
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--samples', type=Path, required=True)
    parser.add_argument('--prefix', default='')
    parser.add_argument('--oracle', type=Path, default=ROOT / 'build/bsac-reference/bsac_ref')
    args = parser.parse_args()
    oracle = args.oracle.resolve()
    if not oracle.is_file():
        parser.error(f'missing oracle: {oracle}')
    manifest = json.loads((ROOT / "tests/data/bsac_external_manifest.json").read_text())["files"]
    total = 0
    with tempfile.TemporaryDirectory(prefix='sauti-bsac-check-') as temp:
        work = Path(temp)
        for name in ('harp32', 'harp64', 'voice32', 'voice64', 'cast32', 'cast64'):
            base = args.samples / (args.prefix + name)
            for extension in ('.mp4', '.wav'):
                digest = hashlib.sha256(base.with_suffix(extension).read_bytes()).hexdigest()
                require(digest == manifest[name + extension]['sha256'], f'{name}{extension}: input hash changed')
            data = base.with_suffix('.mp4').read_bytes()
            frames, asc, meta = VM.extract(data)
            require(meta['aot'] == 22 and meta['sample_rate'] == 44100 and
                    meta['channels'] == 1 and meta['block'] == 1024, 'sample configuration changed')
            require(asc == bytes.fromhex('b20800'), 'ASC conversion')
            au_path = work / (name + '.aus')
            au_path.write_bytes(b''.join(struct.pack('>I', len(au)) + au for au in frames))
            actual = decode(oracle, au_path, meta, 0, work / name)
            with wave.open(str(base.with_suffix('.wav')), 'rb') as wav:
                require(wav.getnchannels() == 1 and wav.getsampwidth() == 2 and
                        wav.getframerate() == 44100, 'reference WAV format')
                expected = array.array('h', wav.readframes(wav.getnframes()))
                if sys.byteorder != 'little':
                    expected.byteswap()
            require(len(actual) == len(expected), 'reference PCM length')
            errors = [abs(ref - max(-32768, min(32767, round(value))))
                      for ref, value in zip(expected, actual)]
            mismatches = sum(x != 0 for x in errors)
            require(max(errors) <= 1 and mismatches <= len(errors) // 1000, 'reference PCM mismatch')
            print(f'PASS {name}: {meta["frames"]} frames, {mismatches}/{len(errors)} samples differ, max 1 LSB', flush=True)
            # Reject truncations inside the last packet and transport headers.
            for cut in (0, 4, data.index(b'\0'), data.index(b'\0') + 4, len(data) - 1):
                rejected(data[:cut])
            rejected(data + b'\0')
            mutated = bytearray(data)
            descriptor_end = data.index(b'\0') + 5
            descriptor_end += int.from_bytes(data[descriptor_end - 4:descriptor_end], 'big')
            mutated[descriptor_end + 2] ^= 0x80
            rejected(mutated)  # missing AU-start flag
            mutated = bytearray(data)
            mutated[descriptor_end] = 31
            rejected(mutated)  # unknown layer
            if name == 'harp32':
                for malformed in (b'', b'\0', au_path.read_bytes()[:-1], struct.pack('>I', 2048)):
                    invalid = work / 'invalid.aus'
                    invalid.write_bytes(malformed)
                    result = subprocess.run([str(oracle), str(invalid), '44100', '1', '1024', '0',
                                             str(work / 'invalid.spec'), str(work / 'invalid.pcm')],
                                            capture_output=True, timeout=30)
                    require(result.returncode != 0, 'oracle accepted truncated or oversized AU')
                for invalid_target in ('1', '15', '80', '-1', '16junk'):
                    result = subprocess.run([str(oracle), str(au_path), '44100', '1', '1024', invalid_target,
                                             str(work / 'invalid.spec'), str(work / 'invalid.pcm')],
                                            capture_output=True, timeout=30)
                    require(result.returncode == 2, 'oracle accepted invalid layer target')
                reduced = decode(oracle, au_path, meta, 16, work / 'reduced')
                require(reduced != actual and any(reduced), 'layer selection has no effect')
                repeated = decode(oracle, au_path, meta, 0, work / 'repeated')
                require(repeated.tobytes() == actual.tobytes(), 'oracle is not deterministic')
            total += meta['frames']
    print(f'PASS BSAC oracle: 6 external samples, {total} frames, transport errors and layer selection')


if __name__ == '__main__':
    main()
