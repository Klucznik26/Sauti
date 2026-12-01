#!/usr/bin/env python3
"""Probe 16-bit bass on locally generated RMT using external ASAP."""
import argparse
import subprocess
import tempfile
from pathlib import Path
from probe_atari8_rmt_driver_tuning import read_reference


def main():
    p = argparse.ArgumentParser()
    p.add_argument("fixture", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("--command", type=int, default=0, choices=range(8))
    p.add_argument("--parameter", type=lambda s: int(s, 0), default=0, choices=range(256))
    p.add_argument("--sauti", type=Path, help="optional register dump executable")
    p.add_argument("--strict", action="store_true", help="fail if any linked-bass period differs")
    p.add_argument("--frames", type=int, default=1, help="number of register snapshots per note")
    p.add_argument("--all-registers", action="store_true", help="compare every POKEY register")
    args = p.parse_args()
    if args.strict and not args.sauti:
        p.error("--strict requires --sauti")
    if not 1 <= args.frames <= 1000:
        p.error("--frames must be 1..1000")
    if args.all_registers and not args.sauti:
        p.error("--all-registers requires --sauti")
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
            reference = read_reference(args.asapscan.resolve(), path, args.frames)
            if args.sauti:
                lines = subprocess.run([str(args.sauti.resolve()), str(path), str(args.frames)],
                                       check=True, capture_output=True, text=True).stdout.splitlines()
                ours = [[int(x, 16) for x in line.split()[1:]] for line in lines]
                if len(ours) != args.frames or any(len(row) != 9 for row in ours + reference):
                    raise RuntimeError(f"incorrect trace length for note {note}")
                mismatch = next((frame for frame, (left, right) in enumerate(zip(ours, reference))
                                 if (left != right if args.all_registers else
                                     (left[0], left[2]) != (right[0], right[2]))), None)
                exact += mismatch is None
                if mismatch is None:
                    print(f"note={note:02d}: matched {args.frames} frames")
                else:
                    print(f"note={note:02d}: frame={mismatch} reference={reference[mismatch]} sauti={ours[mismatch]}")
            else:
                print(f"note={note:02d}: {reference}")
        if args.sauti:
            print(f"matched notes: {exact}/61")
            if args.strict and exact != 61:
                raise SystemExit(1)


if __name__ == "__main__":
    main()
