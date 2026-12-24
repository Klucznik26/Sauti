#!/usr/bin/env python3
"""Judge the sound of a finished VGM corpus run against independent libvgm.

Input: the output directory of probe_atari8_vgm_corpus.py at 44100 Hz. Raw
sample correlation says nothing here (STIMER polarity, DAC curve and the output
coupling differ by design), so this compares what is heard: the magnitude
spectrum over time, the pitch and the 20 ms level curve. One gain per song is allowed,
no time shift. The level curve is judged by its median only: libvgm folds
tones above the audible range back into it, Sauti filters them out.
"""
import argparse
import json
from pathlib import Path
import statistics
import wave

import numpy as np

SPECTRUM_EACH, SPECTRUM_MEDIAN, LEVEL_MEDIAN = 0.88, 0.96, 0.97


def spectrum(pcm):
    frames = pcm[:len(pcm) // 1024 * 1024].reshape(-1, 1024) * np.hanning(1024)
    bins = np.abs(np.fft.rfft(frames))[:, 1:401]
    return np.log1p(bins.reshape(len(bins), 40, 10).sum(2)).ravel()


def pitch_offset(own, other):
    """Shift, in semitones, at which the two fine spectra agree best (grid: 1/8 semitone)."""
    size, grid = 8192, 440 * 2 ** (np.arange(-120, 360) / 96)
    axis = np.fft.rfftfreq(size, 1 / 44100)

    def notes(pcm):
        frames = pcm[:len(pcm) // size * size].reshape(-1, size)[:400] * np.hanning(size)
        return np.log1p(np.array([np.interp(grid, axis, row) for row in np.abs(np.fft.rfft(frames))]))
    a, b = notes(own), notes(other)
    return max((np.corrcoef(a[:, max(k, 0):len(grid) + min(k, 0)].ravel(), b[:, max(-k, 0):len(grid) - max(k, 0)].ravel())[0, 1], k / 8)
               for k in range(-16, 17))[1]


def level(pcm):
    step = np.diff(pcm)
    return np.sqrt((step[:len(step) // 882 * 882].reshape(-1, 882) ** 2).mean(1))


def compare(folder):
    info = json.loads((folder / 'result.json').read_text())
    if info['rate'] != 44100:
        raise ValueError('run the corpus at --rate 44100')
    own = np.fromfile(folder / 'expanded.raw', '<i2').astype(float).reshape(-1, info['channels']).mean(1)
    with wave.open(str(folder / 'libvgm.wav'), 'rb') as w:
        other = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype(float).reshape(-1, 2).mean(1)
    if len(own) != len(other):
        raise ValueError(f'different lengths: {folder}')
    own, other = own - own.mean(), other - other.mean()
    gain = own.std() / other.std()
    return (Path(info['source']['file']).name, info['extra_loops'], len(own) / 44100, gain,
            np.corrcoef(spectrum(own), spectrum(other * gain))[0, 1], np.corrcoef(level(own), level(other))[0, 1], pitch_offset(own, other))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('results', type=Path)
    folders = sorted(p.parent for p in parser.parse_args().results.glob('*/result.json'))
    if not folders:
        raise SystemExit('FAIL: no corpus results')
    rows = [compare(folder) for folder in folders]
    for row in rows:
        print('%-10s loops %d %7.2f s gain %.3f spectrum %.4f level %.4f pitch %+.3f' % row)
    low, middle, curve = min(r[4] for r in rows), statistics.median(r[4] for r in rows), statistics.median(r[5] for r in rows)
    good = low >= SPECTRUM_EACH and middle >= SPECTRUM_MEDIAN and curve >= LEVEL_MEDIAN and not any(r[6] for r in rows)
    print('%s: %d runs, spectrum median %.4f lowest %.4f, level median %.4f, off pitch %d' % ('PASS' if good else 'FAIL', len(rows), middle, low, curve, sum(r[6] != 0 for r in rows)))
    raise SystemExit(0 if good else 1)


if __name__ == '__main__':
    main()
