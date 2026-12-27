"""Generate synthetic ADPCM input, compare registry PCM and seeks with FFmpeg."""
from pathlib import Path
import math
import random
import struct
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
ff = ["ffmpeg", "-v", "error", "-xerror", "-y"]


def check(path, channels, rate):
    ref = path.with_suffix(".f32")
    subprocess.run(ff + ["-i", path, "-f", "f32le", ref], check=True)
    subprocess.run([exe, path, ref, str(channels), str(rate)], check=True)
    print("PASS", path.name, ref.stat().st_size // (4 * channels), "frames", flush=True)


with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    rng = random.Random(64)
    for codec, ext, ch, rate, count in [
        ("adpcm_ima_qt", "aifc", 1, 8000, 1),
        ("adpcm_ima_qt", "aifc", 1, 44100, 11025),
        ("adpcm_ima_qt", "aifc", 2, 48000, 40001),
        ("adpcm_ima_wav", "wav", 2, 44100, 11025),
        ("adpcm_ms", "wav", 2, 44100, 11025),
    ]:
        path = root / f"{codec}-{count}.{ext}"
        raw = bytearray()
        for i in range(count):
            for c in range(ch):
                x = int(30000 * math.sin(2 * math.pi * 523 * i / rate)) if not c else rng.randrange(-32768, 32768)
                raw.extend(struct.pack("<h", x))
        subprocess.run(ff + ["-f", "s16le", "-ar", str(rate), "-ac", str(ch), "-i", "-",
                             "-c:a", codec, path], input=raw, check=True)
        check(path, ch, rate)
        if ext == "aifc" and count == 11025:
            original = path.read_bytes()
            comm = original.index(b"COMM") + 8
            ssnd = original.index(b"SSND") + 8
            # A splice changes the predictor or step index independently.
            for name, mask in [("predictor", 128), ("index", 1)]:
                changed = bytearray(original)
                changed[ssnd + 8 + 34 + (name == "index")] ^= mask
                altered = root / (name + ".aifc")
                altered.write_bytes(changed)
                check(altered, ch, rate)
            # SSND offset is measured after the offset and blockSize fields.
            changed = bytearray(original)
            changed[ssnd+8:ssnd+8] = b"junk"
            struct.pack_into(">I", changed, ssnd, 4)
            struct.pack_into(">I", changed, ssnd-4, len(changed)-ssnd)
            struct.pack_into(">I", changed, 4, len(changed)-8)
            offset = root / "offset.aifc"
            offset.write_bytes(changed)
            subprocess.run([exe, offset, path.with_suffix(".f32"), str(ch), str(rate)], check=True)
            print("PASS SSND offset", flush=True)
            bad = root / "bad.aifc"
            for pos, value in [(comm, b"\0\0"), (comm + 8, b"\x7f\xff"), (comm + 2, b"\xff"*4),
                               (ssnd, b"\xff"*4), (comm + 18, b"xxxx")]:
                changed = bytearray(original)
                changed[pos:pos+len(value)] = value
                bad.write_bytes(changed)
                subprocess.run([exe, bad], check=True)
            bad.write_bytes(original[:-1])
            subprocess.run([exe, bad], check=True)
            print("PASS 6 malformed AIFF-C files", flush=True)
