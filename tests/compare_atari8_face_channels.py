#!/usr/bin/env python3
"""Diagnostic isolation for the known independent-channel Face SAP-B trace."""
import argparse
import subprocess
import wave
from pathlib import Path

import numpy as np


def pcm(path):
    with wave.open(str(path), "rb") as w:
        if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, 48000):
            raise ValueError(f"unexpected PCM format: {path}")
        return np.frombuffer(w.readframes(w.getnframes()), dtype="<i2")


def rms(x):
    n = len(x) // 48000
    return np.sqrt(np.mean(x[:n*48000].reshape(n, 48000).astype(float)**2, axis=1))


def corr(a, b):
    if len(a) < 2 or np.std(a) == 0 or np.std(b) == 0:
        return float("nan")
    return np.corrcoef(a,b)[0,1]


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    if r.returncode:
        raise RuntimeError(f"{cmd}: {r.stderr}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("sap", type=Path)
    p.add_argument("events", type=Path)
    p.add_argument("--asap", type=Path, required=True)
    p.add_argument("--renderer", type=Path, default=Path("build/render_atari8_sapb"))
    p.add_argument("--out", type=Path, default=Path("build/face-channels"))
    a = p.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    events = []
    for line in a.events.read_text().splitlines():
        cycle, address, value = line.split()
        cycle, address, value = int(cycle), int(address,16), int(value,16)
        if not 0xd200 <= address <= 0xd208 or (address == 0xd208 and value != 0):
            raise ValueError("requires independent audio channels, AUDCTL=0")
        events.append((cycle,address,value))
    if len(events) != 147976:
        raise ValueError("expected the validated Face of the Galaxy timeline")
    print("Channel | RMS r 1--345s | RMS r 335--345s", flush=True)
    phase = {}
    # Six stable frames around 339.5s; keep the measurement inside them.
    start = round(20343 * 29868 / 1789773 * 48000)
    stop = round(20347 * 29868 / 1789773 * 48000)
    for ch in (2,4,3,1):
        path = a.out / f"channel-{ch}.txt"
        with path.open("w") as f:
            for cycle, addr, value in events:
                if addr in (0xd201,0xd203,0xd205,0xd207) and (addr-0xd201)//2+1 != ch:
                    value &= 0xf0
                f.write(f"{cycle} {addr:04X} {value:02X}\n")
        sw = a.out / f"channel-{ch}-sauti.wav"
        aw = a.out / f"channel-{ch}-asap.wav"
        run([str(a.renderer.resolve()), str(a.sap), str(sw), "345730", "0",
             "--milliseconds", "--frame-restart", f"--replay-writes={path}"])
        run([str(a.asap.resolve()), "-o", str(aw), "-t", "05:45.730", "-R", "48000",
             "-s", "0", "-m", ",".join(str(i) for i in range(1,5) if i != ch), str(a.sap)])
        s, r = pcm(sw), pcm(aw)
        sr, ar = rms(s), rms(r)
        if min(len(sr),len(ar)) < 345:
            raise ValueError("short output")
        print(f"{ch:7} | {corr(sr[1:345],ar[1:345]):+.6f} | {corr(sr[335:345],ar[335:345]):+.6f}",flush=True)
        if ch in (2,4):
            for name,x,clock in (("Sauti",s,1789773),("ASAP",r,1789633.338)):
                block = x[start:stop].astype(float)
                tone = clock / (56 * (0xb6+1))
                z = np.dot((block-block.mean()) * np.hanning(len(block)),
                           np.exp(-2j*np.pi*tone*np.arange(len(block))/48000))
                phase[name,ch] = np.angle(z)
    for name in ("Sauti","ASAP"):
        delta = (np.degrees(phase[name,4]-phase[name,2])+180)%360-180
        print(f"{name}: phase channel 4 minus 2 near frame 20343: {delta:+.2f} deg")


if __name__ == "__main__":
    main()
