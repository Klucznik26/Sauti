#!/usr/bin/env python3
"""Independent PCM probe via full AltirraSDL AUDIO_RECORD (not BridgeServer).
External SDK and emulator required. No reference code or audio is bundled.
"""
import argparse
import array
import statistics
import sys
import tempfile
import wave
from pathlib import Path

from altirra_bridge import AltirraBridge


def capture(a, path):
    info = a._cmd_ok(f"AUDIO_RECORD start path={path}")
    try:
        if info.get("pal") is not False:
            raise RuntimeError("This probe requires NTSC")
        a.frame(60)
        a.clock()
    finally:
        a._cmd_ok("AUDIO_RECORD stop")
    with wave.open(str(path), "rb") as w:
        if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, 44100):
            raise RuntimeError("Unexpected reference WAV format")
        n = w.getnframes()
        if n < 22050:
            raise RuntimeError(f"Too few recorded frames: {n}")
        w.setpos(n // 4)
        samples = array.array("h")
        samples.frombytes(w.readframes(n // 2))
        if sys.byteorder != "little":
            samples.byteswap()
        return statistics.pstdev(samples)


def volume(a, ch, value):
    a.hwpoke(0xD201 + 2 * ch, 0xA0 | value)


def exact_step(a, n):
    a.cycles(n)
    clock = a.clock()
    if not clock["step_completed"] or clock["step_elapsed"] != n:
        raise RuntimeError(f"Incomplete cycle step: {clock}")


def frequency_boundary(a, wav):
    # One longer half-period (26 instead of 13 slow ticks) in CH2
    # inverts the eventual relative phase. Restoring AUDF before the
    # next reload distinguishes capture of the temporary value.
    for delay in range(350, 366):
        a.hwpoke(0xD20E, 0)
        a.hwpoke(0xD20F, 0)
        a.hwpoke(0xD208, 0)
        for ch in range(4):
            a.hwpoke(0xD200 + 2 * ch, 12)
            volume(a, ch, 3 if ch < 2 else 0)
        a.hwpoke(0xD209, 0)
        exact_step(a, 400)
        a.hwpoke(0xD20F, 3)
        exact_step(a, delay)
        a.hwpoke(0xD202, 25)
        exact_step(a, 500 - delay)
        a.hwpoke(0xD202, 12)
        exact_step(a, 2000)
        both = capture(a, wav)
        volume(a, 1, 0)
        single = capture(a, wav)
        if single < 1:
            raise RuntimeError("Single-channel reference is silent")
        print(f"AUDF delay={delay} ratio={both/(2*single):.6f}", flush=True)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("token_file")
    p.add_argument("--frequency-boundary", action="store_true")
    args = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="sauti-pokey-phase-") as tmp:
        wav = Path(tmp) / "probe.wav"
        with AltirraBridge.from_token_file(args.token_file) as a:
            a.pause()
            a.boot_bare()
            if args.frequency_boundary:
                frequency_boundary(a, wav)
                return
            for ch1, ch2 in [(0, 1), (1, 3)]:
                for hold in [1, 2, 3, 5, 10, 30, 60]:
                    a.hwpoke(0xD20E, 0)
                    a.hwpoke(0xD20F, 3)
                    a.hwpoke(0xD208, 0)
                    for ch in range(4):
                        a.hwpoke(0xD200 + 2 * ch, 12)
                        volume(a, ch, 3 if ch in (ch1, ch2) else 0)
                    a.hwpoke(0xD209, 0)
                    a.frame(2)
                    a.clock()
                    before = capture(a, wav)

                    # Only volume changes; AUDF, distortion and STIMER untouched.
                    volume(a, ch2, 0)
                    n = 29868 * hold
                    a.cycles(n)
                    clock = a.clock()
                    if not clock["step_completed"] or clock["step_elapsed"] != n:
                        raise RuntimeError(f"Incomplete mute interval: {clock}")
                    volume(a, ch2, 3)
                    after = capture(a, wav)

                    volume(a, ch2, 0)
                    single = capture(a, wav)
                    if single < 1:
                        raise RuntimeError("Single-channel reference is silent")
                    print(f"CH{ch1+1}+CH{ch2+1} hold={hold:2} "
                          f"before={before/(2*single):.6f} "
                          f"after={after/(2*single):.6f} "
                          f"single_RMS={single:.2f}", flush=True)


if __name__ == "__main__":
    main()
