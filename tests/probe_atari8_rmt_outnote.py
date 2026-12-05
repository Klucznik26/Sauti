#!/usr/bin/env python3
"""Compare silent out-of-range notes and modulation with external ASAP."""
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
    total = 0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-outnote-") as tmp:
        path = Path(tmp) / "test.rmt"
        for channel in range(4):
            for distortion in (0, 6, 10, 12, 14):
                for porta in (0, 1):
                    for delay, shift, vibrato in ((0, 0, 0), (1, 2, 0), (1, 0, 3)):
                        data = bytearray(original)
                        data[6+0x2b:6+0x2f] = bytes([255]*4)
                        data[6+0x2b+channel] = 0
                        data[6+0x27] = 0xd8
                        data[6+0x22] = data[6+0x25] = 0x70 | distortion | porta
                        data[6+0x23] = data[6+0x26] = 255
                        data[6+0x1c:6+0x1f] = bytes((delay, vibrato, shift))
                        path.write_bytes(data)
                        ours = subprocess.run([str(args.sauti_dump.resolve()), str(path), "4"],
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
                            if not match or left.split()[1:] != match.group(1).split():
                                raise RuntimeError(f"{channel=} {distortion=} {porta=} {delay=} "
                                                   f"{shift=} {vibrato=} {tick=}: "
                                                   f"{left!r} != {right!r} {error}")
                            total += 1
    print(f"matched {total}/{total} register rows")


if __name__ == "__main__":
    main()
