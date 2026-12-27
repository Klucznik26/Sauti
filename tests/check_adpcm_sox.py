"""Run after make test-maktabasauti-ima4 with SoX, FFmpeg and the Jensign WAVs."""
from pathlib import Path
import struct
import subprocess
import tempfile

root = Path("build/adpcm-samples")
frames = 434386


def ms_reference(wave, ch):
    """FFmpeg expects planar MS above stereo. Split SoX's shared blocks
    into stereo pairs without decoding or re-encoding any ADPCM codes.
    """
    fmt = wave.index(b"fmt ") + 8
    start = wave.index(b"data") + 8
    align = struct.unpack_from("<H", wave, fmt+12)[0]
    assert align % ch == 0 and (len(wave)-start) % align == 0
    pair_size = align * 2 // ch
    header = bytearray(wave[:start])
    rate = struct.unpack_from("<I", wave, fmt+4)[0]
    spb = struct.unpack_from("<H", wave, fmt+18)[0]
    struct.pack_into("<HIIH", header, fmt+2, 2, rate, rate*pair_size//spb, pair_size)
    size = (len(wave)-start)//align * pair_size
    struct.pack_into("<I", header, start-4, size)
    struct.pack_into("<I", header, 4, start+size-8)
    expected = bytearray(frames*ch*4)
    for c in range(0, ch, 2):
        pair = header.copy()
        for off in range(start, len(wave), align):
            block = wave[off:off+align]
            pair.extend(block[c:c+2])
            for field in (1, 3, 5):
                pos = field*ch + 2*c
                pair.extend(block[pos:pos+4])
            pair.extend(block[7*ch+c//2::ch//2])
        assert len(pair) == start + size
        pcm = subprocess.check_output(["ffmpeg", "-v", "error", "-xerror", "-i", "-",
                                       "-f", "f32le", "-"], input=pair)[:frames*8]
        for byte in range(8):
            expected[4*c+byte::4*ch] = pcm[byte::8]
    return expected


def verify(ch, encoding, codec, ref):
    source = root / f"Nums_{ch-1}dot1_24_48000.wav"
    path = root / f"{codec}-sox-{ch}.wav"
    subprocess.run(["sox", "-D", source, "-e", encoding, path], check=True)
    wave = path.read_bytes()
    assert struct.unpack_from("<I", wave, wave.index(b"fact")+8)[0] == frames
    if encoding == "ms-adpcm":
        # SoX rounds negative predictions down. Sauti follows FFmpeg's
        # truncation toward zero, so compare against the latter for MS.
        expected = ms_reference(wave, ch)
    else:
        expected = subprocess.check_output(["sox", "-D", path, "-L", "-t", "f32", "-"])
    assert len(expected) >= frames*ch*4
    ref.write_bytes(expected[:frames*ch*4])
    subprocess.run(["build/test_maktabasauti_ima4", path, ref, str(ch), "48000", "0"], check=True)
    print("PASS", path, frames, "frames", flush=True)


with tempfile.TemporaryDirectory() as work:
    for channels in (6, 8):
        for args in [("ms-adpcm", "adpcm_ms"), ("ima-adpcm", "adpcm_ima_wav")]:
            verify(channels, *args, Path(work) / "reference.f32")
