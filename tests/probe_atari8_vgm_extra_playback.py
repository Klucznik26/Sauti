#!/usr/bin/env python3
"""Exercise extra-header clocks/balance through full SDK and libvgm playback.

Authored fixtures, not a real-file corpus. libvgm normalizes overall volume
and mixes both chips to stereo; Sauti keeps separate lanes. Device clocks
and volume ratios are acceptance criteria; analog PCM metrics are diagnostic.
No phase/gain fitting. Every output directory must be new.
"""
import argparse
import gzip
import json
from pathlib import Path
import re
import struct
import subprocess
import wave

from probe_atari8_vgm_pcm import fixture as basic_fixture, metrics, samples, sha


def effective(raw):
    return (128*(raw & 0x7fff)+128)//256 if raw & 0x8000 else raw


def fixture(version, clocks, volumes):
    original, ticks, loop_ticks = basic_fixture(clocks[0], True)
    data = bytearray(original)
    struct.pack_into('<I', data, 8, version)
    struct.pack_into('<I', data, 0xbc, 4)
    # Each table pointer is relative to its own field, not header start.
    struct.pack_into('<III', data, 0xc0, 12, 8, 10)
    data[0xcc] = 1
    data[0xcd] = 0x1e
    struct.pack_into('<I', data, 0xce, clocks[1])
    data[0xd2] = 2
    for chip in range(2):
        struct.pack_into('<BBH', data, 0xd3+4*chip, 0x1e, chip, volumes[chip])
    return bytes(data), ticks, loop_ticks


def devices(log):
    matches = re.findall(r'Dev \d+: Type 0x1E #(\d+), Core \S+, Clock (\d+), '
                         r'Rate \d+, Volume 0x([0-9A-Fa-f]+)', log)
    if len(matches) != 2 or [int(m[0]) for m in matches] != [0, 1]:
        raise ValueError('missing or ambiguous independent POKEY devices')
    return [(int(clock), int(volume, 16)) for _, clock, volume in matches]


def check_devices(observed, clocks, volumes):
    if [d[0] for d in observed] != list(clocks):
        raise ValueError('independent device clock differs')
    expected = [effective(v) for v in volumes]
    actual = [d[1] for d in observed]
    if any((e == 0) != (a == 0) for e, a in zip(expected, actual)):
        raise ValueError('independent device mute differs')
    # The reference's global normalization multiplies both lanes. Compare
    # configured integer balance, never fit that multiplier to PCM samples.
    if actual[0]*expected[1] != actual[1]*expected[0]:
        raise ValueError('independent device volume balance differs')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe', required=True, type=Path)
    parser.add_argument('--metadata', required=True, type=Path)
    parser.add_argument('--reference', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    probe, metadata, reference = [p.resolve(strict=True) for p in
                                  (args.probe, args.metadata, args.reference)]
    args.out.mkdir(parents=True, exist_ok=False)
    rows = []

    def run(command, log):
        result = subprocess.run(list(map(str, command)), capture_output=True,
                                text=True, timeout=300)
        log.write_text(result.stdout+result.stderr)
        if result.returncode:
            raise RuntimeError(f'command failed, see {log}')
        return result.stdout, result.stderr

    for version in (0x170, 0x171):
        for clocks in ((1789772, 1773447), (1512000, 2000000)):
            for volumes in ((0x8100, 128), (64, 192), (0x8080, 0x8180),
                            (0, 128), (128, 0), (0x8001, 0x8100)):
                source = args.out/f'{version:x}-{clocks[0]}-{volumes[0]}-{volumes[1]}'
                source.mkdir()
                data, ticks, loop_ticks = fixture(version, clocks, volumes)
                plain, packed = source/'input.vgm', source/'input.vgz'
                plain.write_bytes(data)
                packed.write_bytes(gzip.compress(data, mtime=0))
                stdout, _ = run([metadata, plain], source/'metadata.log')
                expected_metadata = {'version': version, 'clocks': list(clocks),
                                     'volumes': list(map(effective, volumes)),
                                     'dual': True, 'ticks': ticks, 'loop_ticks': loop_ticks}
                if json.loads(stdout) != expected_metadata:
                    raise ValueError('native metadata differs from authored fields')
                for rate in (8000, 44100, 48000):
                    for loops in (0, 2):
                        case = source/f'{rate}-{loops}'
                        case.mkdir()
                        frames = (ticks+loops*loop_ticks)*rate//44100
                        bounds = [(ticks-loop_ticks)*rate//44100, ticks*rate//44100]
                        raw_files = []
                        for label, path in (('vgm', plain), ('vgz', packed)):
                            raw = case/(label+'.raw')
                            stdout, _ = run([probe, path, rate, loops, frames, raw, *bounds],
                                            case/(label+'.log'))
                            receipt = (f'PASS: VGM loop boundary seeks: start={bounds[0]} '
                                       f'wrap={bounds[1]} targets=6')
                            if receipt not in stdout.splitlines() or raw.stat().st_size != frames*4:
                                raise ValueError('missing complete SDK PCM/loop boundary evidence')
                            raw_files.append(raw)
                        if raw_files[0].read_bytes() != raw_files[1].read_bytes():
                            raise ValueError('VGM/VGZ PCM differs')
                        wav = case/'libvgm.wav'
                        stdout, stderr = run([reference, '--samplerate', rate, '--loops', loops+1,
                                              '--fade', 0, plain, wav], case/'libvgm.log')
                        observed = devices(stdout+stderr)
                        check_devices(observed, clocks, volumes)
                        with wave.open(str(wav), 'rb') as w:
                            if (w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()) != (rate, 2, 2, frames):
                                raise ValueError('independent duration/shape differs')
                            other = samples(w.readframes(frames))
                        own = samples(raw_files[0].read_bytes())
                        for chip, volume in enumerate(map(effective, volumes)):
                            if volume == 0 and any(own[chip::2]):
                                raise ValueError('muted native lane is nonzero')
                        a = [(own[2*i]+own[2*i+1])/2 for i in range(frames)]
                        b = [(other[2*i]+other[2*i+1])/2 for i in range(frames)]
                        if not any(a) or not any(b):
                            raise ValueError('unexpected silent renderer')
                        rows.append({'case': str(case.relative_to(args.out)),
                                     'version': version, 'clocks': list(clocks),
                                     'volume_words': list(volumes), 'effective_volumes': list(map(effective, volumes)),
                                     'reference_devices': observed, 'rate': rate, 'extra_loops': loops,
                                     'frames': frames, 'boundary_frames': bounds,
                                     'input_sha256': sha(plain), 'vgz_sha256': sha(packed),
                                     'pcm_sha256': sha(raw_files[0]), 'reference_wav_sha256': sha(wav),
                                     'pcm_diagnostic': metrics(a, b)})
                        (args.out/'progress.json').write_text(json.dumps(rows, indent=2)+'\n')
                        print(f'PASS: {len(rows)}/144 extra-header configurations', flush=True)
    report = {'scope': __doc__, 'cases': rows, 'configurations': len(rows),
              'sdk_frames_both_containers': sum(x['frames']*2 for x in rows),
              'probe_sha256': sha(probe), 'metadata_sha256': sha(metadata),
              'reference_sha256': sha(reference), 'script_sha256': sha(Path(__file__)),
              'independent_analog_pcm_conformance': False}
    (args.out/'report.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')


if __name__ == '__main__':
    main()
