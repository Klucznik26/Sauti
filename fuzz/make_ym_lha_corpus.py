#!/usr/bin/env python3
"""Original synthetic LH5/LHA fuzz seeds; optional local real archive inputs."""
import pathlib
import struct
import sys

out = pathlib.Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)

def bits(fields):
    s = ''.join(f'{v:0{n}b}' for v,n in fields)
    s += '0' * (-len(s) % 8)
    return int(s, 2).to_bytes(len(s)//8, 'big')

def fixed(count, sym, pos=0):
    return [(count,16),(0,5),(0,5),(0,9),(sym,9),(0,4),(pos,4)]

def crc(data):
    v = 0
    for b in data:
        v ^= b
        for _ in range(8):
            v = (v >> 1) ^ (0xa001 if v & 1 else 0)
    return v

def wrap(raw, payload, method):
    name = b'x.ym'
    h = bytearray(24 + len(name))
    h[0] = len(h)-2
    h[2:7] = method
    struct.pack_into('<II', h, 7, len(payload), len(raw))
    h[19] = 0x20
    h[21] = len(name)
    h[22:22+len(name)] = name
    struct.pack_into('<H',h,22+len(name),crc(raw))
    h[1] = sum(h[2:]) & 255
    return bytes(h) + payload + b'\0'

def raw_seed(name, fields, count):
    (out / name).write_bytes(b'\0'+struct.pack('<H',count-1)+bits(fields))

raw_seed('fixed-literal',fixed(3,65),3)
raw_seed('overlap',fixed(1,88)+fixed(1,509),257)
raw_seed('dictionary',fixed(1,509,13)+[(4095,12)],256)
raw_seed('dynamic',[(6,16),(4,5),(0,3),(0,3),(1,3),(0,2),(1,3),
                    (67,9),(0,1),(45,9),(1,1),(1,1),(0,4),(0,4),(0x15,6)],6)
raw_seed('bad-symbol',fixed(1,511),1)
raw_seed('zero-block',fixed(0,65),1)

for magic in (b'YM2!',b'YM3!',b'YM3b',b'YM5!LeOnArD!',b'YM6!LeOnArD!'):
    raw = magic + bytes(14)
    packed = bits([f for b in raw for f in fixed(1,b)])
    for method,payload in ((b'-lh0-',raw),(b'-lh5-',packed)):
        arc = wrap(raw,payload,method)
        name = magic[:4].hex() + method.decode()
        for mode in (1,2):
            (out / f'{name}-{mode}').write_bytes(bytes([mode])+arc)
        (out / f'{name}-truncated').write_bytes(b'\1'+arc[:-3])
for directory in sys.argv[2:]:
    for p in pathlib.Path(directory).rglob('*'):
        if not p.is_file() or p.stat().st_size>16383:
            continue
        data=p.read_bytes()
        if data[2:7] != b'-lh5-' or len(data)<24:
            continue
        n=struct.unpack_from('<I',data,11)[0]
        if 0<n<=65536:
            import hashlib
            (out / ('real-'+hashlib.sha256(data).hexdigest())).write_bytes(b'\1'+data)
