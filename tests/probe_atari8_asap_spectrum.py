#!/usr/bin/env python3
"""Compare what is heard from Atari 8-bit files in Sauti and in ASAP.

Both programs play the same files at 44100 Hz. As in
probe_atari8_vgm_spectrum.py the comparison covers the magnitude spectrum over
time, the 20 ms level curve and the pitch, never raw samples: the phase between
voices depends on the first writes and is arbitrary on a real Atari too. The two
POKEYs of a stereo file are compared separately for the same reason, and the
worse one counts.

Files that do not open, are silent in one program only, or differ in pitch are
listed as exceptions. An exception is a question, not a verdict; the examined
ones are explained in docs/ATARI8_ASAP_SPECTRUM.md.

usage: probe_atari8_asap_spectrum.py --player build/probe_maktabasauti_pcm
           --asapconv ASAPCONV [--seconds 15] [--workers 8] FILE...  (or - for a list on stdin)
"""
import argparse
import concurrent.futures as futures
import io
import os
import statistics
import subprocess
import sys
import wave

import numpy as np

from probe_atari8_vgm_spectrum import level, pitch_offset, spectrum


def reference(asapconv, name, seconds):
    raw = subprocess.run([asapconv, '-t', '%d:%02d' % divmod(seconds, 60), '-o', '-.wav', name], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
    if len(raw) < 44:
        return None
    channels = wave.open(io.BytesIO(raw)).getnchannels()
    pcm = np.frombuffer(raw[44:44 + (len(raw) - 44) // 2 * 2], '<i2').astype(float)
    return pcm[:len(pcm) // channels * channels].reshape(-1, channels)


def own(player, name, seconds):
    raw = subprocess.run([player, name, str(seconds), '44100'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout
    if len(raw) < 2:
        return None
    channels = raw[0]
    pcm = np.frombuffer(raw[1:1 + (len(raw) - 1) // (2 * channels) * 2 * channels], '<i2').astype(float)
    return pcm.reshape(-1, channels)


def judge(job):
    name, player, asapconv, seconds = job
    a, b = reference(asapconv, name, seconds), own(player, name, seconds)
    if a is None or b is None:
        return name, 'does not open in ' + ' and '.join(w for w, x in (('ASAP', a), ('Sauti', b)) if x is None)
    n = min(len(a), len(b))
    if n < 44100:
        return name, 'shorter than one second: ASAP %d, Sauti %d frames' % (len(a), len(b))
    if a.shape[1] != b.shape[1]:
        return name, 'channels: ASAP %d, Sauti %d' % (a.shape[1], b.shape[1])
    rows, quiet = [], 0
    for left, right in zip(a[:n].T, b[:n].T):
        left, right = left - left.mean(), right - right.mean()
        if left.std() < 1 and right.std() < 1:
            quiet += 1
        elif left.std() < 1 or right.std() < 1:
            return name, 'silent channel: ASAP level %.1f, Sauti level %.1f' % (left.std(), right.std())
        else:
            gain = right.std() / left.std()
            rows.append((gain, np.corrcoef(spectrum(right), spectrum(left * gain))[0, 1], np.corrcoef(level(left), level(right))[0, 1], pitch_offset(right, left)))
    if not rows:
        return name, 'silent in both'
    worst = min(rows, key=lambda r: r[1])
    return (name, *worst[:3], next((r[3] for r in rows if r[3]), 0.0))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--player', required=True)
    parser.add_argument('--asapconv', required=True)
    parser.add_argument('--seconds', type=int, default=15)
    parser.add_argument('--workers', type=int, default=8)
    parser.add_argument('files', nargs='+')
    args = parser.parse_args()
    files = [x.rstrip('\n') for x in sys.stdin if x.strip()] if args.files == ['-'] else args.files
    with futures.ProcessPoolExecutor(args.workers) as pool:
        rows = list(pool.map(judge, [(f, args.player, args.asapconv, args.seconds) for f in files], chunksize=4))
    odd, good = [r for r in rows if len(r) == 2], [r for r in rows if len(r) == 5]
    for name, why in odd:
        print('%s: %s' % (name, why))
    for name, gain, spec, lev, pitch in sorted(good, key=lambda r: (r[4] == 0, r[2])):
        if pitch or spec < 0.9:
            print('%s: spectrum %.4f, level curve %.4f, gain %.3f, pitch %+.3f' % (name, spec, lev, gain, pitch))
    if good:
        specs, levs = sorted(r[2] for r in good), sorted(r[3] for r in good)
        print('%d files, %d compared: spectrum median %.4f, 5%% %.4f, min %.4f; level curve median %.4f; pitch differs in %d; %d not compared'
              % (len(rows), len(good), statistics.median(specs), specs[len(specs) // 20], specs[0], statistics.median(levs),
                 sum(r[4] != 0 for r in good), len(odd)))
    return 0 if good else 1


if __name__ == '__main__':
    os.environ.setdefault('OMP_NUM_THREADS', '1')
    sys.exit(main())
