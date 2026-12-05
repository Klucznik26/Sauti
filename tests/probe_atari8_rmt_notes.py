#!/usr/bin/env python3
"""Measure note-to-AUDF behavior on an externally executed synthetic song."""
import argparse
import math
import re
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("fixture", type=Path)
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("--sauti", type=Path,
                        help="compiled dump_atari8_rmt_notes binary")
    parser.add_argument("--distortion", type=lambda s: int(s, 0), default=10,
                        choices=range(0, 16, 2))
    args = parser.parse_args()
    original = args.fixture.read_bytes()
    if len(original) != 6 + 0x33 or original[6:10] != b"RMT4":
        parser.error("expected the mono fixture from test_atari8_rmt_player")
    values = []
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-notes-") as tmp:
        path = Path(tmp) / "note.rmt"
        for note in range(61):
            data = bytearray(original)
            data[6 + 0x27] = 0xc0 | note
            data[6 + 0x22] = data[6 + 0x25] = args.distortion
            data[6 + 0x23] = data[6 + 0x26] = 0
            path.write_bytes(data)
            proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                    text=True)
            line = proc.stdout.readline()
            proc.stdout.close()
            err = proc.stderr.read()
            proc.stderr.close()
            proc.wait()
            match = re.match(r"\s*0\.00:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
            if not match:
                raise RuntimeError(f"reference failed at note {note}: {line!r} {err}")
            values.append(tuple(int(x, 16) for x in match.groups()))
    for note, (audf, audc) in enumerate(values):
        print(f"{note:02d} {audf:02x} {audc:02x}")
    for octave in range(1, 6):
        base_hz = 440.0 * 2 ** ((12 * (octave - 4) - 9) / 12)
        for clock in (1773447, 1789773):
            matches = 0
            for note, (audf, _) in enumerate(values):
                hz = base_hz * 2 ** (note / 12)
                expected = math.floor(clock / (56 * hz) + 0.5) - 1
                matches += 0 <= expected <= 255 and expected == audf
            print(f"C{octave} clock={clock}: {matches}/61 equal-temperament matches")
    if args.sauti:
        output = subprocess.run([str(args.sauti.resolve()), str(args.distortion)], check=True,
                                capture_output=True, text=True).stdout
        actual = [tuple(map(int,line.split()[1:])) for line in output.splitlines()]
        if len(actual) != len(values):
            raise RuntimeError("Sauti did not report all notes")
        mismatches = [(i, actual[i], values[i]) for i in range(len(values))
                      if actual[i] != values[i]]
        print(f"Sauti vs ASAP: {len(values)-len(mismatches)}/61 exact")
        print("mismatches (note, Sauti, ASAP):", mismatches)


if __name__ == "__main__":
    main()
