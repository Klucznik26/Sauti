#!/usr/bin/env python3
"""Compare 8-bit RMT track-index wrap with a local ASAP player."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_filters import fixture as stereo_fixture


def make_module(original, cross_byte=False, stereo=False):
    if len(original)!=6+0x33 or original[6:10]!=b'RMT4':
        raise ValueError('expected mono player fixture')
    m=bytearray(original[6:6+0x27])
    m[4]=0; m[5]=1; m[6]=1
    if stereo:
        m[3]=ord('8')
    m[0x22]=m[0x25]=0x0a
    m[0x23]=m[0x26]=0
    if cross_byte:
        track=bytearray((3,3,0x7e))
        for i in range(126):
            track.extend((0xc0|(i%61),3))
        track.append(5)
    else:
        track=bytearray()
        for i in range(128):
            track.extend((0xc0|(i%61),3))
    assert len(track)==256
    m.extend(track)
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    m.extend(bytes(8 if stereo else 4))
    m.extend((0xfe,0,sequence&255,sequence>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--cross-byte',action='store_true')
    p.add_argument('--stereo',action='store_true')
    p.add_argument('--frames',type=int)
    a=p.parse_args()
    frames=a.frames or (129 if a.cross_byte else 270)
    if not 1<=frames<=15000:
        p.error('frames must be 1..15000')
    original=a.fixture.read_bytes(); data=make_module(original,a.cross_byte,a.stereo)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-track-wrap-') as tmp:
        rmt=Path(tmp)/'module.rmt'; sap_path=Path(tmp)/'reference.sap'
        rmt.write_bytes(stereo_fixture(1,0,1,0,1,False) if a.stereo else original)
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
        ref=read_reference(a.asapscan.resolve(),sap_path,frames)
        run=subprocess.run([str(a.dump.resolve()),str(rmt),str(frames)],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
        if len(actual)!=frames:
            raise RuntimeError('incorrect trace length')
        for frame,(left,right) in enumerate(zip(actual,ref)):
            if left!=right:
                raise RuntimeError(f'frame={frame}: Sauti={left} ASAP={right}')
    print(f'PASS: track-index wrap cross_byte={a.cross_byte}, {frames} register rows')


if __name__=='__main__':
    main()
