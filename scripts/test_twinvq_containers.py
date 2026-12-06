#!/usr/bin/env python3
"""Repack the seven TwinVQ base-layer fixtures; no transcoding.
Compare public API PCM, metadata, seek/reset and ownership to the stored
ISO reference. Synthetic containers are not independently sourced media.
"""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RATES = (96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350)
FIXTURES = (("m22k", 7, 1, 1024), ("m12k", 9, 1, 1024),
            ("m8k", 11, 1, 1024), ("s44k", 4, 2, 1024),
            ("m88k_960", 1, 1, 960), ("m8k_960", 11, 1, 960),
            ("s24k", 6, 2, 1024))


def u32(*values):
    return struct.pack(">" + "I" * len(values), *values)


def box(kind, *parts):
    body = b"".join(parts)
    return struct.pack(">I4s", 8 + len(body), kind) + body


def full(kind, flags, *parts):
    return box(kind, u32(flags), *parts)


def desc(tag, body):
    assert len(body) < 128
    return bytes((tag, len(body))) + body


def asc(ri, ch, block, explicit=False, extension=0, depends=0, aot=7):
    bits = f"{aot:05b}" + (f"{15:04b}{RATES[ri]:024b}" if explicit else f"{ri:04b}")
    bits += f"{ch:04b}{int(block == 960):01b}{depends:01b}{extension:01b}"
    return int(bits, 2).to_bytes(len(bits) // 8, "big")


def access_units(name):
    data = (ROOT / "tests/data/twinvq" / f"twinvq_{name}.aus").read_bytes()
    out, at = [], 0
    while at < len(data):
        assert at + 4 <= len(data)
        n = struct.unpack_from(">I", data, at)[0]
        at += 4
        assert n and at + n <= len(data)
        out.append(data[at:at+n])
        at += n
    assert out
    return out


def fmp4(aus, config, rate, ch, block, mode, group):
    # Minimal ISO BMFF initialization segment with a single mp4a track,
    # zero sample tables, then movie fragments with continuous decode times.
    matrix = u32(0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000)
    esds = full(b"esds", 0, desc(3, struct.pack(">HB", 1, 0) +
                desc(4, bytes((0x40, 0x15)) + b"\0"*3 + u32(0, 0) +
                     desc(5, config)) + desc(6, b"\x02")))
    mp4a = box(b"mp4a", b"\0"*6, struct.pack(">H", 1), b"\0"*8,
               struct.pack(">HHHHI", ch, 16, 0, 0, rate << 16 if rate < 65536 else 0), esds)
    stbl = box(b"stbl", full(b"stsd", 0, u32(1), mp4a),
               full(b"stts", 0, u32(0)), full(b"stsc", 0, u32(0)),
               full(b"stsz", 0, u32(0, 0)), full(b"stco", 0, u32(0)))
    minf = box(b"minf", full(b"smhd", 0, u32(0)),
               box(b"dinf", full(b"dref", 0, u32(1), full(b"url ", 1))), stbl)
    mdia = box(b"mdia", full(b"mdhd", 0, u32(0, 0, rate, 0), struct.pack(">HH", 0x55c4, 0)),
               full(b"hdlr", 0, u32(0), b"soun", b"\0"*12, b"SoundHandler\0"), minf)
    trak = box(b"trak", full(b"tkhd", 7, u32(0, 0, 1, 0, 0), b"\0"*8,
               struct.pack(">HHHH", 0, 0, 0x100, 0), matrix, u32(0, 0)), mdia)
    mvhd = full(b"mvhd", 0, u32(0, 0, rate, 0, 0x10000),
                struct.pack(">H", 0x100), b"\0"*10, matrix, b"\0"*24, u32(2))
    if mode:
        assert all(len(a) == len(aus[0]) for a in aus)
    mvex = box(b"mvex", full(b"trex", 0, u32(1, 1, block, len(aus[0]) if mode == 2 else 0, 0)))
    out = bytearray(box(b"ftyp", b"isom", u32(0), b"isomiso6mp41") + box(b"moov", mvhd, trak, mvex))
    for seq, start in enumerate(range(0, len(aus), group), 1):
        part = aus[start:start+group]
        tfhd = full(b"tfhd", 0x20010 if mode == 1 else 0x20000, u32(1, len(part[0])) if mode == 1 else u32(1))
        tfdt = full(b"tfdt", 0x1000000, struct.pack(">Q", start*block))
        flags = 0x301 if mode == 0 else 1
        table = b"".join(u32(block, len(a)) for a in part) if mode == 0 else b""
        def fragment(offset):
            trun = full(b"trun", flags, u32(len(part), offset), table)
            return box(b"moof", full(b"mfhd", 0, u32(seq)), box(b"traf", tfhd, tfdt, trun))
        moof = fragment(0)
        out += fragment(len(moof) + 8) + box(b"mdat", *part)
    return bytes(out)


def check(probe, work, data, index, container, mode="seek", expectation="ok"):
    path = work / ("case." + {"mp4": "m4a", "matroska": "mkv", "flv": "flv"}[container])
    path.write_bytes(data)
    command = [str(probe), "--container", str(path), str(index), container, mode, expectation]
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=120)
    if result.returncode:
        raise RuntimeError(f"{FIXTURES[index][0]} {container} {mode} {expectation}: "
                           f"{result.stdout}{result.stderr}")


def test_fmp4(probe, work):
    good = bad = 0
    for i, (name, ri, ch, block) in enumerate(FIXTURES):
        aus = access_units(name)
        for explicit in (False, True):
            config = asc(ri, ch, block, explicit)
            for mode, group in ((0, 1), (1, 4), (2, 7)):
                data = fmp4(aus, config, RATES[ri], ch, block, mode, group)
                for source in ("seek", "live"):
                    check(probe, work, data, i, "mp4", source)
                    good += 1
        for config in (asc(ri, ch, block, extension=1), asc(ri, ch, block, depends=1),
                       asc(ri, 3, block), asc(ri, ch, block)[:1]):
            check(probe, work, fmp4(aus, config, RATES[ri], ch, block, 0, 4), i, "mp4", expectation="reject")
            bad += 1
    print(f"TwinVQ fMP4: {good} public API cases, {bad} invalid ASC refusals", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, default=ROOT / "build/test_aac_twinvq")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sauti-twinvq-containers-") as directory:
        test_fmp4(args.probe.resolve(), Path(directory))


if __name__ == "__main__":
    main()
