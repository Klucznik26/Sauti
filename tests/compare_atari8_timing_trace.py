#!/usr/bin/env python3
"""Locate the first CPU/register divergence caused by experimental slow timing."""
import argparse
import subprocess
from itertools import zip_longest
from pathlib import Path


def trace(exe, src, song, count, experimental):
    cmd = [str(exe.resolve()), str(src), str(song), "frame-restart",
           "0", str(count), "--writes"]
    if experimental:
        cmd.append("--experimental-slow-irq")
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    if r.returncode:
        raise RuntimeError(r.stderr.strip() or f"trace exit {r.returncode}")
    lines = r.stdout.splitlines()
    bounds = [line.split("\t") for line in lines if line.startswith("B\t")]
    writes = [line.split("\t") for line in lines if line.startswith("W\t")]
    end = next((line for line in lines if line.startswith("# events=")), "")
    if len(bounds) != count + 1 or not end:
        raise RuntimeError("incomplete boundary trace")
    return bounds, writes, end


def compare(label, a, b, key):
    for i, (x, y) in enumerate(zip_longest(a, b)):
        if x is None or y is None or key(x) != key(y):
            print(f"  {label}: first difference at row {i}")
            print("    legacy:", key(x) if x is not None else "end")
            print("    slow:  ", key(y) if y is not None else "end")
            return
    print(f"  {label}: identical in captured {len(a)} rows")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("archive", type=Path)
    p.add_argument("--trace", type=Path, default=Path("build/trace_atari8_sapb"))
    p.add_argument("--count", type=int, default=500)
    a = p.parse_args()
    if not 1 <= a.count <= 10000:
        p.error("count must be 1..10000")
    for name, song in [("Get_Lucky.sap", 0), ("Microx.sap", 3)]:
        paths = sorted(a.archive.rglob(name))
        if len(paths) != 1:
            p.error(f"expected one {name}, found {len(paths)}")
        print(f"{name} song={song}", flush=True)
        old, w0, end0 = trace(a.trace, paths[0], song, a.count, False)
        new, w1, end1 = trace(a.trace, paths[0], song, a.count, True)
        print(" ", end0)
        print(" ", end1)
        compare("CPU/clock at interval boundaries", old, new, lambda x: x[1:12])
        compare("POKEY register snapshots", old, new,
                lambda x: [x[1]] + [x[i:i+3] for i in range(12, len(x), 7)])
        compare("POKEY IRQ pending at boundaries", old, new,
                lambda x: [x[1]] + x[15::7])
        compare("POKEY waveform latch snapshots", old, new,
                lambda x: [x[1]] + x[17::7])
        compare("write address/value sequence", w0, w1, lambda x: x[3:5])
        compare("write timing/sequence", w0, w1, lambda x: x[1:5])
        if "capped=1" in end0 or "capped=1" in end1:
            print("  WARNING: write comparison only covers capped prefix")
    print("Diagnostic comparison, not audio fidelity certification.")


if __name__ == "__main__":
    main()
