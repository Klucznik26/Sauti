#!/usr/bin/env python3
"""Synthetic original YM corpus; no music or third-party files."""
from pathlib import Path
import struct
import sys

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
frames = 4
regs = bytearray(16)
regs[0] = 128
regs[1] = 1
regs[7] = 0x3e
regs[8] = 15
regs[13] = 0xff

def planes(rows, width):
    return bytes(row[r] for r in range(width) for row in rows)

rows = [bytearray(regs) for _ in range(frames)]
for magic in (b"YM2!", b"YM3!", b"YM3b"):
    payload = magic + planes(rows, 14)
    if magic == b"YM3b":
        payload += struct.pack(">I", 1)
    (out / (magic.decode().replace("!", "") + ".ym")).write_bytes(payload)

for version in (5, 6):
    for interleaved in (0, 1):
        for drum in (0, 1):
            header = (f"YM{version}!LeOnArD!".encode() +
                      struct.pack(">IIHIHIH", frames, interleaved, drum,
                                  2000000, 50, 1, 0))
            song = [bytearray(r) for r in rows]
            samples = b""
            if drum:
                samples = struct.pack(">I", 4) + bytes((255, 0, 255, 0))
                song[0][1] = 0x50
                song[0][6] = 0x20
                song[0][8] = 0
                song[0][14] = 28
            tags = b"Title\x00J\x81rgen\x00Comment\x00"
            body = planes(song, 16) if interleaved else b"".join(song)
            name = f"YM{version}-{interleaved}-{drum}"
            data = header + samples + tags + body + b"End!"
            (out / (name + ".ym")).write_bytes(data)
            (out / (name + "-trunc.ym")).write_bytes(data[:-3])
