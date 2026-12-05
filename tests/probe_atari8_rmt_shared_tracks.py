#!/usr/bin/env python3
"""Compare overlapping RMT tracks that share a suffix against local ASAP."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_filters import fixture


def shared_module(jump=False):
    m=bytearray(fixture(1,0,1,0,1,False)[6:6+0x3e])
    m[4]=2 if jump else 3; m[5]=1
    m[0x14]=0x3e; m[0x15]=0x40
    m.extend((0xbf,4,0xde,3,0xe4,3,0x7e) if jump else (0xd8,3,0xde,3,0xe4,3,0x7e))
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    m.extend((0,1,0,1,0,1,0,1,0xfe,0,sequence&255,sequence>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def sequence_module(start_in_sequence=False):
    m=bytearray(fixture(1,0,1,0,1,False)[6:6+0x3e])
    m[4]=4; m[5]=1
    m[0x14]=0x3e; m[0x15]=0x40
    m.extend((0xd8,3,0xde,3))
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    if start_in_sequence:
        m[0x14]=sequence&255; m[0x16]=sequence>>8
    m.extend((0,1,0,1,0,1,0,1,0xfe,0,sequence&255,sequence>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=100)
    p.add_argument('--jump',action='store_true',help='jump from the first track into the shared suffix')
    p.add_argument('--sequence',action='store_true',help='continue tracks into sequence bytes')
    p.add_argument('--start-in-sequence',action='store_true',help='start a track at the sequence')
    p.add_argument('--inside-sequence',action='store_true',help='start track 1 one byte into the first sequence line')
    a=p.parse_args()
    if not 1<=a.frames<=15000:
        p.error('frames must be 1..15000')
    data=sequence_module(a.start_in_sequence) if a.sequence or a.start_in_sequence or a.inside_sequence else shared_module(a.jump)
    if a.inside_sequence:
        data=bytearray(data)
        address=int.from_bytes(data[20:22],'little')+1
        data[6+4]=2  # restart before the shared track reads the jump bytes
        data[6+0x15]=address&255; data[6+0x17]=address>>8
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-shared-tracks-') as tmp:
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
    print(f'PASS: stereo tracks jump={a.jump} sequence={a.sequence} start_in_sequence={a.start_in_sequence} inside_sequence={a.inside_sequence}, {a.frames} register rows')


if __name__=='__main__':
    main()
