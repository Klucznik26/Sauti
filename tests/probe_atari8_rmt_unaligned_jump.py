#!/usr/bin/env python3
"""Compare byte-offset sequence jumps with an external ASAP RMT driver."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def module(fixture, channels, shift):
    m=bytearray(fixture[6:])
    sequence=struct.unpack_from('<H',m,14)[0]
    offset=sequence-0x4000
    m=m[:offset]
    target=sequence+channels+shift
    m.extend(bytes((254,0,target&255,target>>8)))
    m.extend(bytes([255])*(channels+shift-4))
    tracks=[255]*channels; tracks[0]=0
    if channels==8: tracks[4]=0
    m.extend(tracks)
    m.extend((254,0,target&255,target>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mono',type=Path); parser.add_argument('stereo',type=Path)
    parser.add_argument('dump',type=Path); parser.add_argument('asapscan',type=Path)
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-unaligned-') as tmp:
        path=Path(tmp)/'module.rmt'; sap=Path(tmp)/'reference.sap'
        for channels,fixture in ((4,args.mono),(8,args.stereo)):
            subprocess.run([str(args.asapscan.with_name('asapconv').resolve()),'-o',str(sap),
                            str(fixture.resolve())],check=True,capture_output=True)
            original=sap.read_bytes()
            matches=[(start,end) for address,start,end in segments(original) if address==0x4000]
            if len(matches)!=1: raise RuntimeError('expected one reference module segment')
            start,end=matches[0]
            header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',original[:start])
            if n!=1: raise RuntimeError('unexpected reference TIME header')
            for shift in range(1,channels):
                data=module(fixture.read_bytes(),channels,shift); path.write_bytes(data)
                sap.write_bytes(header+data[2:]+original[end:])
                ref=read_reference(args.asapscan.resolve(),sap,100)
                run=subprocess.run([str(args.dump.resolve()),str(path),'100'],check=True,capture_output=True,text=True)
                actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                if actual!=ref:
                    raise RuntimeError(f'{channels=}, {shift=}: register trace mismatch')
            # Sequence target can precede the sequence table but remain in
            # the loaded module. Reference SAP bypasses ASAP's file scanner.
            data=bytearray(fixture.read_bytes()[:6+0x2b]); m=bytearray(data[6:])
            target=0x4038; sequence=target+channels+4
            m.extend(bytes(sequence-0x4000+4-len(m)))
            struct.pack_into('<H',m,14,sequence)
            tracks=[255]*channels; tracks[0]=0
            if channels==8: tracks[4]=0
            off=target-0x4000; m[off:off+channels]=bytes(tracks)
            m[off+channels:off+channels+4]=bytes((254,0,target&255,target>>8))
            off=sequence-0x4000; m[off:off+4]=bytes((254,0,target&255,target>>8))
            data=b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m
            path.write_bytes(data); sap.write_bytes(header+data[2:]+original[end:])
            ref=read_reference(args.asapscan.resolve(),sap,100)
            run=subprocess.run([str(args.dump.resolve()),str(path),'100'],check=True,capture_output=True,text=True)
            actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
            if actual!=ref: raise RuntimeError(f'{channels=}: jump before sequence mismatch')
            if channels==4:
                # More than 255 successive jumps still fit within one
                # reference-player frame for this generated fixture.
                m=bytearray(fixture.read_bytes()[6:6+0x2b]); sequence=0x402b
                for index in range(256):
                    target=sequence+(index+1)*4
                    m.extend((254,0,target&255,target>>8))
                target=sequence+256*4
                m.extend((0,255,255,255,254,0,target&255,target>>8))
                data=b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m
                path.write_bytes(data); sap.write_bytes(header+data[2:]+original[end:])
                ref=read_reference(args.asapscan.resolve(),sap,100)
                run=subprocess.run([str(args.dump.resolve()),str(path),'100'],check=True,capture_output=True,text=True)
                actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                if actual!=ref: raise RuntimeError('256 consecutive sequence jumps mismatch')
                original_module=fixture.read_bytes()[6:]
                m=bytearray(0x2e); m[:16]=original_module[:16]
                for pos,address in ((8,0x4010),(10,0x4012),(12,0x4014),
                                    (14,0x402e),(0x10,0x4016)):
                    struct.pack_into('<H',m,pos,address)
                m[0x12:0x16]=bytes((0x29,0x2d,0x40,0x40))
                m[0x16:0x29]=original_module[0x14:0x27]
                m[0x29:0x2d]=original_module[0x27:0x2b]; m[0x2d]=0xff
                for _ in range(256): m.extend((1,255,255,255))
                target=0x402e+256*4
                m.extend((0,255,255,255,254,0,target&255,target>>8))
                data=b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m
                path.write_bytes(data); sap.write_bytes(header+data[2:]+original[end:])
                ref=read_reference(args.asapscan.resolve(),sap,100)
                run=subprocess.run([str(args.dump.resolve()),str(path),'100'],check=True,capture_output=True,text=True)
                actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                if actual!=ref: raise RuntimeError('256 early-ending patterns mismatch')
            if channels==8:
                # Final stereo jump may end before all eight channel bytes.
                m=bytearray(fixture.read_bytes()[6:]); m[4]=1
                sequence=struct.unpack_from('<H',m,14)[0]
                off=sequence-0x4000+8
                m[off:off+4]=bytes((0,254,sequence&255,sequence>>8))
                data=b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m
                path.write_bytes(data); sap.write_bytes(header+data[2:]+original[end:])
                ref=read_reference(args.asapscan.resolve(),sap,100)
                run=subprocess.run([str(args.dump.resolve()),str(path),'100'],check=True,capture_output=True,text=True)
                actual=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                if actual!=ref: raise RuntimeError('short final stereo jump mismatch')
    print('PASS: sequence jumps and early-ending patterns, 1500 register rows')


if __name__=='__main__':
    main()
