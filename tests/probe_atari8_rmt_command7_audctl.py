#!/usr/bin/env python3
"""Compare alternate command 7 with equivalent fixed AUDCTL in local ASAP."""
import argparse
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_stereo_filters import fixture


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--all',action='store_true',help='check all non-reserved values')
    p.add_argument('--volume',type=int,choices=range(1,16),default=15,
                   help='nonzero track volume (ASAP rejects this silent native fixture)')
    p.add_argument('--polyphonic',action='store_true',help='check simultaneous instruments on both POKEYs')
    p.add_argument('--filter',action='store_true',help='enable the first instrument filter in polyphonic cases')
    p.add_argument('--distortion',type=int,choices=range(0,16,2),default=10)
    a=p.parse_args()
    original=a.fixture.read_bytes()
    stereo=original[6:10]==b'RMT8'
    if len(original)!=6+(0x37 if stereo else 0x33) or original[6:10] not in (b'RMT4',b'RMT8'):
        p.error('expected mono or stereo RMT fixture')
    masks=(*range(0xfc),0xff) if a.all else (0,1,2,4,8,16,32,64,128,0xfb,0xff)
    count=0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-command7-audctl-') as tmp:
        candidate=Path(tmp)/'command.rmt'; reference=Path(tmp)/'fixed.rmt'
        if a.polyphonic:
            for first in (0,1,2,4,8,16,32,64,128):
                for second in (0,1,2,4,8,16,32,64,128):
                    base=bytearray(fixture(1,0,1,0,1,False))
                    fixed=bytearray(base); dynamic=bytearray(base)
                    for header,offsets,value in ((0x1d,(0x26,0x29),first),
                                                  (0x30,(0x39,0x3c),second)):
                        fixed[6+header]=value; dynamic[6+header]=0
                        for offset in offsets:
                            filter_bit=0x80 if a.filter and header==0x1d else 0
                            fixed[6+offset]=0x0a|filter_bit; fixed[6+offset+1]=0
                            dynamic[6+offset]=0x7a|filter_bit; dynamic[6+offset+1]=value
                    reference.write_bytes(fixed); candidate.write_bytes(dynamic)
                    expected=read_reference(a.asapscan.resolve(),reference,4)
                    run=subprocess.run([str(a.dump.resolve()),str(candidate),'4','--command7-audctl'],
                                       check=True,capture_output=True,text=True)
                    actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
                    if actual!=expected:
                        raise RuntimeError(f'masks={first:02x}/{second:02x}: Sauti={actual} ASAP={expected}')
                    count+=len(actual)
        else:
            for channel in range(8 if stereo else 4):
                for mask in masks:
                    base=bytearray(original)
                    base[6+0x2b:6+0x2b+(8 if stereo else 4)]=bytes([255]*(8 if stereo else 4))
                    base[6+0x2b+channel]=0
                    base[6+0x27]=((a.volume&3)<<6)|24
                    base[6+0x28]=a.volume>>2
                    base[6+0x22]=base[6+0x25]=a.distortion
                    base[6+0x23]=base[6+0x26]=0
                    fixed=bytearray(base)
                    if mask==0xff: fixed[6+0x22]=0x70|a.distortion; fixed[6+0x23]=0x80
                    else: fixed[6+0x19]=mask
                    dynamic=bytearray(base); dynamic[6+0x22]=0x70|a.distortion; dynamic[6+0x23]=mask
                    reference.write_bytes(fixed); candidate.write_bytes(dynamic)
                    expected=read_reference(a.asapscan.resolve(),reference,4)
                    run=subprocess.run([str(a.dump.resolve()),str(candidate),'4','--command7-audctl'],
                                       check=True,capture_output=True,text=True)
                    actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
                    if actual!=expected:
                        raise RuntimeError(f'channel={channel} mask={mask:02x}: Sauti={actual} ASAP={expected}')
                    count+=len(actual)
    print(f'PASS: alternate command 7, {count} register rows')


if __name__=='__main__':
    main()
