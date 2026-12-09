#!/usr/bin/env python3
"""Exercise the aperture/FIR candidate across the accepted YM6 clock range.

The 500 Hz-ish control is the reference amplitude for out-of-band tests.
Do not divide by point-sampled AC RMS for those tests: a tone may fold
exactly to DC or have a misleadingly small point-sampled amplitude.
"""
import argparse
import math
from pathlib import Path
import struct
import subprocess
from test_ym_antialias import ac_rms, FRAMES


def make_song(clock, period):
    # YM6, frame-major, no effects, no drums, empty text, 50 Hz.
    regs = bytearray(16)
    regs[0], regs[1] = period & 255, period >> 8
    regs[7], regs[8], regs[13] = 0x3e, 15, 0xff
    return (b"YM6!LeOnArD!" +
            struct.pack(">IIHIHIH", FRAMES, 0, 0, clock, 50, 0, 0) +
            b"\x00\x00\x00" + bytes(regs)*FRAMES + b"End!")


def render(renderer, song, out):
    r = subprocess.run([str(renderer.resolve()), str(song.resolve()), str(out.resolve())],
                       check=True, capture_output=True, text=True)
    if "clipped samples=0\n" not in r.stderr:
        raise ValueError(f"{renderer}: unexpected clipping or missing report: {r.stderr}")
    return ac_rms(out)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--point", type=Path, default=Path("build/render_decoder_ym_analog"))
    p.add_argument("--area", type=Path, default=Path("build/render_decoder_ym_area"))
    p.add_argument("--output", type=Path, default=Path("build/ym-antialias-clocks"))
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    failures = []
    cases = 0
    for clock in (100000, 1773400, 2000000, 4000000, 8000000, 16000000):
        control = max(1, round(clock/(16*500)))
        periods = sorted({max(1, round(clock/(16*f))) for f in (25000, 41667, 62500)} | {1, 2})
        periods = [p for p in periods if clock/(16*p) > 22050]
        song = a.output / f"clock-{clock}-p{control}.ym"
        song.write_bytes(make_song(clock, control))
        base = render(a.point, song, song.with_suffix(".point.wav"))
        ref = render(a.area, song, song.with_suffix(".area.wav"))
        if not base or not ref:
            raise ValueError(f"{clock}: silent control")
        gain = 20*math.log10(ref/base)
        cases += 1
        print(f"{clock} Hz | control {clock/(16*control):.3f} Hz: {gain:+.2f} dB", flush=True)
        if abs(gain) > .6:
            failures.append((clock, control, gain))
        for period in periods:
            song = a.output / f"clock-{clock}-p{period}.ym"
            song.write_bytes(make_song(clock, period))
            rms = render(a.area, song, song.with_suffix(".area.wav"))
            attenuation = 20*math.log10(max(rms, 1e-12)/ref)
            cases += 1
            print(f"  period={period:4d}, {clock/(16*period):12.3f} Hz: residual {rms:.8f}, {attenuation:+.2f} dB vs control", flush=True)
            if attenuation > -35:
                failures.append((clock, period, attenuation))
    if failures:
        for clock, period, db in failures:
            print(f"FAIL: clock={clock}, period={period}, relative RMS={db:+.2f} dB")
        raise SystemExit(1)
    print(f"PASS: {cases} clock-matrix cases, duration, clipping and RMS limits")
    print("Selected frequencies only; not a continuous alias bound or measured chip calibration.")


if __name__ == "__main__":
    main()
