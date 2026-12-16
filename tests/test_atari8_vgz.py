#!/usr/bin/env python3
"""Independent gzip/zlib encoders plus hand-built RFC 1951 edge alphabets."""
import binascii
import gzip
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile
import zlib

def packed(bits):
    out = bytearray((len(bits) + 7) // 8)
    for i, bit in enumerate(bits):
        out[i // 8] |= bit << (i % 8)
    return bytes(out)

def field(bits, value, n):
    bits.extend((value >> i) & 1 for i in range(n))

def wrap(raw, data, flags=0, extra=b'', name=b'', comment=b''):
    header = bytearray(b'\x1f\x8b\x08' + bytes([flags]) + bytes(6))
    if flags & 4:
        header.extend(struct.pack('<H', len(extra)) + extra)
    if flags & 8:
        header.extend(name + b'\0')
    if flags & 16:
        header.extend(comment + b'\0')
    if flags & 2:
        header.extend(struct.pack('<H', binascii.crc32(header) & 65535))
    return header + raw + struct.pack('<II', binascii.crc32(data), len(data))

def rare(empty):
    b = []
    field(b, 1, 1); field(b, 2, 2)
    field(b, 0, 5); field(b, 0, 5); field(b, 14, 4)
    order = [16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1]
    for symbol in order:
        field(b, int(symbol in (0, 1)), 3)
    lengths = [0] * 258
    lengths[256] = 1
    if not empty:
        lengths[65] = 1
    b.extend(lengths)
    b.extend([0] if empty else [0]*17 + [1])
    return packed(b), b'' if empty else b'A'*17

def main():
    decoder = str(Path(sys.argv[1]).resolve())
    host = str(Path(sys.argv[2]).resolve()) if len(sys.argv)>2 else None
    subprocess.run([decoder], check=True)
    rng = random.Random(19511952)
    payloads = [b'', b'A', bytes(range(256)), b'abcd'*1024, bytes(65536), rng.randbytes(40000),
                bytes(range(251))*300, (b'Atari POKEY\0'*4000) + rng.randbytes(1700)]
    good = []
    for data in payloads:
        for level in (0, 1, 6, 9):
            good.append((gzip.compress(data, compresslevel=level, mtime=0), data))
        for strategy in (zlib.Z_FIXED, zlib.Z_HUFFMAN_ONLY, zlib.Z_RLE):
            enc = zlib.compressobj(6, zlib.DEFLATED, 31, 8, strategy)
            good.append((enc.compress(data)+enc.flush(), data))
    for _ in range(24):
        data = rng.randbytes(rng.randrange(1, 5000)) * rng.randrange(1, 5)
        good.append((gzip.compress(data, mtime=0), data))
    for flags in range(32):
        data = b'POKEY gzip options'*50
        enc = zlib.compressobj(wbits=-15)
        good.append((wrap(enc.compress(data)+enc.flush(), data, flags, b'extra\0'*7, b'music.vgm', b'comment'), data))
    data = bytes(range(256))*300
    enc = zlib.compressobj(wbits=-15)
    chunks = [enc.compress(data[:123])+enc.flush(zlib.Z_SYNC_FLUSH),
              enc.compress(data[123:35000])+enc.flush(zlib.Z_FULL_FLUSH),
              enc.compress(data[35000:])+enc.flush()]
    good.append((wrap(b''.join(chunks), data), data))
    for empty in (False, True):
        raw, data = rare(empty)
        good.append((wrap(raw, data), data))
    good.append((gzip.compress(b'first', mtime=0)+gzip.compress(b'', mtime=0)+gzip.compress(b'second'*400, mtime=0), b'first'+b'second'*400))
    # Concatenation is a byte-stream wrapper, so it may split a VGM header.
    raw_vgm = bytearray(256)
    raw_vgm[:4] = b'Vgm '
    struct.pack_into('<I', raw_vgm, 8, 0x171)
    struct.pack_into('<I', raw_vgm, 0x34, 256-0x34)
    struct.pack_into('<I', raw_vgm, 0xb0, 1789772)
    raw_vgm += bytes([0xbb,0,71,0xbb,1,0xaf,0x63,0x66])
    struct.pack_into('<I', raw_vgm, 0x1c, 256-0x1c)
    tag = len(raw_vgm)
    text = ('VGZ test'+'\0'*11).encode('utf-16le')
    raw_vgm += b'Gd3 '+struct.pack('<II', 0x100, len(text))+text
    struct.pack_into('<I', raw_vgm, 0x14, tag-0x14)
    struct.pack_into('<I', raw_vgm, 4, len(raw_vgm)-4)
    for strategy in (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED):
        enc = zlib.compressobj(6, zlib.DEFLATED, 31, 8, strategy)
        good.append((enc.compress(raw_vgm)+enc.flush(), bytes(raw_vgm)))
    good.append((gzip.compress(raw_vgm[:100], mtime=0)+gzip.compress(raw_vgm[100:], mtime=0), bytes(raw_vgm)))
    dual = bytearray(raw_vgm)
    struct.pack_into('<I', dual, 0xb0, 0x40000000 | 1789772)
    dual[262:262] = bytes([0xbb,0x80,95,0xbb,0x81,0xa9])
    struct.pack_into('<I', dual, 0x14, tag+6-0x14)
    struct.pack_into('<I', dual, 4, len(dual)-4)
    for level in (0, 6, 9):
        good.append((gzip.compress(dual, compresslevel=level, mtime=0), bytes(dual)))
    for modifier in (0x20, 0xc0, 0xc1, 0xe0, 0xff):
        for original in (raw_vgm, dual):
            volume = bytearray(original)
            volume[0x7c] = modifier
            good.append((gzip.compress(volume, mtime=0), bytes(volume)))
    # Extra-header pointers/entries can straddle independently compressed
    # members. Compare public packed playback with its expanded input.
    extra = bytearray(dual)
    struct.pack_into('<IIII', extra, 0xbc, 4, 12, 8, 10)
    extra[0xcc:0xd2] = bytes([1, 0x1e])+struct.pack('<I', 1773447)
    extra[0xd2:0xdb] = bytes([2, 0x1e, 0])+struct.pack('<H', 64)+bytes([0x1e, 1])+struct.pack('<H', 0x8001)
    for level in (0, 6, 9):
        good.append((gzip.compress(extra, compresslevel=level, mtime=0), bytes(extra)))
    for split in (0xbf, 0xc5, 0xd0, 0xd6):
        good.append((gzip.compress(extra[:split], mtime=0)+gzip.compress(extra[split:], mtime=0), bytes(extra)))
    # Reserved-command operands are opaque even across gzip-member boundaries.
    reserved = bytearray()
    for first,last,operands in ((0x32,0x3e,1),(0x40,0x4e,2),(0xc9,0xcf,3),(0xd7,0xdf,3),(0xe2,0xff,4)):
        for opcode in range(first,last+1):
            reserved.extend(bytes([opcode])+bytes([0x66,0xbb,0x61,0xff])[:operands])
    for original in (raw_vgm,dual):
        extended=bytearray(original)
        gd3=struct.unpack_from('<I',extended,0x14)[0]+0x14
        extended[256:256]=reserved
        struct.pack_into('<I',extended,0x14,gd3+len(reserved)-0x14)
        struct.pack_into('<I',extended,4,len(extended)-4)
        for level in (0,6):good.append((gzip.compress(extended,compresslevel=level,mtime=0),bytes(extended)))
        split=256+13*2+2  # between the two 0x40 operands, after payload EOF
        good.append((gzip.compress(extended[:split],mtime=0)+gzip.compress(extended[split:],mtime=0),bytes(extended)))
    bad = []
    base = bytearray(gzip.compress(b'bad checksum'*100, mtime=0))
    for pos in (2, 3, len(base)-8, len(base)-4):
        x = base.copy(); x[pos] ^= 0x20 if pos==3 else 1; bad.append(bytes(x))
    raw, data = rare(False)
    x = bytearray(wrap(raw,data,2)); x[10] ^= 1; bad.append(bytes(x))
    bad.extend([wrap(b'\x07', b''), wrap(b'\x01\x01\x00\x00\x00A', b'A'), bytes(base)+b'junk'])
    # Reserved fixed literal 286; invalid distance 2 before two bytes exist.
    def fixed(symbol):
        if symbol <= 143: code, n = symbol+48, 8
        elif symbol <= 255: code, n = symbol-144+400, 9
        elif symbol <= 279: code, n = symbol-256, 7
        else: code, n = symbol-280+192, 8
        return [(code>>i)&1 for i in range(n-1,-1,-1)]
    bad.append(wrap(packed([1,1,0]+fixed(286)), b''))
    bad.append(wrap(packed([1,1,0]+fixed(65)+fixed(257)+[0,0,0,0,1]), b'A'))
    # Reserved distance codes, and history must not cross a gzip member.
    bad.append(wrap(packed([1,1,0]+fixed(65)+fixed(257)+[1,1,1,1,0]), b'A'))
    bad.append(gzip.compress(b'A', mtime=0)+wrap(packed([1,1,0]+fixed(257)+[0]*5), b'AAA'))
    # The output bound applies to the combined members, not each one.
    bad.append(gzip.compress(bytes(4*1024*1024), mtime=0)+gzip.compress(bytes(4*1024*1024+1), mtime=0))
    block_types = {(gz[10] >> 1)&3 for gz,_ in good[:56]}
    assert {0,1,2} <= block_types, block_types
    with tempfile.TemporaryDirectory(prefix='sauti-vgz-') as tmp:
        root = Path(tmp)
        for i,(gz,data) in enumerate(good):
            assert gzip.decompress(gz) == data
            a,b = root/'in.gz',root/'out.raw'; a.write_bytes(gz); b.write_bytes(data)
            subprocess.run([decoder,str(a),str(b)],check=True)
            if host and data[:4] == b'Vgm ':
                subprocess.run([host,str(a),str(b)],check=True)
        if host:
            for data in (b'', b'not a VGM file', bytes(256)):
                a = root/'not-vgm.gz'; a.write_bytes(gzip.compress(data, mtime=0))
                subprocess.run([host,str(a),'-unsupported'],check=True)
        for gz in bad:
            a = root/'bad.gz'; a.write_bytes(gz)
            subprocess.run([decoder,str(a),'-bad'],check=True)
            if host:
                subprocess.run([host,str(a),'-bad'],check=True)
    print(f'PASS: VGZ {len(good)} independent gzip vectors, {len(bad)} invalid cases, stored/fixed/dynamic, flags, empty alphabets, multiblock/members')
if __name__ == '__main__':
    main()
