#!/usr/bin/env python3
"""Decode every .lzss and .lz16 below a directory and check the .sapr twins.

Usage: probe_atari8_lzss_vuplayer.py TEST_BINARY DIRECTORY

The directory is a separate checkout, such as VinsCool/VUPlayer-LZSS; nothing
from it is run. Its compressor may simplify registers that cannot be heard
(eight combinations), so a twin matches when one of them gives every byte.
"""
import collections
import pathlib
import re
import subprocess
import sys
import tempfile

KINDS = ("current", "legacy", "vuplayer0", "vuplayer2")


def simplify(frame, which):
    b = bytearray(frame)
    volume = [b[i] & 15 for i in (1, 3, 5, 7)]
    if which & 1:
        for i in (1, 3, 5, 7):
            if b[i] < 0xF0:
                if not b[i] & 15:
                    b[i] = 0
                elif b[i] & 0x20:
                    b[i] &= 0xBF
    if which & 2:
        if not volume[0]:
            b[8] &= 0xFB
            if not b[8] & 0x10:
                b[8] &= 0xBF
            if not volume[1]:
                b[8] &= 0xAF
        if not volume[1]:
            b[8] &= 0xFD
        if not volume[2] and not b[8] & 0x0C:
            b[8] &= 0xDF
        if not volume[2] and not volume[3]:
            b[8] &= 0xF7
    if which & 4:
        two_tone = b[1] & 0x10 and b[1] < 0xF0
        for i, needed in enumerate((0x54, 0x12, 0x2C, 0x0A)):
            if not volume[i] and not b[8] & needed and not (i == 1 and two_tone):
                b[2 * i] = 0
    return bytes(b)


def main():
    binary, root = sys.argv[1], pathlib.Path(sys.argv[2])
    kinds, unread, bad, twins = collections.Counter(), [], [], 0
    with tempfile.TemporaryDirectory() as work:
        out = pathlib.Path(work, "registers")
        for path in sorted(root.rglob("*.lz*")):
            if path.suffix.lower() not in (".lzss", ".lz16") or not path.is_file():
                continue
            fits = []
            for kind in KINDS:
                done = subprocess.run([binary, "dump", path, out, kind], capture_output=True, text=True)
                if done.returncode == 0:
                    fits.append((kind, int(done.stdout), out.read_bytes()))
                elif done.returncode != 3:
                    sys.exit(f"FAIL: {path}: {done.stderr}")
            if not fits:
                unread.append(path.relative_to(root))
                continue
            kinds[fits[0][0]] += 1
            twin = path.with_suffix(".sapr")
            source = twin.read_bytes() if twin.exists() else b""
            head = re.search(rb"\r?\n\r?\n", source)
            if not source.startswith(b"SAP") or not head:
                continue
            twins += 1
            _, registers, got = fits[0]
            body = source[head.end():]
            body = body[:len(body) // registers * registers]
            stereo = b"STEREO" in source[:head.end()]
            if registers != (18 if stereo else 9) or not any(
                    b"".join(simplify(body[i:i + 9], which) for i in range(0, len(body), 9)) == got
                    for which in range(8)):
                bad.append(path.relative_to(root))
    print("files:", dict(kinds), "unreadable:", [str(p) for p in unread])
    if bad or not twins:
        sys.exit(f"FAIL: twins {twins}, different: {[str(p) for p in bad]}")
    print(f"PASS: VUPlayer LZSS: {sum(kinds.values())} files read, {twins} of {twins} twins equal to their SAP-R")


if __name__ == "__main__":
    main()
