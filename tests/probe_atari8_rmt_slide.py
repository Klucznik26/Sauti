#!/usr/bin/env python3
"""Probe RMT volume slide on original synthetic instruments using ASAP."""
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
        p.error("expected fixture from test_atari8_rmt_player")
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-slide-") as tmp:
        path = Path(tmp) / "slide.rmt"
        for slide in (0, 0x10, 0x40, 0x80, 0xff):
            for minimum in (0, 4, 12):
              for track, envelope in ((15, 15), (7, 15), (15, 8), (7, 8)):
                data = bytearray(original)
                data[6 + 0x1a] = slide
                data[6 + 0x1b] = minimum << 4
                data[6 + 0x27] = (track & 3) << 6
                data[6 + 0x28] = track >> 2
                data[6 + 0x21] = data[6 + 0x24] = envelope * 17
                path.write_bytes(data)
                proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                        text=True)
                lines = [proc.stdout.readline() for _ in range(40)]
                proc.stdout.close()
                err = proc.stderr.read()
                proc.stderr.close()
                proc.wait()
                values = []
                for line in lines:
                    match = re.match(r"\s*[0-9.]+:\s+[0-9A-Fa-f]{2}\s+([0-9A-Fa-f]{2})", line)
                    if not match:
                        raise RuntimeError(f"reference failed: {line!r} {err}")
                    values.append(int(match.group(1), 16) & 15)
                expected = []
                for i in range(40):
                    scale = max(min(minimum, track) * 256,
                                track * 256 - slide * max(0, i - 1))
                    level = min(15, (scale + 127) // 256)
                    expected.append((level * envelope + 7) // 15)
                errors = sum(a != b for a, b in zip(values, expected))
                print(f"slide={slide:02x} min={minimum} track={track} env={envelope} mismatch={errors}: "
                      + " ".join(f"{x:x}" for x in values[:16]))
                if args.sauti:
                    result = subprocess.run([str(args.sauti.resolve()), "--slide", str(slide),
                                             str(minimum), str(track), str(envelope)],
                                            check=True, capture_output=True, text=True)
                    actual = [int(line) for line in result.stdout.splitlines()]
                    if actual != values:
                        raise RuntimeError(f"Sauti mismatch for {slide=} {minimum=} {track=} {envelope=}: {actual} != {values}")
        for slide in (0x10, 0x40, 0x80, 0xff):
            data = bytearray(original)
            data[6 + 0x1a] = slide
            data[6 + 0x29] = 0xbd
            data[6 + 0x2a] = 2
            path.write_bytes(data)
            proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            lines = [proc.stdout.readline() for _ in range(8)]
            proc.stdout.close()
            err = proc.stderr.read()
            proc.stderr.close()
            proc.wait()
            if any(not line for line in lines):
                raise RuntimeError(f"reference failed on volume change: {err}")
            print(f"slide {slide:02x}, track volume 15 -> 10:", " | ".join(x.strip() for x in lines))
        data = bytearray(original)
        data[6 + 0x1a] = 0x10
        data[6 + 0x27] = 0xc0; data[6 + 0x28] = 1
        data[6 + 0x29] = 0x7d; data[6 + 0x2a] = 1
        data[6 + 0x21] = data[6 + 0x24] = 0x99
        path.write_bytes(data)
        proc = subprocess.Popen([str(args.asapscan), "-d", str(path)],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        lines = [proc.stdout.readline() for _ in range(8)]
        proc.stdout.close(); err = proc.stderr.read(); proc.stderr.close(); proc.wait()
        levels = []
        for line in lines:
            match = re.match(r"\s*[0-9.]+:\s+[0-9A-Fa-f]{2}\s+([0-9A-Fa-f]{2})", line)
            if not match:
                raise RuntimeError(f"reference failed on volume regression: {line!r} {err}")
            levels.append(int(match.group(1), 16) & 15)
        print("track 7 -> 5, envelope 9:", levels)
        if levels != [4, 4, 4, 4, 3, 3, 3, 3]:
            raise RuntimeError("unexpected reference output for volume regression")
    if args.sauti:
        print("PASS: 2400 volume values match the external reference")


if __name__ == "__main__":
    main()
