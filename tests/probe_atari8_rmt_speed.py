#!/usr/bin/env python3
"""Inspect instrument-speed handling using an external ASAP installation."""
import argparse
import subprocess
import tempfile
from pathlib import Path


def main():
    p = argparse.ArgumentParser()
    p.add_argument("fixture", type=Path)
    p.add_argument("asapconv", type=Path)
    p.add_argument("asapscan", type=Path)
    p.add_argument("--trace", type=Path,
                   help="optional compiled trace_atari8_sap_memory tool")
    args = p.parse_args()
    original = args.fixture.read_bytes()
    if len(original) != 6 + 0x33 or original[6:10] != b"RMT4":
        p.error("expected fixture from test_atari8_rmt_player")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-speed-") as tmp:
        module = Path(tmp) / "speed.rmt"
        sap = Path(tmp) / "speed.sap"
        for speed in range(1, 5):
            data = bytearray(original)
            data[12] = speed
            module.write_bytes(data)
            converted = subprocess.run([str(args.asapconv), "-o", str(sap), str(module)],
                                       capture_output=True, text=True)
            if converted.returncode:
                print(f"speed {speed}: conversion failed: {converted.stderr.strip()}")
                continue
            header = sap.read_bytes().split(b"\xff\xff", 1)[0]
            tags = [line.decode("ascii") for line in header.splitlines()
                    if line.startswith((b"FASTPLAY ", b"TYPE "))]
            proc = subprocess.Popen([str(args.asapscan), "-d", str(module)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                    text=True)
            lines = [proc.stdout.readline().strip() for _ in range(5)]
            proc.stdout.close()
            err = proc.stderr.read()
            proc.stderr.close()
            proc.wait()
            if any(not line for line in lines):
                raise RuntimeError(f"asapscan failed for speed {speed}: {err}")
            print(f"speed {speed}: {', '.join(tags)}")
            print("\n".join(lines))
            if args.trace:
                trace = subprocess.run([str(args.trace), str(sap), "0", "0x280", "12", "12"],
                                       check=True, capture_output=True, text=True)
                print("track offsets by player call:",
                      " ".join(line.split("\t")[9] for line in trace.stdout.splitlines()))
                trace = subprocess.run([str(args.trace), str(sap), "0", "0x2c0", "1", "12"],
                                       check=True, capture_output=True, text=True)
                print("envelope offsets by player call:",
                      " ".join(line.split("\t")[1] for line in trace.stdout.splitlines()))


if __name__ == "__main__":
    main()
