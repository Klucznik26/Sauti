#!/usr/bin/env python3
"""Probe delayed instrument modulation on synthetic RMT via external ASAP."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path


def main():
    p = argparse.ArgumentParser()
    p.add_argument("fixture", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("--sauti", type=Path)
    args = p.parse_args()
    original = args.fixture.read_bytes()
    if len(original) != 6 + 0x33 or original[6:10] != b"RMT4":
        p.error("expected the mono fixture from test_atari8_rmt_player")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-modulation-") as tmp:
        path = Path(tmp) / "modulation.rmt"
        for delay in (0, 1, 2, 4):
            for shift in (0, 1, 0xff):
                data = bytearray(original)
                data[6+0x27] = 0xc0 | 24
                data[6+0x1c] = delay
                data[6+0x1d] = 0
                data[6+0x1e] = shift
                data[6+0x22] = data[6+0x25] = 0x0a
                data[6+0x23] = data[6+0x26] = 0
                path.write_bytes(data)
                proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                lines = [proc.stdout.readline() for _ in range(12)]
                proc.stdout.close()
                err = proc.stderr.read()
                proc.stderr.close()
                proc.wait()
                values = []
                for line in lines:
                    match = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                    if not match:
                        raise RuntimeError(f"reference failed: {line!r} {err}")
                    values.append("/".join(match.groups()))
                print(f"delay={delay} shift={shift:02x}: {' '.join(values)}")
                if args.sauti:
                    output = subprocess.run([str(args.sauti.resolve()), str(delay), str(shift),
                                             "0", "0", "12"], check=True,
                                            capture_output=True, text=True).stdout.splitlines()
                    if output != [v.upper() for v in values]:
                        raise RuntimeError(f"mismatch {delay=} {shift=}: {output} != {values}")
        for command in (0, 1, 2, 4, 6, 7):
            data = bytearray(original)
            data[6+0x27] = 0xc0 | 24
            data[6+0x1c] = 2; data[6+0x1d] = 0; data[6+0x1e] = 1
            data[6+0x22] = data[6+0x25] = (command << 4) | 0x0a
            data[6+0x23] = data[6+0x26] = 0x80 if command == 7 else 2
            path.write_bytes(data)
            proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            lines = [proc.stdout.readline() for _ in range(6)]
            proc.stdout.close(); err = proc.stderr.read(); proc.stderr.close(); proc.wait()
            if any(not line for line in lines):
                raise RuntimeError(f"reference failed: {err}")
            print(f"mixed delay=2 shift=1 command={command}:", " | ".join(x.strip() for x in lines))
            if args.sauti:
                reference = []
                for line in lines:
                    m = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                    if not m:
                        raise RuntimeError(f"unexpected output: {line!r}")
                    reference.append("/".join(m.groups()).upper())
                param = 0x80 if command == 7 else 2
                output = subprocess.run([str(args.sauti.resolve()), "2", "1", str(command),
                                         str(param), "6"], check=True, capture_output=True,
                                        text=True).stdout.splitlines()
                if output != reference:
                    raise RuntimeError(f"mixed mismatch: {command=} {output} != {reference}")
        for delay in (0, 1, 2, 4):
            for vibrato in (1, 2, 3):
                data = bytearray(original)
                data[6+0x27] = 0xc0 | 24
                data[6+0x1c] = delay; data[6+0x1d] = vibrato; data[6+0x1e] = 0
                data[6+0x22] = data[6+0x25] = 0x0a
                data[6+0x23] = data[6+0x26] = 0
                path.write_bytes(data)
                proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                lines = [proc.stdout.readline() for _ in range(20)]
                proc.stdout.close(); err = proc.stderr.read(); proc.stderr.close(); proc.wait()
                values = []
                for line in lines:
                    match = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                    if not match:
                        raise RuntimeError(f"reference failed: {line!r} {err}")
                    values.append("/".join(match.groups()))
                print(f"vibrato={vibrato} delay={delay}: {' '.join(values)}")
                if args.sauti:
                    output = subprocess.run([str(args.sauti.resolve()), str(delay), "0", "0", "0",
                                             "20", str(vibrato)], check=True,
                                            capture_output=True, text=True).stdout.splitlines()
                    if output != [v.upper() for v in values]:
                        raise RuntimeError(f"vibrato mismatch {delay=} {vibrato=}: {output} != {values}")
        for vibrato in (1, 2, 3):
            for shift in (1, 0xff):
                for command in (0, 1, 2, 4, 6, 7):
                    data = bytearray(original)
                    data[6+0x27] = 0xc0 | 24
                    data[6+0x1c] = 2; data[6+0x1d] = vibrato; data[6+0x1e] = shift
                    data[6+0x22] = data[6+0x25] = (command << 4) | 0x0a
                    param = 0x80 if command == 7 else 2
                    data[6+0x23] = data[6+0x26] = param
                    path.write_bytes(data)
                    proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                    lines = [proc.stdout.readline() for _ in range(8)]
                    proc.stdout.close(); err = proc.stderr.read(); proc.stderr.close(); proc.wait()
                    reference = []
                    for line in lines:
                        m = re.match(r"\s*[0-9.]+:\s+([0-9A-Fa-f]{2})\s+([0-9A-Fa-f]{2})", line)
                        if not m:
                            raise RuntimeError(f"reference failed: {line!r} {err}")
                        reference.append("/".join(m.groups()).upper())
                    if args.sauti:
                        actual = subprocess.run([str(args.sauti.resolve()), "2", str(shift),
                                                 str(command), str(param), "8", str(vibrato)],
                                                check=True, capture_output=True, text=True).stdout.splitlines()
                        if actual != reference:
                            raise RuntimeError(f"mixed vibrato mismatch {vibrato=} {shift=} {command=}: {actual} != {reference}")
    if args.sauti:
        print("PASS: 708 delayed-modulation and vibrato register pairs match")


if __name__ == "__main__":
    main()
