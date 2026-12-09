#!/usr/bin/env python3
"""Compare classic and analog YM renders; diagnostic tools only.

No third-party packages. Original radix-2 FFT and Hann-window band estimates.
Spectral energy describes rendered PCM, not hardware fidelity or alias energy.
"""
import argparse
from array import array
import cmath
import math
from pathlib import Path
import subprocess
import sys
import wave

N = 4096
BANDS = (200, 2000, 10000, 18000)
WINDOW = tuple(0.5 - 0.5 * math.cos(2 * math.pi * i / (N-1)) for i in range(N))
TWIDDLES = tuple(cmath.exp(-2j * math.pi * i / N) for i in range(N//2))
REVERSED = tuple(int(f"{i:012b}"[::-1], 2) for i in range(N))


def read_samples(w, count):
    data = array("h")
    data.frombytes(w.readframes(count))
    if sys.byteorder != "little":
        data.byteswap()
    return data


def band_energy(samples, rate):
    mean = sum(samples) / N
    z = [complex((samples[i]-mean)*WINDOW[i]) for i in REVERSED]
    size = 2
    while size <= N:
        half, stride = size//2, N//size
        for start in range(0, N, size):
            for j in range(half):
                a, b = start+j, start+j+half
                t = z[b]*TWIDDLES[j*stride]
                z[a], z[b] = z[a]+t, z[a]-t
        size *= 2
    bands = [0.0]*5
    for i in range(1, N//2+1):
        f = i*rate/N
        b = sum(f >= limit for limit in BANDS)
        bands[b] += abs(z[i])**2 * (1 if i == N//2 else 2)
    return bands


def measure(path):
    with wave.open(str(path), "rb") as w:
        if w.getnchannels() != 1 or w.getsampwidth() != 2 or w.getcomptype() != "NONE":
            raise ValueError(f"{path}: expected mono PCM16")
        rate, frames = w.getframerate(), w.getnframes()
        if not frames or rate != 44100:
            raise ValueError(f"{path}: expected nonempty 44100 Hz audio")
        count = total = squares = peak = rails = 0
        while count < frames:
            block = read_samples(w, min(65536, frames-count))
            if not block:
                raise ValueError(f"{path}: truncated PCM")
            count += len(block)
            total += sum(block)
            squares += sum(v*v for v in block)
            peak = max(peak, max(abs(v) for v in block))
            rails += sum(abs(v) >= 32767 for v in block)
        dc = total/frames/32768
        rms = math.sqrt(squares/frames)/32768
        ac = math.sqrt(max(0.0, rms*rms-dc*dc))
        windows = min(64, frames//N)
        energy = [0.0]*5
        for k in range(windows):
            offset = (frames-N)*k//max(1, windows-1)
            w.setpos(offset)
            block = read_samples(w, N)
            if len(block) != N:
                raise ValueError(f"{path}: truncated FFT window")
            for b, value in enumerate(band_energy(block, rate)):
                energy[b] += value
        power = sum(energy)
        return frames, dc, rms, ac, peak/32768, rails, [
            100*v/power if power else 0.0 for v in energy
        ], windows


def describe(name, result):
    frames, dc, rms, ac, peak, rails, bands, windows = result
    print(f"  {name:7s}: {frames} samples, DC={dc:+.7f}, RMS={rms:.7f}, "
          f"AC_RMS={ac:.7f}, peak={peak:.7f}, PCM rails={rails}")
    print(f"    AC spectrum % ({windows} Hann windows): " +
          " ".join(f"{v:.2f}" for v in bands))


def self_test():
    for frequency, band in [(100, 0), (1000, 1), (5000, 2), (15000, 3), (20000, 4)]:
        signal = [10000*math.sin(2*math.pi*frequency*i/44100)+1234 for i in range(N)]
        e = band_energy(signal, 44100)
        assert e[band]/sum(e) > .99, (frequency, e)
    assert sum(band_energy([1234]*N, 44100)) == 0
    print("PASS: synthetic spectrum bands and DC rejection")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--classic", type=Path, default=Path("build/render_decoder_ym"))
    p.add_argument("--analog", type=Path, default=Path("build/render_decoder_ym_analog"))
    p.add_argument("--output", type=Path, default=Path("build/ym-analog-ab"))
    p.add_argument("--self-test", action="store_true")
    p.add_argument("songs", type=Path, nargs="*")
    a = p.parse_args()
    if a.self_test:
        self_test()
    if not a.songs:
        if a.self_test:
            return
        p.error("provide at least one supported YM song")
    a.output.mkdir(parents=True, exist_ok=True)
    print("Spectrum bands: <200 Hz / 200-2000 / 2-10 kHz / 10-18 kHz / >=18 kHz")
    for i, song in enumerate(a.songs, 1):
        stem = f"{i:02d}-{song.stem}"
        print(f"\n=== {song.name} ===", flush=True)
        results = []
        for name, renderer in [("classic", a.classic), ("analog", a.analog)]:
            out = a.output / f"{stem}.{name}.wav"
            subprocess.run([str(renderer.resolve()), str(song.resolve()), str(out.resolve())], check=True)
            result = measure(out)
            describe(name, result)
            results.append(result)
        if results[0][0] != results[1][0]:
            raise ValueError(f"{song}: sample count mismatch")
        if results[0][3] and results[1][3]:
            print(f"  Analog/classic AC RMS: {20*math.log10(results[1][3]/results[0][3]):+.2f} dB")
    print(f"\nWAVs for listening: {a.output}")
    print("No gain matching or time alignment applied. PCM rail count is not a pre-quantization clipping measurement.")
    print("Band energy is diagnostic only: high-frequency energy is not necessarily aliasing.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, EOFError, ValueError, wave.Error, subprocess.CalledProcessError) as exc:
        print(f"YM A/B failed: {exc}", file=sys.stderr)
        sys.exit(1)
