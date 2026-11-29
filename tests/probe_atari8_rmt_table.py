#!/usr/bin/env python3
"""Probe RMT instrument table steps using synthetic modules and ASAP."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path


def fixture(original, control, first, second, command):
    data = bytearray(original)
    data.insert(6 + 0x21, second)
    m = memoryview(data)[6:]
    data[4] += 1
    m[14] += 1
    m[0x12] += 1
    m[0x14] += 1
    m[0x16] += 1
    m[0x17] += 1
    m[0x18] = control
    m[0x20] = first
    m[0x23] = m[0x26] = (command << 4) | 0x0a
    m[0x24] = m[0x27] = 0
    m[0x28] = 0xc0 | 24
    m[0x32] += 1
    del m
    return data


def main():
    p = argparse.ArgumentParser()
    p.add_argument("fixture", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("--first", type=int, default=0)
    p.add_argument("--second", type=int, default=12)
    p.add_argument("--sauti", type=Path)
    args = p.parse_args()
    matched = 0
    mismatches = []
    original = args.fixture.read_bytes()
    if len(original) != 6 + 0x33 or original[6:10] != b"RMT4":
        p.error("expected fixture from test_atari8_rmt_player")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-table-") as tmp:
        path = Path(tmp) / "table.rmt"
        for control in (0, 1, 2, 0x40, 0x80, 0xc0):
            for command in (0, 1, 2, 3, 4, 7):
                path.write_bytes(fixture(original, control, args.first, args.second, command))
                proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                lines = [proc.stdout.readline() for _ in range(12)]
                proc.stdout.close()
                err = proc.stderr.read()
                proc.stderr.close()
                proc.wait()
                values = []
                for line in lines:
                    m = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                    if not m:
                        raise RuntimeError(f"reference failed: {line!r} {err}")
                    values.append("/".join(m.groups()))
                print(f"control={control:02x} command={command}: {' '.join(values)}")
                if args.sauti:
                    actual = subprocess.run([str(args.sauti.resolve()), str(control),
                                             str(args.first), str(args.second), str(command)],
                                            check=True, text=True, capture_output=True).stdout.splitlines()
                    if len(actual) != len(values):
                        raise RuntimeError(f"incomplete Sauti output: {actual}")
                    for tick, (ours, reference) in enumerate(zip(actual, values)):
                        if ours == reference.upper():
                            matched += 1
                        else:
                            mismatches.append((control, command, tick, ours, reference))
    if args.sauti:
        print(f"Sauti vs reference: {matched}/432 register pairs match")
        print("mismatches (control, command, tick, Sauti, reference):", mismatches)


if __name__ == "__main__":
    main()
