"""Run after make test-maktabasauti-ima4 with Jensign Nums WAVs in build/adpcm-samples."""
from pathlib import Path
import struct
import subprocess
import tempfile

root = Path("build/adpcm-samples")
exe = Path("build/test_maktabasauti_ima4").resolve()
ff = ["ffmpeg", "-v", "error", "-xerror", "-y"]


def verify(ch, mask, codec, spb, step, mono):
    source = root / f"Nums_{ch-1}dot1_24_48000.wav"
    tracks = []
    peaks = []
    frames = 434386
    expected = bytearray(frames * ch * 4)
    for c in range(ch):
        subprocess.run(ff + ["-i", source, "-af", f"pan=mono|c0=c{c}",
                             "-c:a", codec, "-block_size", "256", mono], check=True)
        wave = mono.read_bytes()
        start = wave.index(b"data") + 8
        assert len(wave)-start == (frames+spb-1)//spb*256
        assert struct.unpack_from("<I", wave, wave.index(b"fact")+8)[0] == frames
        tracks.append(wave[start:])
        pcm = subprocess.check_output(ff + ["-i", mono, "-f", "f32le", "-"])[:frames*4]
        peaks.append(max(range(frames), key=lambda i: abs(struct.unpack_from("<f", pcm, i*4)[0])))
        for byte in range(4):
            expected[4*c+byte::4*ch] = pcm[byte::4]
    assert peaks == sorted(set(peaks)), peaks
    data = b"".join(t[i:i+step] for i in range(0, len(tracks[0]), step) for t in tracks)
    header = bytearray(wave[:start])
    fmt = header.index(b"fmt ") + 8
    tag = struct.unpack_from("<H", header, fmt)[0]
    size = struct.unpack_from("<I", header, fmt-4)[0] + 20
    header[fmt+20:fmt+20] = struct.pack("<II", mask, tag) + bytes.fromhex("00001000800000aa00389b71")
    struct.pack_into("<IHHIIH", header, fmt-4, size, 0xfffe, ch, 48000,
                     48000*256*ch//spb, 256 if step == 256 else 256*ch)
    struct.pack_into("<H", header, fmt+16, size-18)
    struct.pack_into("<I", header, 4, len(header)+len(data)-8)
    struct.pack_into("<I", header, len(header)-4, len(data))
    path = root / f"{codec}-{ch}ch.wav"
    path.write_bytes(header + data)
    ref = mono.with_suffix(".f32")
    ref.write_bytes(expected)
    subprocess.run([exe, path, ref, str(ch), "48000", str(mask)], check=True)
    print("PASS", path, peaks, flush=True)


with tempfile.TemporaryDirectory() as work:
    for channels, layout in [(6, 0x3f), (8, 0x63f)]:
        for params in [("adpcm_ms", 500, 256), ("adpcm_ima_wav", 505, 4)]:
            verify(channels, layout, *params, Path(work) / "mono.wav")
