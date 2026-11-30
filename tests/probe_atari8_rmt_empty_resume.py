#!/usr/bin/env python3
"""Probe retained track cursors after an empty RMT pattern channel."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def make_module(original):
    if len(original)!=6+0x33 or original[6:10]!=b'RMT4':
        raise ValueError('expected mono player fixture')
    m=bytearray(original[6:22])
    m[4]=0; m[5]=1; m[6]=1
    instrument=original[6+0x14:6+0x27]
    tracks=[bytes((0xd8,3,0xde,3,0xe4,3,0x3e,255)),
            bytes((0xd0,3,0xff)),bytes((0xd2,3,0x3e,255))]
    m[8:16]=struct.pack('<HHHH',0x4010,0x4012,0x4015,0)
    m.extend(struct.pack('<H',0x4018))
    m.extend(bytes(6))
    m.extend(instrument)
    m[0x18+14]=m[0x18+17]=0x0a # use note-based pitch
    m[0x18+15]=m[0x18+18]=0
    addresses=[]
    for track in tracks:
        addresses.append(0x4000+len(m))
        m.extend(track)
    m[0x12:0x18]=bytes([v&255 for v in addresses]+[v>>8 for v in addresses])
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    m.extend((0,1,0,0, 255,2,2,2, 0xfe,1,(sequence+4)&255,(sequence+4)>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=270)
    a=p.parse_args()
    if not 1<=a.frames<=15000:
        p.error('frames must be 1..15000')
    original=a.fixture.read_bytes()
    data=make_module(original)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-empty-resume-') as tmp:
        rmt=Path(tmp)/'module.rmt'; sap_path=Path(tmp)/'reference.sap'
        rmt.write_bytes(original)
        subprocess.run([str(a.asapscan.with_name('asapconv').resolve()),'-o',str(sap_path),str(rmt)],check=True,capture_output=True)
        sap=sap_path.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            raise RuntimeError('reference SAP must contain one module segment')
        start,end=matches[0]
        header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',sap[:start])
        if n!=1:
            raise RuntimeError('unexpected SAP TIME header')
        sap_path.write_bytes(header+data[2:]+sap[end:])
        rmt.write_bytes(data)
        ref=read_reference(a.asapscan.resolve(),sap_path,a.frames)
        run=subprocess.run([str(a.dump.resolve()),str(rmt),str(a.frames)],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
        if len(actual)!=a.frames:
            raise RuntimeError('incorrect trace length')
        for frame,(left,right) in enumerate(zip(actual,ref)):
            if left!=right:
                raise RuntimeError(f'frame={frame}: Sauti={left} ASAP={right}')
    print(f'PASS: empty channel with retained track, {a.frames} register rows')


if __name__=='__main__':
    main()
