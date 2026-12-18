#!/usr/bin/env python3
"""Diagnose synchronized STIMER channel mixing against original ASAP.

Hardware expects channels 1+2 to add and 1+3 to cancel in pure tone mode;
volume-only bypasses that inversion. Independent emulator results are recorded,
not used as hardware truth or an automatic PCM-conformance threshold.
"""
import argparse
import json
import math
from pathlib import Path
import subprocess
import wave
from probe_atari8_vgm_pcm import samples, sha


def fixture(mask, volume):
    code = bytearray()

    def store(reg, value):
        code.extend((0xa9, value, 0x8d, reg, 0xd2))

    store(15, 3)
    store(8, 0)
    for channel in range(4):
        store(channel*2, 71)
        store(channel*2+1, (0x1f if volume else 0xaf) if mask & (1 << channel) else 0)
    store(9, 0)
    code.append(0x60)
    code.extend(bytes(256-len(code)))
    code.append(0x60)  # PLAYER $2100: RTS, no periodic writes.
    header = b'SAP\r\nTYPE B\r\nINIT 2000\r\nPLAYER 2100\r\nTIME 00:01.000\r\n'
    return header+b'\xff\xff\x00\x20\x00\x21'+code


def read(path):
    with wave.open(str(path), 'rb') as w:
        if (w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()) != (48000, 1, 2, 48000):
            raise ValueError(f'wrong WAV shape: {path}')
        pcm = samples(w.readframes(48000))[4800:]
    mean = sum(pcm)/len(pcm)
    return {'tail_ac_rms': math.sqrt(sum((x-mean)**2 for x in pcm)/len(pcm)),
            'tail_rms': math.sqrt(sum(x*x for x in pcm)/len(pcm)),
            'wav_sha256': sha(path)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--renderer', required=True, type=Path)
    parser.add_argument('--asapconv', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    renderer, asapconv = args.renderer.resolve(strict=True), args.asapconv.resolve(strict=True)
    args.out.mkdir(parents=True, exist_ok=False)
    report = {'scope': 'five authored SAP-B programs, PAL/48 kHz/one second; synchronized channel mix diagnosis, not waveform conformance',
              'renderer_sha256': sha(renderer), 'asapconv_sha256': sha(asapconv),
              'script_sha256': sha(Path(__file__)),
              'helper_sha256': sha(Path(__file__).with_name('probe_atari8_vgm_pcm.py')), 'cases': []}
    for name, mask, volume in (('ch1', 1, False), ('ch3', 4, False),
                               ('ch1+2', 3, False), ('ch1+3', 5, False), ('volume1+3', 5, True)):
        source = args.out/(name+'.sap')
        source.write_bytes(fixture(mask, volume))
        row = {'name': name, 'input_sha256': sha(source), 'renderers': {}}
        for label, command in (('sauti', [str(renderer), str(source), str(args.out/(name+'-sauti.wav')), '1']),
                               ('asap', [str(asapconv), '-o', str(args.out/(name+'-asap.wav')), '-R', '48000', '-t', '00:01', str(source)])):
            run = subprocess.run(command, capture_output=True, text=True, timeout=60)
            (args.out/(name+'-'+label+'.log')).write_text(run.stdout+run.stderr)
            if run.returncode:
                raise RuntimeError(f'{label} failed for {name}; see log')
            row['renderers'][label] = read(args.out/(name+'-'+label+'.wav'))
        report['cases'].append(row)
        print(f'DIAGNOSTIC: {name} Sauti tail AC RMS={row["renderers"]["sauti"]["tail_ac_rms"]:.6f}, ASAP={row["renderers"]["asap"]["tail_ac_rms"]:.6f}')
    own = {row['name']: row['renderers']['sauti']['tail_ac_rms'] for row in report['cases']}
    if not (own['ch1'] > 100 and own['ch3'] > 100 and
            abs(own['ch1']-own['ch3']) < own['ch1']*.01 and
            own['ch1+2'] > own['ch1'] and own['ch1+3'] <= 1 and own['volume1+3'] <= 1):
        raise ValueError('Sauti synchronized mixing disagrees with hardware cancellation/addition')
    report['sauti_hardware_mix_accepted'] = True
    (args.out/'report.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')
    print('PASS: SAP-B hardware channel addition/cancellation; ASAP differences remain diagnostic')


if __name__ == '__main__':
    main()
