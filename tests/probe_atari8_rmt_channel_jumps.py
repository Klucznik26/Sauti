#!/usr/bin/env python3
"""Compare non-leading sequence jumps with an external ASAP player."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def module(fixture, channels, channel, retained=False):
    original=fixture[6:]
    if original[:4]!=b"RMT4" or len(original)!=0x33:
        raise ValueError("expected regression mono fixture")
    base=0xfc00 if channel==3 else 0x4000
    if channel==3:
        sequence=0xfef0 if channels==4 else 0xfeec
        target=0xfefc
    elif channel==2:
        sequence=0x42f2 if channels==4 else 0x42ee
        target=sequence+(3 if channels==4 else 2)*channels
    else:
        sequence=0x4300
        target=sequence+(3 if retained else 2)*channels
    end=target-base+channels+4
    m=bytearray(end); m[:16]=original[:16]
    m[3]=ord('4' if channels==4 else '8')
    if retained:
        m[4]=0; m[5]=1
    for offset,address in ((8,base+0x10),(10,base+0x12),(12,base+0x111),
                           (14,sequence),(0x10,base+0x210)):
        struct.pack_into('<H',m,offset,address)
    for index in range(255):
        m[0x12+index]=(base+0x223)&255; m[0x111+index]=(base+0x223)>>8
    m[0x210:0x223]=original[0x14:0x27]
    m[0x223:0x227]=original[0x27:0x2b]
    if retained:
        m[0x223:0x227]=bytes((0xc0,3,0xbf,0))
        m[0x227:0x22b]=bytes((0xc0,2,0xbf,0))
        m[0x13]=0x27
    offset=sequence-base
    jump=bytearray(channels); jump[2]=target&255; jump[3]=target>>8
    jump[channel]=254
    if retained:
        m[offset:offset+channels]=bytes(channels)
        jump[0]=1; offset+=channels
    m[offset:offset+channels]=jump
    offset=target-base
    line=[255]*channels
    if not retained:
        line[0]=line[1]=0
        if channels==8: line[4]=line[5]=0
    m[offset:offset+channels]=bytes(line)
    m[offset+channels:offset+channels+4]=bytes((254,0,target&255,target>>8))
    return b'\xff\xff'+struct.pack('<HH',base,base+len(m)-1)+m


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('fixture',type=Path)
    parser.add_argument('dump',type=Path)
    parser.add_argument('asapscan',type=Path)
    args=parser.parse_args()
    fixture=args.fixture.read_bytes()
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-channel-jumps-') as tmp:
        path=Path(tmp)/'jump.rmt'
        for channels in (4,8):
            for channel in range(1,channels):
                path.write_bytes(module(fixture,channels,channel))
                ref=read_reference(args.asapscan.resolve(),path,60)
                run=subprocess.run([str(args.dump.resolve()),str(path),'60'],check=True,capture_output=True,text=True)
                actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                if actual!=ref:
                    raise RuntimeError(f'{channels=}, {channel=}: register trace mismatch')
        # ASAP's RMT scanner does not handle zero track length, so replace
        # the module segment in an equivalent reference-player SAP wrapper.
        sap=Path(tmp)/'reference.sap'
        subprocess.run([str(args.asapscan.with_name('asapconv').resolve()),'-o',str(sap),
                        str(args.fixture.resolve())],check=True,capture_output=True)
        original=sap.read_bytes()
        matches=[(start,end) for address,start,end in segments(original) if address==0x4000]
        if len(matches)!=1: raise RuntimeError('expected one reference module segment')
        start,end=matches[0]
        header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',original[:start])
        if n!=1: raise RuntimeError('unexpected reference TIME header')
        data=module(fixture,4,1,retained=True); path.write_bytes(data)
        sap.write_bytes(header+data[2:]+original[end:])
        ref=read_reference(args.asapscan.resolve(),sap,530)
        run=subprocess.run([str(args.dump.resolve()),str(path),'530'],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
        if actual!=ref or actual[511][1]!=0xab:
            raise RuntimeError('retained cursor did not reproduce the reference trace')
    print('PASS: ten non-leading jumps and a 256-row retained cursor (1130 register rows)')


if __name__=='__main__':
    main()
