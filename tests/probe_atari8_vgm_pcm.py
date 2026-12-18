#!/usr/bin/env python3
"""VGM SDK replay acceptance and optional independent libvgm PCM diagnosis.

No music or reference source is bundled. Fixtures are authored here, with
independent integer wait/loop accounting. libvgm mixes both chips to stereo;
Sauti splits dual POKEY left/right. Correlation is diagnostic, never a pass
threshold or a claim of analog equivalence. Output must be a new directory.
"""
import argparse
import array
import gzip
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import wave


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fixture(clock, dual):
    header = bytearray(256)
    header[:4] = b'Vgm '
    struct.pack_into('<I', header, 8, 0x171)
    struct.pack_into('<I', header, 0x34, 256-0x34)
    struct.pack_into('<I', header, 0xb0, clock | (0x40000000 if dual else 0))
    body = bytearray()

    def write(reg, value):
        body.extend((0xbb, reg, value))

    for chip in range(1+dual):
        write(chip*128+15, 3)
        write(chip*128, 71+chip*24)
        write(chip*128+1, 0xaf-chip*6)
    body.extend((0x61, 137, 0))
    loop = 256+len(body)
    # Mix the three long wait encodings and one short wait. The loop retains
    # oscillator/filter state and changes both chips independently.
    for index, wait in enumerate((b'\x62', b'\x63', b'\x61\xbe\x05', b'\x7f')):
        for chip in range(1+dual):
            write(chip*128, 35+index*17+chip*31)
            write(chip*128+1, (0xaf, 0xcf, 0x8f, 0x2f)[(index+chip)%4])
        body.extend(wait)
    body.append(0x66)
    ticks = 137+735+882+1470+16
    loop_ticks = ticks-137
    struct.pack_into('<I', header, 0x18, ticks)
    struct.pack_into('<I', header, 0x1c, loop-0x1c)
    struct.pack_into('<I', header, 0x20, loop_ticks)
    data = header+body
    struct.pack_into('<I', data, 4, len(data)-4)
    return bytes(data), ticks, loop_ticks


def samples(raw):
    result = array.array('h')
    result.frombytes(raw)
    if sys.byteorder != 'little':
        result.byteswap()
    return result


def metrics(a, b):
    if len(a) != len(b) or not a:
        raise ValueError('incompatible PCM lengths')
    ma, mb = sum(a)/len(a), sum(b)/len(b)
    aa = sum((x-ma)**2 for x in a)
    bb = sum((x-mb)**2 for x in b)
    correlation = sum((x-ma)*(y-mb) for x, y in zip(a, b))/math.sqrt(aa*bb) if aa and bb else None
    return {'sample_correlation': correlation,
            'sauti_rms': math.sqrt(sum(x*x for x in a)/len(a)),
            'libvgm_rms': math.sqrt(sum(x*x for x in b)/len(b))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', required=True, type=Path)
    parser.add_argument('--reference', type=Path, help='unmodified libvgm vgm2wav executable')
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    probe = args.probe.resolve(strict=True)
    reference = args.reference.resolve(strict=True) if args.reference else None
    args.out.mkdir(parents=True, exist_ok=False)
    report = {'probe': str(probe), 'probe_sha256': sha(probe),
              'reference': str(reference) if reference else None,
              'reference_sha256': sha(reference) if reference else None,
              'script_sha256': sha(Path(__file__)), 'cases': [],
              'scope': 'authored fixtures; SDK replay and exact duration; independent PCM metrics are diagnostic only'}
    frames = 0
    for clock in (1773447, 1789772):
        for dual in (False, True):
            data, ticks, loop_ticks = fixture(clock, dual)
            for rate in (8000, 44100, 48000):
                for loops in (0, 2):
                    case = args.out/f'{clock}-{int(dual)}-{rate}-{loops}'
                    case.mkdir()
                    expected = (ticks+loops*loop_ticks)*rate//44100
                    plain, packed = case/'input.vgm', case/'input.vgz'
                    plain.write_bytes(data)
                    packed.write_bytes(gzip.compress(data, mtime=0))
                    pcm = []
                    for source in (plain, packed):
                        output = source.with_suffix(source.suffix+'.raw')
                        command = [str(probe), str(source), str(rate), str(loops), str(expected), str(output)]
                        run = subprocess.run(command, capture_output=True, text=True)
                        source.with_suffix(source.suffix+'.log').write_text(run.stdout+run.stderr)
                        if run.returncode:
                            raise RuntimeError(f'SDK probe failed: {source}; see log')
                        if output.stat().st_size != expected*(1+dual)*2:
                            raise ValueError('unexpected PCM byte count')
                        pcm.append(output)
                    if pcm[0].read_bytes() != pcm[1].read_bytes():
                        raise ValueError('VGM/VGZ PCM mismatch')
                    row = {'case': case.name, 'frames': expected, 'channels': 1+dual,
                           'ticks': ticks, 'loop_ticks': loop_ticks, 'extra_loops': loops,
                           'input_sha256': sha(plain), 'vgz_sha256': sha(packed), 'pcm_sha256': sha(pcm[0])}
                    if reference:
                        wav = case/'libvgm.wav'
                        command = [str(reference), '--samplerate', str(rate), '--loops', str(loops+1), '--fade', '0', str(plain), str(wav)]
                        run = subprocess.run(command, capture_output=True, text=True)
                        (case/'libvgm.log').write_text(run.stdout+run.stderr)
                        if run.returncode:
                            raise RuntimeError(f'libvgm failed: {case}; see log')
                        with wave.open(str(wav), 'rb') as w:
                            if (w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()) != (rate, 2, 2, expected):
                                raise ValueError(f'libvgm duration/shape mismatch: {case}')
                            other = samples(w.readframes(expected))
                        own = samples(pcm[0].read_bytes())
                        # libvgm's default routing is centered for both POKEYs.
                        a = [(own[i*2]+own[i*2+1])/2 for i in range(expected)] if dual else own
                        b = [(other[i*2]+other[i*2+1])/2 for i in range(expected)]
                        if not any(a) or not any(b):
                            raise ValueError('unexpected silent renderer')
                        row['pcm_diagnostic'] = metrics(a, b)
                        row['reference_wav_sha256'] = sha(wav)
                    report['cases'].append(row)
                    frames += expected*2
    report['sdk_first_pass_frames'] = frames
    (args.out/'report.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')
    print(f'PASS: {len(report["cases"])} VGM/VGZ pairs; {frames} SDK frames, duration, ownership, seek/reset/EOF')
    if reference:
        print('Independent libvgm duration accepted; PCM metrics recorded without fidelity threshold')


if __name__ == '__main__':
    main()
