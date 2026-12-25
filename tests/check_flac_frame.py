"""Compare complete FLAC files against an independent test-only decoder."""
from pathlib import Path
import subprocess
import sys

for path in sorted(Path("tests/data").glob("*.flac")):
    ref = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(path),
                                   "-map", "0:a:0", "-f", "s32le", "-"])
    got = subprocess.check_output([sys.argv[1], str(path)])
    if not ref or got != ref:
        raise SystemExit(f"PCM mismatch: {path} ({len(got)} vs {len(ref)} bytes)")
    print(f"PASS {path.name} {len(got)} bytes")

# Construct independent verbatim frames to cover every sample width, all
# channel assignments, and differences that require a signed 33rd bit.
import struct
import tempfile


def checksum(data, width, polynomial):
    value = int.from_bytes(data, "big") << width
    divisor = (1 << width) | polynomial
    while value.bit_length() > width:
        value ^= divisor << (value.bit_length() - width - 1)
    return value.to_bytes(width // 8, "big")


def fixture(depth, layout):
    channels = layout + 1 if layout < 8 else 2
    limit = 1 << (depth - 1)
    samples = [-limit, limit-1, 0, 1, -1, 2, -3, 3] * 2
    planes = [samples[c:] + samples[:c] for c in range(channels)]
    expected = b"".join(struct.pack("<i", v << (32-depth))
                        for row in zip(*planes) for v in row)
    widths = [depth] * channels
    if layout >= 8:
        side = [a-b for a, b in zip(*planes)]
        if layout == 10:
            planes[0] = [(a+b)//2 for a, b in zip(*planes)]
        index = 0 if layout == 9 else 1
        planes[index] = side
        widths[index] += 1
    packed = (44100 << 44) | ((channels-1) << 41) | ((depth-1) << 36) | 16
    stream = b"fLaC\x80\0\0\x22" + struct.pack(">HH6xQ16x", 16, 16, packed)
    header = bytes([255, 248, 0x69, layout << 4, 0, 15])
    frame = header + checksum(header, 8, 7)
    for plane, width in zip(planes, widths):
        bits = 0
        for v in plane:
            bits = (bits << width) | (v & ((1 << width)-1))
        frame += b"\x02" + bits.to_bytes(2*width, "big")
    return stream + frame + checksum(frame, 16, 0x8005), expected


with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "matrix.flac"
    for depth in range(4, 33):
        for layout in range(11):
            data, expected = fixture(depth, layout)
            path.write_bytes(data)
            got = subprocess.check_output([sys.argv[1], str(path)])
            if got != expected:
                raise SystemExit(f"FLAC mismatch: depth={depth} layout={layout}")
    print("PASS 319 FLAC depth/channel combinations")
