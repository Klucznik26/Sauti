"""Generate short 20/32-bit ALAC packets and check PCM with FFmpeg where supported."""
from pathlib import Path
import struct
import subprocess
import tempfile

OUT = Path(__file__).resolve().parent / "alac"


def packet(samples, bits, channels, low):
    fields = []

    def put(value, width):
        fields.append(format(value & ((1 << width) - 1), f"0{width}b"))

    put(channels - 1, 3)  # SCE or CPE
    put(0, 16)
    put(8 | (1 if not low else (low // 8) << 1), 4)
    put(len(samples) // channels, 32)
    if not low:
        for x in samples:
            put(x, bits)
    else:
        put(0, 16)  # independent channels
        for _ in range(channels):
            put(0x0980, 16)  # predictor order 0, Rice multiplier 4
        for x in samples:
            put(x, low)
        for ch in range(channels):
            for x in samples[ch::channels]:
                high = x >> low
                put(511, 9)  # Rice escape, no zero runs after initial extremes
                put((high << 1) ^ (high >> 31), bits - low + channels - 1)
    put(7, 3)
    raw = "".join(fields)
    raw += "0" * (-len(raw) % 8)
    return int(raw, 2).to_bytes(len(raw) // 8, "big")


def build(tmp, bits, channels, low):
    limit = 1 << (bits - 1)
    values = [-limit, limit - 1, -1, 0, 1, -257, 255, 256, -65537, 65535,
              65536, -limit + 1, limit - 2, 12345, -12345, 17]
    samples = values * 2
    raw = packet(samples, bits, channels, low)
    # Use only the MP4 container from a single-packet, silent encoding.
    path = tmp / "frame.m4a"
    ff = ["ffmpeg", "-v", "error", "-xerror", "-y"]
    subprocess.run(ff + ["-f", "s16le", "-ar", "44100", "-ac", str(channels),
                         "-i", "-", "-c:a", "alac", str(path)],
                   input=bytes(2 * len(samples)), check=True)
    data = bytearray(path.read_bytes())
    pos = data.index(b"mdat") - 4
    end = pos + struct.unpack_from(">I", data, pos)[0]
    assert data[end+4:end+8] == b"moov" and data.count(b"alac") == 2
    assert struct.unpack_from(">II", data, data.index(b"stsz")+8) == (end-pos-8, 1)
    struct.pack_into(">I", data, data.index(b"stsz")+8, len(raw))
    data[data.rindex(b"alac")+13] = bits
    struct.pack_into(">H", data, data.index(b"alac")+22, bits)
    data[pos:end] = struct.pack(">I", len(raw)+8) + b"mdat" + raw
    path.write_bytes(data)
    # FFmpeg 8.1.4 rejects raw 32-bit stereo. Its reference is the input PCM.
    if (bits, channels, low) != (32, 2, 0):
        decoded = subprocess.check_output(ff + ["-i", str(path), "-f", "s32le", "-"])
        expected = b"".join(struct.pack("<i", x << (32-bits)) for x in samples)
        if decoded != expected:
            raise ValueError(f"PCM mismatch for {bits}/{channels}/{low}")
    name = f"wide{bits}_{channels}_{low}"
    (OUT / (name + ".m4a")).write_bytes(data)
    (OUT / (name + ".ref")).write_bytes(b"".join(struct.pack("<i", x) for x in samples))
    print("PASS", name)


with tempfile.TemporaryDirectory() as folder:
    for depth in (20, 32):
        for count in (1, 2):
            for shift in (0, 8 if depth == 20 else 16):
                build(Path(folder), depth, count, shift)
