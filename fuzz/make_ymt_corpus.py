#!/usr/bin/env python3
"""Original valid seeds for fuzz_ymt: MIX1, YMT1, YMT2 (frame-major and byte-plane interleaved)."""
import os, struct, sys
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
txt = b"T\0A\0C\0"
smp = bytes((i * 7 + 3) & 255 for i in range(64))
def mix(sgn, blocks):
    h = b"MIX1LeOnArD!" + struct.pack(">III", sgn, len(smp), len(blocks))
    for b in blocks:
        h += struct.pack(">IIHH", *b)
    return h + txt + smp
def ymt(v2, nv, rate, nf, flags, drums, ev):
    h = (b"YMT2" if v2 else b"YMT1") + b"LeOnArD!" + struct.pack(">HHIIH", nv, rate, nf, 0, len(drums)) + struct.pack(">I", flags) + txt
    for d, rep in drums:
        h += struct.pack(">H", len(d)) + (struct.pack(">HH", rep, 0) if v2 else b"") + d
    return h + ev
files = {
    "mix_signed": mix(1, [(0, 32, 2, 22050), (16, 32, 1, 11025)]),
    "mix_unsigned": mix(0, [(0, 64, 1, 7825), (8, 8, 0, 44100), (0, 5, 3, 30000)]),
    "mix_one": mix(0, [(0, 3, 1, 44100)]),
}
drums = [(bytes((i * 5 + 100) & 255 for i in range(40)), 20), (bytes(range(0, 255, 9)), 8)]
ev = b"".join(struct.pack("BBBB", n, v, fh, fl) for (n, v, fh, fl) in [(0, 63, 0x55, 0x00), (1, 0x40 | 32, 0x2B, 0x11), (0xFF, 20, 0, 0), (0xFF, 50, 0x10, 0x00)])
for v2 in (0, 1):
    files["ymt%d_frames" % (v2 + 1)] = ymt(v2, 2, 25, 2, 0, drums, ev)
    planes = bytearray()
    for pl in range(2 * 4):
        for f in range(2):
            planes.append(ev[(f * 2 + pl // 4) * 4 + pl % 4])
    files["ymt%d_interleaved" % (v2 + 1)] = ymt(v2, 2, 25, 2, 1, drums, bytes(planes))
files["ymt2_shift"] = ymt(1, 1, 50, 1, (3 << 28), drums, struct.pack("BBBB", 0, 63, 0x08, 0x00))
for name, data in files.items():
    open(os.path.join(out, name), "wb").write(data + bytes([int(len(data)) & 3]))      # last byte selects the fuzz mode (hold / compat)
