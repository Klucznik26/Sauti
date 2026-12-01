#!/usr/bin/env python3
"""Probe 16-bit bass on locally generated RMT using external ASAP."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path


def main():
    p = argparse.ArgumentParser()
    p.add_argument("fixture", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("--command", type=int, default=0, choices=range(8))
    p.add_argument("--parameter", type=lambda s: int(s, 0), default=0, choices=range(256))
    p.add_argument("--sauti", type=Path, help="optional register dump executable")
    p.add_argument("--strict", action="store_true", help="fail if any linked-bass period differs")
    args = p.parse_args()
    if args.strict and not args.sauti:
        p.error("--strict requires --sauti")
    original = args.fixture.read_bytes()
    if len(original) != 6+0x33 or original[6:10] != b"RMT4":
        p.error("expected mono fixture from test_atari8_rmt_player")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-bass16-") as tmp:
        path = Path(tmp) / "bass.rmt"
        exact = 0
        for note in range(61):
            data = bytearray(original)
            data[6+0x27] = 0xc0 | note
            data[6+0x22] = data[6+0x25] = (args.command << 4) | 0x06
            data[6+0x23] = data[6+0x26] = args.parameter
            data[6+0x2b] = 0xff
            data[6+0x2c] = 0
            path.write_bytes(data)
            proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            line = proc.stdout.readline()
            proc.stdout.close(); err = proc.stderr.read(); proc.stderr.close(); proc.wait()
            m = re.match(r"\s*0\.00:\s*(.*)", line)
            if not m:
                raise RuntimeError(f"reference failed {note=}: {line!r} {err}")
            reference = m.group(1).split()
            if args.sauti:
                ours = subprocess.run([str(args.sauti.resolve()), str(path), "1"],
                                      check=True, capture_output=True, text=True).stdout.split()[1:]
                expected = int(reference[0], 16) | (int(reference[2], 16) << 8)
                actual = int(ours[0], 16) | (int(ours[2], 16) << 8)
                exact += expected == actual
                print(f"note={note:02d}: reference={expected:04X} sauti={actual:04X} delta={actual-expected:+d}")
            else:
                print(f"note={note:02d}: {m.group(1)}")
        if args.sauti:
            print(f"exact frequencies: {exact}/61")
            if args.strict and exact != 61:
                raise SystemExit(1)


if __name__ == "__main__":
    main()
