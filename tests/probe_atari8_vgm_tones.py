#!/usr/bin/env python3
"""Diagnose tone pitch/polarity with Sauti SDK and external libvgm.

No phase alignment, gain fitting or pass threshold for PCM correlation.
Only duration/shape and non-silent, measurable waveforms are acceptance checks.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import wave
from probe_atari8_vgm_pcm import metrics, samples, sha


def frequency(pcm, rate):
    # Ignore 100 ms of startup/filter settling; estimate between rising mean
    # crossings. Fractional interpolation avoids quantizing to whole FFT bins.
    pcm = pcm[rate//10:]
    mean = sum(pcm)/len(pcm)
    crossings = [i+(mean-a)/(b-a) for i, (a, b) in enumerate(zip(pcm, pcm[1:]))
                 if a <= mean < b]
    if len(crossings) < 2:
        raise ValueError('no measurable tone')
    return (len(crossings)-1)*rate/(crossings[-1]-crossings[0])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', required=True, type=Path)
    parser.add_argument('--reference', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    probe, reference = args.probe.resolve(strict=True), args.reference.resolve(strict=True)
    args.out.mkdir(parents=True, exist_ok=False)
    report = {'probe_sha256': sha(probe), 'reference_sha256': sha(reference),
              'script_sha256': sha(Path(__file__)),
              'helper_sha256': sha(Path(__file__).with_name('probe_atari8_vgm_pcm.py')),
              'scope': 'three authored PAL tones, 48 kHz, one second; diagnostic, not analog fidelity', 'cases': []}
    for divisor in (35, 71, 143):
        header = bytearray(256)
        header[:4] = b'Vgm '
        struct.pack_into('<I', header, 8, 0x171)
        struct.pack_into('<I', header, 0x34, 256-0x34)
        struct.pack_into('<I', header, 0xb0, 1773447)
        # SKCTL=3, AUDF1=n, AUDC1=AF, STIMER, one second, end.
        data = header+bytes((0xbb, 15, 3, 0xbb, 0, divisor, 0xbb, 1, 0xaf,
                             0xbb, 9, 0, 0x61, 0x44, 0xac, 0x66))
        struct.pack_into('<I', data, 4, len(data)-4)
        struct.pack_into('<I', data, 0x18, 44100)
        source = args.out/f'tone-{divisor}.vgm'
        source.write_bytes(data)
        raw, wav = source.with_suffix('.raw'), source.with_suffix('.wav')
        commands = ([str(probe), str(source), '48000', '0', '48000', str(raw)],
                    [str(reference), '--samplerate', '48000', '--loops', '1', '--fade', '0', str(source), str(wav)])
        for index, command in enumerate(commands):
            run = subprocess.run(command, capture_output=True, text=True, timeout=60)
            (args.out/f'{divisor}-{index}.log').write_text(run.stdout+run.stderr)
            if run.returncode:
                raise RuntimeError(f'renderer failed for divisor {divisor}; see log')
        # The C probe writes host-endian S16. This audit targets little-endian
        # hosts, as documented; WAV is always explicitly little-endian.
        import sys
        if sys.byteorder != 'little':
            raise RuntimeError('tone audit requires a little-endian host')
        own = samples(raw.read_bytes())
        with wave.open(str(wav), 'rb') as w:
            if (w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()) != (48000, 2, 2, 48000):
                raise ValueError('unexpected reference PCM shape')
            stereo = samples(w.readframes(48000))
        other = [(a+b)/2 for a, b in zip(stereo[::2], stereo[1::2])]
        row = {'divisor': divisor, 'input_sha256': sha(source), 'pcm_sha256': sha(raw),
               'reference_wav_sha256': sha(wav), 'nominal_hz': 1773447/(56*(divisor+1)),
               'sauti_hz': frequency(own, 48000), 'libvgm_hz': frequency(other, 48000),
               'pcm_diagnostic': metrics(own, other)}
        report['cases'].append(row)
        print(f'DIAGNOSTIC: divisor={divisor} Sauti={row["sauti_hz"]:.4f} Hz libvgm={row["libvgm_hz"]:.4f} Hz correlation={row["pcm_diagnostic"]["sample_correlation"]:.6f}')
    (args.out/'report.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')


if __name__ == '__main__':
    main()
