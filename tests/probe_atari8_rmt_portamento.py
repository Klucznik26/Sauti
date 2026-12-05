#!/usr/bin/env python3
"""Compare generated three-step portamento fixtures with an external ASAP."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("fixture", type=Path)
    parser.add_argument("asapscan", type=Path)
    parser.add_argument("sauti_dump", type=Path)
    args = parser.parse_args()
    original = args.fixture.read_bytes()
    if len(original) != 6 + 0x33 or original[6:10] != b"RMT4":
        parser.error("expected mono fixture from test_atari8_rmt_player")
    total = matched = 0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-portamento-") as directory:
        path = Path(directory) / "test.rmt"
        # These two notes have identical independent and reference tuning.
        for note, transpose in ((24, 11), (35, -11)):
            for parameter in (0x00, 0x01, 0x12, 0x23, 0x31, 0xf2):
                data = bytearray(original)
                data[6+0x27:6+0x27] = bytes(3)
                data[4] += 3
                data[6+0x12] = 0x2a
                data[6+14] = 0x2e
                data[6+0x16] = 19
                data[6+0x17] = 16
                data[6+0x21:6+0x2a] = bytes((255, 0x5b, 0, 255, 0x3b,
                                               transpose & 255, 255, 0x5b, parameter))
                data[6+0x2a] = 0xc0 | note
                data[6+0x34] = 0x2e
                path.write_bytes(data)
                ours = subprocess.run([str(args.sauti_dump.resolve()), str(path), "6"],
                                      capture_output=True, text=True, check=True).stdout.splitlines()
                ref = subprocess.Popen([str(args.asapscan.resolve()), "-d", str(path)],
                                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                lines = [ref.stdout.readline() for _ in ours]
                ref.stdout.close()
                error = ref.stderr.read()
                ref.stderr.close()
                ref.wait()
                for tick, (left, right) in enumerate(zip(ours, lines)):
                    match = re.match(r"\s*[0-9.]+:\s*(.*)", right)
                    if not match:
                        raise RuntimeError(f"missing reference at {tick}: {error}")
                    expected = match.group(1).split()
                    actual = left.split()[1:]
                    total += 1
                    if actual == expected:
                        matched += 1
                    else:
                        print(f"note={note} transpose={transpose} parameter={parameter:02x} "
                              f"tick={tick}: {actual} != {expected}")
    print(f"matched {matched}/{total} register rows")
    if matched != total:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
