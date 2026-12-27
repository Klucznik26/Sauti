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

    if ms and ch == 1 and struct.unpack_from("<H", original, fmt+12)[0] == 1024:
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


def multichannel(root, ms):
    """Build four groups from independent FFmpeg mono packets, one signal per lane."""
    codec = "adpcm_ms" if ms else "adpcm_ima_wav"
    spb = 500 if ms else 505
    tracks, refs = [], []
    mono = root / "mono.wav"
    for c in range(8):
        samples = [int((20000 + c*500) * math.sin((c+1)*i*0.017 + c)) for i in range(4*spb)]
        subprocess.run(ff + ["-f", "s16le", "-ar", "44100", "-ac", "1", "-i", "-",
                             "-c:a", codec, "-block_size", "256", mono],
                       input=struct.pack(f"<{len(samples)}h", *samples), check=True)
        wave = mono.read_bytes()
        start = wave.index(b"data") + 8
        pcm = subprocess.check_output(ff + ["-i", mono, "-f", "f32le", "-"])
        assert len(wave) - start == 1024 and len(pcm) == 16*spb
        tracks.append(wave[start:])
        refs.append(pcm)

    for ch in range(3, 9):
        header = bytearray(wave[:start])
        fmt = header.index(b"fmt ") + 8
        struct.pack_into("<H", header, fmt+2, ch)
        struct.pack_into("<I", header, fmt+8, 44100*256*ch//spb)
        struct.pack_into("<H", header, fmt+12, 256 if ms else 256*ch)
        step = 256 if ms else 4
        data = b"".join(track[i:i+step] for i in range(0, 1024, step) for track in tracks[:ch])
        struct.pack_into("<I", header, 4, len(header)+len(data)-8)
        struct.pack_into("<I", header, start-4, len(data))
        path = root / f"{codec}-{ch}ch.wav"
        path.write_bytes(header + data)
        expected = b"".join(r[i:i+4] for i in range(0, 16*spb, 4) for r in refs[:ch])
        ref = path.with_suffix(".f32")
        ref.write_bytes(expected)
        # FFmpeg 8.1.4 accepts up to six channels for MS and two for IMA WAV.
        if ms and ch <= 6:
            assert subprocess.check_output(ff + ["-i", path, "-f", "f32le", "-"]) == expected
        subprocess.run([exe, path, ref, str(ch), "44100"], check=True)
        # WAVEFORMATEXTENSIBLE with either the union field or a trailing
        # legacy extension carrying samples per block.
        mask = {3: 7, 4: 0x33, 5: 0x37, 6: 0x3f, 7: 0x70f, 8: 0x63f}[ch]
        guid = struct.pack("<I", 2 if ms else 17) + bytes.fromhex("00001000800000aa00389b71")
        for legacy in (False, True):
            ext = bytearray(header)
            ext[fmt+18:fmt+(18 if legacy else 20)] = struct.pack("<HI", 0 if legacy else spb, mask) + guid
            growth = len(ext) - len(header)
            size = struct.unpack_from("<I", header, fmt-4)[0] + growth
            struct.pack_into("<IH", ext, fmt-4, size, 0xfffe)
            struct.pack_into("<H", ext, fmt+16, size-18)
            struct.pack_into("<I", ext, 4, len(ext)+len(data)-8)
            path.write_bytes(ext + data)
            subprocess.run([exe, path, ref, str(ch), "44100", str(mask)], check=True)
            for offset in (20, 39, 17):  # inconsistent mask, alien GUID, oversized cbSize
                bad = ext.copy()
                bad[fmt+offset] ^= 1
                path.write_bytes(bad + data)
                subprocess.run([exe, path], check=True)

        if ms:
            # Keep the older layout covered: shared header followed by
            # sample-major nibbles, high nibble first, also for odd channel counts.
            packed = bytearray()
            for off in range(0, 1024, 256):
                packets = [t[off:off+256] for t in tracks[:ch]]
                for a, b in [(0, 1), (1, 3), (3, 5), (5, 7)]:
                    packed.extend(b"".join(packet[a:b] for packet in packets))
                codes = "".join("".join(row) for row in zip(*(p[7:].hex() for p in packets)))
                packed.extend(bytes.fromhex(codes))
            shared = bytearray(header)
            struct.pack_into("<H", shared, fmt+12, 256*ch)
            path.write_bytes(shared + packed)
            subprocess.run([exe, path, ref, str(ch), "44100"], check=True)

            # Drop the last channel but leave a structurally intact RIFF.
            struct.pack_into("<I", header, 4, len(header)+len(data)-8-256)
            struct.pack_into("<I", header, start-4, len(data)-256)
            path.write_bytes(header + data[:-256])
            subprocess.run([exe, path], check=True)
        print("PASS", codec, ch, "channels", flush=True)


with tempfile.TemporaryDirectory() as work:
    for ms in (True, False):
        multichannel(Path(work), ms)


def check_sndfile(root):
    """Use an independent WAV encoder when the libsndfile runtime is present."""
    import ctypes as ct
    import ctypes.util
    import wave

    library = ctypes.util.find_library("sndfile")
    if not library:
        print("SKIP independent WAV encoder (libsndfile unavailable)")
        return
    sf = ct.CDLL(library)

    class Info(ct.Structure):
        _fields_ = [("frames", ct.c_int64), ("samplerate", ct.c_int),
                    ("channels", ct.c_int), ("format", ct.c_int),
                    ("sections", ct.c_int), ("seekable", ct.c_int)]

    sf.sf_open.argtypes = [ct.c_char_p, ct.c_int, ct.POINTER(Info)]
    sf.sf_open.restype = ct.c_void_p
    sf.sf_writef_short.argtypes = [ct.c_void_p, ct.POINTER(ct.c_short), ct.c_int64]
    sf.sf_writef_short.restype = ct.c_int64
    sf.sf_close.argtypes = [ct.c_void_p]
    with wave.open(str(Path(__file__).parent / "data/probe_real.wav")) as source:
        assert source.getnchannels() == 2 and source.getsampwidth() == 2
        rate = source.getframerate()
        count = source.getnframes() - 3
        stereo = struct.unpack(f"<{2*count}h", source.readframes(count))

    for codec, subtype in (("adpcm_ms", 0x13), ("adpcm_ima_wav", 0x12)):
        for ch in (1, 2):
            path = root / f"sndfile-{codec}-{ch}.wav"
            info = Info(0, rate, ch, 0x10000 | subtype)  # SF_FORMAT_WAV
            pcm = (ct.c_short * (count*ch))(*stereo[::2//ch])
            handle = sf.sf_open(bytes(path), 0x20, ct.byref(info))  # SFM_WRITE
            assert handle
            try:
                written = sf.sf_writef_short(handle, pcm, count)
            finally:
                status = sf.sf_close(handle)
            assert written == count and status == 0
            data = bytearray(path.read_bytes())
            fact = data.index(b"fact") + 8
            declared = struct.unpack_from("<I", data, fact)[0]
            if codec == "adpcm_ima_wav" and declared != count:
                # Some libsndfile versions write padded frames divided by
                # channels. Check the original file and a corrected copy.
                spb = struct.unpack_from("<H", data, data.index(b"fmt ") + 26)[0]
                padded = ((count + spb - 1) // spb) * spb
                assert declared in (padded, padded // ch)
                check(path, ch, rate, declared)
                path = root / f"sndfile-{codec}-{ch}-corrected.wav"
                struct.pack_into("<I", data, fact, count)
                path.write_bytes(data)
            check(path, ch, rate, count)


with tempfile.TemporaryDirectory() as work:
    check_sndfile(Path(work))
