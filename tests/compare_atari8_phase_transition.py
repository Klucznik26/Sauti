#!/usr/bin/env python3
"""Original NTSC two-tone excursion fixtures; external ASAP comparison."""
import argparse
import struct
import subprocess
import wave
from pathlib import Path

import numpy as np


def store(reg, val):
    return bytes((0xa9, val, 0x8d, reg, 0xd2))


def segment(addr, data):
    return struct.pack("<HH", addr, addr + len(data) - 1) + data


def fixture(channel, hold):
    init = b"".join([
        store(15, 3), store(8, 0),
        store(0, 12), store(1, 0xab if channel == 0 else 0xa0),
        store(2, 12), store(3, 0xab if channel == 1 else 0xa0),
        store(9, 0), b"\x60",
    ])
    # INC counter; load it; CMP #30; BNE skip five-byte store;
    # reload counter (A was changed by store); CMP #(30+hold);
    # BNE skip five-byte store; RTS.
    player = bytes((0xee, 0, 0x22, 0xad, 0, 0x22, 0xc9, 30, 0xd0, 5))
    player += store(2, 31)
    player += bytes((0xad, 0, 0x22, 0xc9, 30 + hold, 0xd0, 5))
    player += store(2, 12) + b"\x60"
    return (b"SAP\r\nTYPE B\r\nNTSC\r\nINIT 2000\r\nPLAYER 2100\r\nTIME 00:04\r\n"
            b"\xff\xff" + segment(0x2000, init)
            + segment(0x2100, player) + segment(0x2200, b"\x00"))


def phase(path, clock, start, count):
    with wave.open(str(path), "rb") as w:
        if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, 48000):
            raise ValueError(f"unexpected PCM: {path}")
        w.setpos(start)
        x = np.frombuffer(w.readframes(count), dtype="<i2").astype(float)
    if len(x) != count:
        raise ValueError(f"short PCM: {path}")
    z = np.dot((x - x.mean()) * np.hanning(count),
               np.exp(-2j * np.pi * (clock / 728) * np.arange(count) / 48000))
    if abs(z) < 1:
        raise ValueError(f"silent tone: {path}")
    return np.angle(z)


def relative(pair):
    return (np.degrees(pair[1] - pair[0]) + 180) % 360 - 180


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--asap", type=Path, required=True)
    p.add_argument("--renderer", type=Path, default=Path("build/render_atari8_sapb"))
    p.add_argument("--out", type=Path, default=Path("build/pokey-phase-excursion"))
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    print("hold frames | Sauti before/after (deg) | ASAP before/after (deg)", flush=True)
    for hold in (1, 2, 3, 10, 30, 60):
        result = {}
        for label, clock in (("Sauti", 1789773), ("ASAP", 1789633.338)):
            before, after = [], []
            for channel in (0, 1):
                sap = a.out / f"hold-{hold}-{channel}.sap"
                sap.write_bytes(fixture(channel, hold))
                wav = sap.with_suffix(f".{label}.wav")
                if label == "Sauti":
                    cmd = [str(a.renderer.resolve()), str(sap), str(wav),
                           "4", "0", "--frame-restart"]
                else:
                    cmd = [str(a.asap.resolve()), "-o", str(wav),
                           "-t", "00:04", "-R", "48000", "-s", "0", str(sap)]
                subprocess.run(cmd, check=True, capture_output=True, timeout=60)
                before.append(phase(wav, clock, 4800, 9600))
                after.append(phase(wav, clock, 96000, 48000))
            result[label] = (relative(before), relative(after))
        print(f"{hold:11} | {result['Sauti'][0]:+8.2f} / {result['Sauti'][1]:+8.2f}"
              f" | {result['ASAP'][0]:+8.2f} / {result['ASAP'][1]:+8.2f}", flush=True)


if __name__ == "__main__":
    main()
