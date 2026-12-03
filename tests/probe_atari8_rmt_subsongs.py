#!/usr/bin/env python3
"""Compare inferred RMT subsongs and playback with a local ASAP executable."""
import argparse
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_stereo_filters import fixture


def make_module():
    original=fixture(1,0,1,0,1,False)
    m=bytearray(original[6:6+0x46])
    seq=0x4046
    for index in range(3):
        channels=[255]*8
        channels[index]=index%2
        channels[index+4]=(index+1)%2
        m.extend(channels)
        address=seq+index*16
        m.extend((0xfe,index*2,address&255,address>>8))
        if index<2:
            m.extend((0,0,0,0))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def make_silent_module():
    m=bytearray(make_module()[6:6+0x46])
    seq=0x4046
    for line in range(7):
        if line in (0,5):
            m.extend((0,255,255,255,1,255,255,255))
        elif line in (2,3):
            m.extend((255,)*8)
        else:
            target={1:0,4:2,6:5}[line]
            address=seq+target*8
            m.extend((0xfe,target,address&255,address>>8))
            if line!=6:
                m.extend((255,)*4)
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def make_leading_silent_module():
    m=bytearray(make_module()[6:6+0x46])
    seq=0x4046
    for line in range(5):
        if line in (0,1):
            m.extend((255,)*8)
        elif line==3:
            m.extend((0,255,255,255,1,255,255,255))
        else:
            target={2:0,4:3}[line]
            address=seq+target*8
            m.extend((0xfe,target,address&255,address>>8))
            if line!=4:
                m.extend((255,)*4)
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('parser_test',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=100)
    a=p.parse_args()
    if not 1<=a.frames<=1000:
        p.error('frames must be 1..1000')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-subsongs-') as tmp:
        path=Path(tmp)/'multi.rmt'
        path.write_bytes(make_module())
        parsed=subprocess.run([str(a.parser_test.resolve()),str(path)],capture_output=True,text=True,check=True).stdout
        match=re.search(r'inferred subsongs (\d+):([^)]*)\)',parsed)
        if not match:
            raise RuntimeError(f'no inferred subsongs: {parsed}')
        lines=[int(x) for x in match.group(2).split()]
        if int(match.group(1))!=3 or lines!=[0,2,4]:
            raise RuntimeError(f'unexpected inferred subsongs: {parsed}')
        sap=Path(tmp)/'multi.sap'
        subprocess.run([str(a.asapscan.with_name('asapconv').resolve()),'-o',str(sap),str(path)],check=True,capture_output=True)
        header=sap.read_bytes().split(b'\xff\xff',1)[0]
        if not re.search(rb'(?m)^SONGS 3\r?$',header):
            raise RuntimeError(f'reference did not detect three songs: {header!r}')
        for song,line in enumerate(lines):
            ref=read_reference(a.asapscan.resolve(),path,a.frames,song)
            run=subprocess.run([str(a.dump.resolve()),str(path),str(a.frames),'--start-line',str(line)],check=True,capture_output=True,text=True)
            actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
            if len(actual)!=a.frames:
                raise RuntimeError('incorrect trace length')
            for frame,(left,right) in enumerate(zip(actual,ref)):
                if left!=right:
                    raise RuntimeError(f'song={song} line={line} frame={frame}: Sauti={left} ASAP={right}')
            subprocess.run([sys.executable,str(Path(__file__).with_name('compare_atari8_rmt_registers.py')),
                            str(path),str(a.asapscan),str(a.dump),str(a.frames),
                            '--song',str(song),'--start-line',str(line),'--strict'],
                           check=True,capture_output=True,text=True)
        path.write_bytes(make_silent_module())
        parsed=subprocess.run([str(a.parser_test.resolve()),str(path)],capture_output=True,text=True,check=True).stdout
        if not re.search(r'inferred subsongs 2: 0 5\)',parsed):
            raise RuntimeError(f'silent entry was not omitted: {parsed}')
        subprocess.run([str(a.asapscan.with_name('asapconv').resolve()),'-o',str(sap),str(path)],check=True,capture_output=True)
        header=sap.read_bytes().split(b'\xff\xff',1)[0]
        if not re.search(rb'(?m)^SONGS 2\r?$',header):
            raise RuntimeError(f'reference did not detect two songs: {header!r}')
        for song,line in enumerate((0,5)):
            ref=read_reference(a.asapscan.resolve(),path,a.frames,song)
            run=subprocess.run([str(a.dump.resolve()),str(path),str(a.frames),'--start-line',str(line)],check=True,capture_output=True,text=True)
            actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
            if actual!=ref:
                raise RuntimeError(f'silent-loop fixture: song={song} line={line} differs')
        path.write_bytes(make_leading_silent_module())
        parsed=subprocess.run([str(a.parser_test.resolve()),str(path)],capture_output=True,text=True,check=True).stdout
        if not re.search(r'inferred subsongs 1: 3\)',parsed):
            raise RuntimeError(f'leading silent entry was not omitted: {parsed}')
        ref=read_reference(a.asapscan.resolve(),path,a.frames,0)
        run=subprocess.run([str(a.dump.resolve()),str(path),str(a.frames),'--auto-start'],check=True,capture_output=True,text=True)
        actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
        if actual!=ref:
            raise RuntimeError('leading silent loop: automatic start differs from ASAP')
    print(f'PASS: three subsongs, {3*a.frames} stereo register rows')
    print(f'PASS: silent two-pattern loop omitted, {2*a.frames} stereo register rows')
    print(f'PASS: leading silent loop omitted, {a.frames} stereo register rows')


if __name__=='__main__':
    main()
