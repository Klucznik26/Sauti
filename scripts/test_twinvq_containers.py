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


# Compatibility vectors only: the published A_AAC mapping describes AAC,
# not a registered TwinVQ mapping. Do not invent a CodecID or claim WebM support.
def vint(value):
    for width in range(1, 9):
        if 0 <= value < (1 << (7*width)) - 1:
            return ((1 << (7*width)) | value).to_bytes(width, "big")
    raise ValueError("EBML integer too large")


def element(kind, body):
    return kind.to_bytes((kind.bit_length()+7)//8, "big") + vint(len(body)) + body


def uint_element(kind, value):
    return element(kind, value.to_bytes(max(1, (value.bit_length()+7)//8), "big"))


def master(kind, body, unknown=False):
    return (kind.to_bytes((kind.bit_length()+7)//8, "big") + b"\x01" + b"\xff"*7 + body
            if unknown else element(kind, body))


def mkv(aus, config, rate, ch, block, lace, group, unknown=False, damage=None):
    header = element(0x1A45DFA3, b"".join((
        uint_element(0x4286, 1), uint_element(0x42F7, 1),
        uint_element(0x42F2, 4), uint_element(0x42F3, 8),
        element(0x4282, b"matroska"), uint_element(0x4287, 4), uint_element(0x4285, 2))))
    info = element(0x1549A966, uint_element(0x2AD7B1, 1000000) +
                   element(0x4D80, b"Sauti tests") + element(0x5741, b"Sauti tests"))
    codec = b"A_AAC/MPEG4/LC" if damage == "legacy" else b"A_AAC"
    audio = element(0xE1, element(0xB5, struct.pack(">d", rate)) + uint_element(0x9F, ch))
    entry = (uint_element(0xD7, 1) + uint_element(0x73C5, 1) + uint_element(0x83, 2) +
             uint_element(0x9C, int(lace != 0)) + element(0x86, codec) +
             element(0x63A2, config) + audio)
    if damage == "encoding":
        entry += element(0x6D80, b"")
    tracks = element(0x1654AE6B, element(0xAE, entry))
    cluster = bytearray(uint_element(0xE7, 0))
    step = 1 if lace == 0 else 4
    for start in range(0, len(aus), step):
        part = aus[start:start+step]
        stamp = start * block * 1000 // rate
        flags = (0 if group else 0x80) | (lace << 1)
        payload = bytearray(b"\x81" + struct.pack(">hB", stamp, flags))
        if lace:
            if damage == "empty" and start + step >= len(aus):
                part = [part[0], b""]
            payload.append(len(part)-1)
            if lace == 1:  # Xiph
                for a in part[:-1]:
                    payload += b"\xff"*(len(a)//255) + bytes((len(a)%255,))
            elif lace == 3:  # EBML, signed difference with two-byte bias
                payload += vint(len(part[0]))
                for prev, current in zip(part, part[1:-1]):
                    delta = len(current) - len(prev)
                    assert -8191 <= delta <= 8191
                    payload += (0x4000 | (delta+8191)).to_bytes(2, "big")
            else:
                assert all(len(a) == len(part[0]) for a in part)
        payload += b"".join(part)
        b = element(0xA1 if group else 0xA3, payload)
        cluster += element(0xA0, b) if group else b
    return header + master(0x18538067, info + tracks + master(0x1F43B675, cluster, unknown), unknown)


def test_mkv(probe, work):
    good = bad = 0
    for i, (name, ri, ch, block) in enumerate(FIXTURES):
        aus = access_units(name)
        for lace in range(4):
            for group in (False, True):
                config = asc(ri, ch, block, explicit=group)
                data = mkv(aus, config, RATES[ri], ch, block, lace, group, unknown=bool(lace % 2))
                check(probe, work, data, i, "matroska")
                good += 1
        config = asc(ri, ch, block)
        for damage in ("legacy", "encoding", "empty"):
            data = mkv(aus, config, RATES[ri], ch, block, 1, False, damage=damage)
            check(probe, work, data, i, "matroska", expectation="reject")
            bad += 1
        data = mkv(aus, asc(ri, ch, block, extension=1), RATES[ri], ch, block, 3, True)
        check(probe, work, data, i, "matroska", expectation="reject")
        bad += 1
    print(f"TwinVQ Matroska compatibility (A_AAC/ASC): {good} public API cases, {bad} refusals", flush=True)


# Compatibility vectors: FLV v1 SoundFormat=10 is specified for AAC.
# AOT 7 inside its ASC is not a standardized FLV TwinVQ codec mapping.
def u24(value):
    return value.to_bytes(3, "big")


def flv_tag(kind, payload, stamp):
    stamp &= 0xffffffff
    return (bytes((kind,)) + u24(len(payload)) + u24(stamp & 0xffffff) +
            bytes((stamp >> 24,)) + b"\0"*3 + payload + u32(11 + len(payload)))


def flv(aus, config, rate, block, first=0, repeat=False, damage=None):
    data = bytearray(b"FLV\x01\x04" + u32(9, 0))
    data += flv_tag(8, b"\xaf\x00" + config, first)
    for i, au in enumerate(aus):
        stamp = first + i*block*1000//rate
        if repeat and i == len(aus)//2:
            data += flv_tag(8, b"\xaf\x00" + config, stamp)
        if damage == "config" and i == len(aus)//2:
            changed = bytearray(config)
            changed[-1] ^= 4  # frameLengthFlag
            data += flv_tag(8, b"\xaf\x00" + changed, stamp)
        if damage == "gap" and i >= len(aus)//2:
            stamp += 1000
        data += flv_tag(8, b"\xaf\x01" + au, stamp)
    if damage == "previous":
        data[-1] ^= 1
    elif damage == "truncated":
        del data[-1:]
    return bytes(data)


def test_flv(probe, work):
    good = bad = 0
    for i, (name, ri, ch, block) in enumerate(FIXTURES):
        aus = access_units(name)
        for explicit in (False, True):
            config = asc(ri, ch, block, explicit)
            for first in (0, 0xffffff00):
                data = flv(aus, config, RATES[ri], block, first, repeat=True)
                for expectation in ("ok", "strict"):
                    check(probe, work, data, i, "flv", expectation=expectation)
                    good += 1
        config = asc(ri, ch, block)
        for damage in ("config", "previous", "truncated"):
            check(probe, work, flv(aus, config, RATES[ri], block, damage=damage),
                  i, "flv", expectation="reject")
            bad += 1
        data = flv(aus, config, RATES[ri], block, damage="gap")
        check(probe, work, data, i, "flv")
        good += 1
        check(probe, work, data, i, "flv", expectation="reject-strict")
        bad += 1
        data = flv(aus, asc(ri, ch, block, extension=1), RATES[ri], block)
        check(probe, work, data, i, "flv", expectation="reject")
        bad += 1
    print(f"TwinVQ FLV compatibility (AAC tags/ASC): {good} public API cases, {bad} refusals", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--probe", type=Path, default=ROOT / "build/test_aac_twinvq")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="sauti-twinvq-containers-") as directory:
        test_fmp4(args.probe.resolve(), Path(directory))
        test_mkv(args.probe.resolve(), Path(directory))
        test_flv(args.probe.resolve(), Path(directory))


if __name__ == "__main__":
    main()
