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


def check(path, channels, rate, count):
    ref = path.with_suffix(".f32")
    subprocess.run(ff + ["-i", path, "-f", "f32le", ref], check=True)
    if path.suffix == ".wav":
        # FFmpeg emits the padded last block. The encoder records the
        # original PCM length in fact, independently known to this test.
        data = path.read_bytes()
        fact = data.index(b"fact") + 8
        assert struct.unpack_from("<I", data, fact)[0] == count
        full = ref.read_bytes()
        assert len(full) >= count * channels * 4
        ref.write_bytes(full[:count * channels * 4])
    subprocess.run([exe, path, ref, str(channels), str(rate)], check=True)
    if path.suffix == ".wav":
        check_wav(path, full, channels, rate)
    print("PASS", path.name, ref.stat().st_size // (4 * channels), "frames", flush=True)


def check_wav(path, full, ch, rate):
    original = path.read_bytes()
    variant = path.with_name(path.stem + "-variant.wav")
    ref = variant.with_suffix(".f32")
    fmt = original.index(b"fmt ") + 8
    fact = original.index(b"fact")
    data = original.index(b"data") + 8
    ms = "adpcm_ms" in path.name

    def accept(content, pcm):
        variant.write_bytes(content)
        ref.write_bytes(pcm)
        subprocess.run([exe, variant, ref, str(ch), str(rate)], check=True)

    def reject(content):
        variant.write_bytes(content)
        subprocess.run([exe, variant], check=True)

    # Without a useful fact length the entire physical block is playable.
    for value in (0, 0xffffffff):
        b = bytearray(original)
        struct.pack_into("<I", b, fact + 8, value)
        accept(b, full)
    b = bytearray(original)
    b[fact:fact+4] = b"JUNK"
    accept(b, full)
    accept(b[:fact] + b[fact+12:data] + b[data:] + original[fact:fact+12],
           full[:struct.unpack_from("<I", original, fact+8)[0] * ch * 4])

    # A short final block with one complete group beyond the header.
    short = (7 if ms else 4) * ch + 4 * ch
    b = b[:data+short]
    if short % 2:
        b.append(0)
    struct.pack_into("<I", b, 4, len(b)-8)
    struct.pack_into("<I", b, data-4, short)
    accept(b, full[:(10 if ms else 9) * ch * 4])
    for offset, code, value in [(fmt+18, "H", 65535), (fmt+12, "H", 5 * ch if ms else 4 * ch),
                                (fact+8, "I", len(full)//(4*ch)+1), (data-4, "I", len(original))]:
        b = bytearray(original)
        struct.pack_into("<"+code, b, offset, value)
        reject(b)
    reject(original[:-1])

    if ms and ch == 1:
        # Force maximal signed coefficient products and sustained delta growth.
        b = bytearray(original)
        struct.pack_into("<hh", b, fmt+22, -32768, -32768)
        struct.pack_into("<Bhhh", b, data, 0, 32767, -32768, -32768)
        b[data+7:data+1024] = bytes([0x88]) * 1017
        struct.pack_into("<I", b, fact+8, 2036)
        accept(b, struct.pack("<fff", -1, -1, 32767/32768)*2
               + struct.pack("<f", -1)*2030)


with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    rng = random.Random(64)
    for codec, ext, ch, rate, count in [
        ("adpcm_ima_qt", "aifc", 1, 8000, 1),
        ("adpcm_ima_qt", "aifc", 1, 44100, 11025),
        ("adpcm_ima_qt", "aifc", 2, 48000, 40001),
        ("adpcm_ms", "wav", 1, 8000, 1),
        ("adpcm_ima_wav", "wav", 1, 8000, 1),
        ("adpcm_ms", "wav", 1, 22050, 4703),
        ("adpcm_ima_wav", "wav", 1, 22050, 4703),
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
        check(path, ch, rate, count)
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
                check(altered, ch, rate, count)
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
