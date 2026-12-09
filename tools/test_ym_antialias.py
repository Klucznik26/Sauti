#!/usr/bin/env python3
"""Audit alias suppression with original synthetic YM3 fixtures."""
import argparse
from array import array
import math
from pathlib import Path
import subprocess
import sys
import wave

RATE = 44100
FRAMES = 150


def make_song(period):
    regs = [0]*14
    regs[0], regs[1] = period & 255, period >> 8
    regs[7], regs[8], regs[13] = 0x3e, 15, 0xff
    return b"YM3!" + b"".join(bytes([v])*FRAMES for v in regs)


def ac_rms(path):
    with wave.open(str(path), "rb") as w:
        assert (w.getframerate(), w.getnchannels(), w.getsampwidth(), w.getnframes()) == (RATE, 1, 2, 3*RATE)
        w.setpos(RATE//2)
        samples = array("h")
        samples.frombytes(w.readframes(2*RATE))
        if sys.byteorder != "little":
            samples.byteswap()
        assert len(samples) == 2*RATE
        mean = sum(samples)/len(samples)
        return math.sqrt(sum((x-mean)**2 for x in samples)/len(samples))/32768


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--analog", type=Path, default=Path("build/render_decoder_ym_analog"))
    p.add_argument("--filtered", type=Path, default=Path("build/render_decoder_ym_aa"))
    p.add_argument("--area", type=Path, help="optional aperture-integrated renderer")
    p.add_argument("--output", type=Path, default=Path("build/ym-antialias"))
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    subprocess.run([str(a.filtered.resolve()), "--self-test"], check=True)
    for period in (250, 5, 4, 3, 2):
        ym = a.output / f"period-{period}.ym"
        ym.write_bytes(make_song(period))
        values = []
        frequency = 2000000/(16*period)
        print(f"\nPeriod {period}, fundamental {frequency:.3f} Hz", flush=True)
        modes = [("point", a.analog), ("filtered", a.filtered)]
        if a.area:
            modes.append(("area", a.area))
        for label, renderer in modes:
            out = a.output / f"period-{period}.{label}.wav"
            subprocess.run([str(renderer.resolve()), str(ym.resolve()), str(out.resolve())], check=True)
            values.append(ac_rms(out))
        db = 20*math.log10(max(values[1], 1e-12)/max(values[0], 1e-12))
        print(f"AC RMS point={values[0]:.8f}, filtered={values[1]:.8f}, difference={db:+.2f} dB", flush=True)
        # 500 Hz control preserves in-band level. All other fundamentals
        # and harmonics are out of band; residual AC is alias/edge error.
        if period == 250:
            assert abs(db) <= .6, db
        else:
            assert db <= -15, (period, db)
        if a.area:
            improvement = 20*math.log10(max(values[2], 1e-12)/max(values[1], 1e-12))
            total = 20*math.log10(max(values[2], 1e-12)/max(values[0], 1e-12))
            print(f"AC RMS integrated={values[2]:.8f}, vs filtered={improvement:+.2f} dB, vs point={total:+.2f} dB", flush=True)
            if period == 250:
                assert abs(total) <= .6, total
            else:
                assert improvement <= -10 and total <= -35, (period, improvement, total)
    if a.area:
        print("PASS: aperture integration, in-band control and four residual alias reduction cases")
    print("PASS: 500 Hz control and four out-of-band tone suppression cases")
    print("Finite oversampling leaves residual aliases; this is not hardware calibration.")


if __name__ == "__main__":
    main()
