#!/usr/bin/env python3
"""Measure complete player renders against independently generated ASAP WAVs.

Uses the five hash-pinned v1 inputs. No fitted delay, polarity, clock or gain.
Report EOF differences separately from metrics over the shared sample range.
A successful measurement is not a PCM conformance verdict.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import wave

import numpy as np
from probe_atari8_pcm_spectrum import RATE, NFFT, HOP, correlation, envelope, spectrum, require, sha


def metrics(a, b):
    require(len(a) == len(b) and len(a) >= NFFT, 'invalid shared PCM interval')
    a, b = a.astype(float), b.astype(float)
    # Stream contiguous STFT windows, preserving the original grid across blocks.
    bands = np.fft.rfftfreq(NFFT, 1/RATE) >= 50
    aa = bb = ab = 0.0
    windows = (len(a)-NFFT)//HOP+1
    for first in range(0, windows, 128):
        stop = min(windows, first+128)
        span = slice(first*HOP, (stop-1)*HOP+NFFT)
        x, y = spectrum(a[span])[:, bands], spectrum(b[span])[:, bands]
        aa += float(np.sum(x*x))
        bb += float(np.sum(y*y))
        ab += float(np.sum(x*y))
    return dict(sample_correlation=correlation(a, b),
                rms_20ms_correlation=correlation(envelope(a), envelope(b)),
                stft_power_cosine_above_50hz=ab/(aa*bb)**0.5 if aa and bb else None,
                stft_windows=windows, stft_uncovered_tail=len(a)-(windows-1)*HOP-NFFT,
                ac_rms_player=float(a.std()), ac_rms_asap=float(b.std()))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('corpus', 'player', 'asapconv', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    cases = json.loads(Path(__file__).with_name('rmt_v1_reported_cases.json').read_text())
    rows = []
    tools = {str(p.resolve()): sha(p) for p in (args.player, args.asapconv)}
    for name, case in cases.items():
        module = args.corpus/name
        require(sha(module) == case['sha256'], 'input hash mismatch: '+name)
        folder = args.output/name
        folder.mkdir()
        run = subprocess.run([args.player.resolve(), '--capture', folder, module,
                              *map(str, case['lines'])], capture_output=True, text=True, timeout=900)
        require(run.returncode == 0, 'capture failed: '+run.stderr)
        ends = [list(map(int, line.split()[1:])) for line in run.stdout.splitlines()
                if line.startswith('EOF ')]
        require(len(ends) == len(case['lines']), 'missing EOF')
        for song, line in enumerate(case['lines']):
            index, channels, frames = ends[song]
            require(index == song and channels in (1, 2) and frames > 0, 'invalid EOF')
            raw, wav = folder/f'{song}.raw', folder/f'{song}.wav'
            require(raw.stat().st_size == frames*channels*2, 'short player capture')
            subprocess.run([args.asapconv.resolve(), '-o', wav, '-s', str(song), '-R', str(RATE),
                            module], check=True, timeout=120)
            with wave.open(str(wav), 'rb') as f:
                require((f.getframerate(), f.getnchannels(), f.getsampwidth()) == (RATE, channels, 2),
                        'ASAP format mismatch')
                total = f.getnframes()
                pcm = f.readframes(total)
                require(len(pcm) == total*channels*2, 'short ASAP capture')
            shared = min(total, frames)
            a = np.memmap(raw, dtype='<i2', mode='r', shape=(frames, channels))
            b = np.frombuffer(pcm, dtype='<i2').reshape(total, channels)
            rows.append(dict(module=name, module_sha256=case['sha256'], song=song, line=line,
                             player_frames=frames, asap_frames=total, compared_frames=shared,
                             player_sha256=sha(raw), asap_sha256=hashlib.sha256(pcm).hexdigest(),
                             channels=[metrics(a[:shared, ch], b[:shared, ch]) for ch in range(channels)]))
            print(name, song, 'player', frames, 'ASAP', total, 'delta', frames-total, flush=True)
        require(sha(module) == case['sha256'], 'module changed during capture')
    require(all(sha(Path(path)) == digest for path, digest in tools.items()), 'tool changed during capture')
    report = dict(diagnostic_only=True, rate=RATE, tools=tools, rows=rows)
    (args.output/'report.json').write_text(json.dumps(report, indent=2, allow_nan=False)+'\n')


if __name__ == '__main__':
    main()
