#!/usr/bin/env python3
"""Accept external VGM/VGZ files through SDK and independent libvgm.

Manifest entries require file/sha256 and expanded/expanded_sha256. Source
images stay external. Native loop repeats preserve live state; independent
PCM metrics are diagnostic only, with no phase/gain fitting or pass threshold.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
from pathlib import Path
import struct
import subprocess
import sys
import wave
from probe_atari8_vgm_pcm import sha, samples, metrics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--probe', required=True, type=Path)
    parser.add_argument('--reference', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    parser.add_argument('--rate', type=int, default=8000)
    parser.add_argument('--workers', type=int, choices=range(1, 5), default=2)
    args = parser.parse_args()
    if sys.byteorder != 'little':
        parser.error('corpus PCM audit requires a little-endian host')
    if not 8000 <= args.rate <= 192000:
        parser.error('rate must be 8000..192000')
    probe, reference = args.probe.resolve(strict=True), args.reference.resolve(strict=True)
    args.out.mkdir(parents=True, exist_ok=False)
    sources = json.loads(args.manifest.read_text())
    if not sources:
        raise ValueError('empty corpus')
    tasks = []
    for index, row in enumerate(sources):
        for key in ('file', 'expanded'):
            if sha(Path(row[key])) != row['sha256' if key == 'file' else 'expanded_sha256']:
                raise ValueError('input changed')
        data = Path(row['expanded']).read_bytes()
        if len(data) < 0xb4 or data[:4] != b'Vgm ':
            raise ValueError('not an expanded VGM')
        ticks = struct.unpack_from('<I', data, 0x18)[0]
        loop_ticks = struct.unpack_from('<I', data, 0x20)[0]
        if not ticks:
            raise ValueError('corpus audit requires a declared positive duration')
        if loop_ticks > ticks:
            raise ValueError('declared loop exceeds total duration')
        channels = 2 if struct.unpack_from('<I', data, 0xb0)[0] & 0x40000000 else 1
        for loops in ((0, 1) if loop_ticks else (0,)):
            tasks.append((index, row, ticks, loop_ticks, channels, loops))

    def run(task):
        index, row, ticks, loop_ticks, channels, loops = task
        out = args.out/f'{index:03d}-{loops}'
        out.mkdir()
        frames = (ticks+loops*loop_ticks)*args.rate//44100
        boundaries = ([(ticks-loop_ticks)*args.rate//44100, ticks*args.rate//44100]
                      if loop_ticks else [])
        raw_files = []
        for key in ('file', 'expanded'):
            raw = out/(key+'.raw')
            command = [str(probe), row[key], str(args.rate), str(loops), str(frames), str(raw)]
            command.extend(map(str, boundaries))
            process = subprocess.run(command, capture_output=True, text=True, timeout=300)
            (out/(key+'.log')).write_text(process.stdout+process.stderr)
            if process.returncode or raw.stat().st_size != frames*channels*2:
                raise RuntimeError(f'SDK failure: {out}/{key}.log')
            if boundaries:
                receipt = (f'PASS: VGM loop boundary seeks: start={boundaries[0]} '
                           f'wrap={boundaries[1]} targets=6')
                if receipt not in process.stdout.splitlines():
                    raise ValueError(f'missing loop boundary evidence: {out}/{key}.log')
            raw_files.append(raw)
        if raw_files[0].read_bytes() != raw_files[1].read_bytes():
            raise ValueError('compressed/expanded PCM mismatch')
        wav = out/'libvgm.wav'
        command = [str(reference), '--samplerate', str(args.rate), '--loops', str(loops+1), '--fade', '0', row['file'], str(wav)]
        process = subprocess.run(command, capture_output=True, text=True, timeout=300)
        (out/'libvgm.log').write_text(process.stdout+process.stderr)
        if process.returncode:
            raise RuntimeError(f'libvgm failure: {out}')
        with wave.open(str(wav), 'rb') as w:
            if (w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()) != (args.rate, 2, 2, frames):
                raise ValueError(f'independent duration/shape differs: {out}')
            other = samples(w.readframes(frames))
        own = samples(raw_files[0].read_bytes())
        a = [(own[2*i]+own[2*i+1])/2 for i in range(frames)] if channels == 2 else own
        b = [(other[2*i]+other[2*i+1])/2 for i in range(frames)]
        if not any(a) or not any(b):
            raise ValueError(f'unexpected silent renderer: {out}')
        result = {'source': row, 'frames': frames, 'rate': args.rate, 'channels': channels,
                  'ticks': ticks, 'loop_ticks': loop_ticks, 'extra_loops': loops,
                  'loop_boundary_frames': boundaries,
                  'pcm_sha256': sha(raw_files[0]), 'reference_wav_sha256': sha(wav),
                  'pcm_diagnostic': metrics(a, b)}
        (out/'result.json').write_text(json.dumps(result, indent=2, allow_nan=False)+'\n')
        return result

    results = []
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        for future in as_completed([pool.submit(run, task) for task in tasks]):
            results.append(future.result())
            print(f'PASS: {len(results)}/{len(tasks)} corpus configurations', flush=True)
    report = {'scope': __doc__, 'sources': len(sources), 'configurations': len(results),
              'probe_sha256': sha(probe), 'reference_sha256': sha(reference),
              'script_sha256': sha(Path(__file__)), 'manifest_sha256': sha(args.manifest),
              'helper_sha256': sha(Path(__file__).with_name('probe_atari8_vgm_pcm.py')),
              'sdk_first_pass_frames': sum(r['frames']*2 for r in results),
              'results': sorted(results, key=lambda r: (r['source']['file'], r['extra_loops']))}
    (args.out/'report.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')


if __name__ == '__main__':
    main()
