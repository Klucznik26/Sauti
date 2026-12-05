#!/usr/bin/env python3
"""Compare overlapping RMT instrument data with local ASAP."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_filters import fixture


def shared_module():
    m=bytearray(fixture(1,0,1,0,1,False)[6:6+0x18])
    m[4]=64; m[5]=1
    m[0x10:0x14]=struct.pack('<HH',0x4018,0x4028)
    first=bytearray((12,12,25,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0))
    second=bytearray((12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0))
    m.extend(first); m.extend(second)
    track0=0x4000+len(m)
    m.extend((0xd8,3,0x3e,63))
    track1=0x4000+len(m)
    m.extend((0xde,7,0x3e,63))
    m[0x14:0x18]=bytes((track0&255,track1&255,track0>>8,track1>>8))
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    m.extend((0,1,0,1,0,1,0,1,0xfe,0,sequence&255,sequence>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def sequence_module():
    m=bytearray(fixture(1,0,1,0,1,False)[6:6+0x18])
    m[4]=64; m[5]=1
    m[0x10:0x14]=struct.pack('<HH',0x4020,0)
    m[0x14:0x18]=bytes((0x18,0x1c,0x40,0x40))
    m.extend((0xd8,3,0x3e,63,0xde,3,0x3e,63))
    # The envelope's first three bytes are also the first sequence entries.
    m.extend((13,12,14,14,0,0,0,0,0,0,0,0,0,0))
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    m.extend((1,1,1,1,1,1,1,1,0xfe,0,sequence&255,sequence>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def instrument_after_sequence():
    m=bytearray(fixture(1,0,1,0,1,False)[6:6+0x18])
    m[4]=64; m[5]=1
    m[0x14:0x18]=bytes((0x18,0x1c,0x40,0x40))
    m.extend((0xd8,3,0x3e,63,0xde,3,0x3e,63))
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    m.extend((0,1,0,1,0,1,0,1,0xfe,0,sequence&255,sequence>>8))
    m[0x10:0x14]=struct.pack('<HH',0x4000+len(m),0)
    m.extend((12,12,16,13,0,0,0,0,0,0,0,0,0,0xff,0x0a,0,0xff,0x0a,0))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('dump',type=Path); p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=100)
    p.add_argument('--sequence',action='store_true',help='overlap envelope and sequence data')
    p.add_argument('--start-in-sequence',action='store_true',help='place instrument after sequence loop')
    a=p.parse_args()
    if not 1<=a.frames<=15000:
        p.error('frames must be 1..15000')
    data=instrument_after_sequence() if a.start_in_sequence else (sequence_module() if a.sequence else shared_module())
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-shared-instruments-') as tmp:
        rmt=Path(tmp)/'module.rmt'; sap_path=Path(tmp)/'reference.sap'
        rmt.write_bytes(fixture(1,0,1,0,1,False))
        subprocess.run([str(a.asapscan.with_name('asapconv').resolve()),'-o',str(sap_path),str(rmt)],check=True,capture_output=True)
        sap=sap_path.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            raise RuntimeError('reference SAP must contain one module segment')
        start,end=matches[0]
        header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',sap[:start])
        if n!=1:
            raise RuntimeError('unexpected SAP TIME header')
        sap_path.write_bytes(header+data[2:]+sap[end:]); rmt.write_bytes(data)
        ref=read_reference(a.asapscan.resolve(),sap_path,a.frames)
        run=subprocess.run([str(a.dump.resolve()),str(rmt),str(a.frames)],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
        if len(actual)!=a.frames:
            raise RuntimeError('incorrect trace length')
        for frame,(left,right) in enumerate(zip(actual,ref)):
            if left!=right:
                raise RuntimeError(f'frame={frame}: Sauti={left} ASAP={right}')
    label='instrument after sequence' if a.start_in_sequence else ('overlapping sequence' if a.sequence else 'overlapping instruments')
    print(f'PASS: stereo {label}, {a.frames} register rows')


if __name__=='__main__':
    main()
