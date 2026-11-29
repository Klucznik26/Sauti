#!/usr/bin/env python3
"""Compare stereo RMT speed/volume transitions against a local ASAP."""
import argparse
import subprocess
import struct
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_stereo_slide_change import make_module


def make_retrigger_module(left,right,new,slide):
    def event(note,volume):
        return bytes((((volume&3)<<6)|note,volume>>2))
    instrument=bytes((12,12,16,13,0,0,slide,0,0,0,0,0,0,
                      0x55,0x18,2,0x55,0x18,2))
    track_left=event(24,left)+bytes((0x3e,2))+event(0x3d,new)+bytes((0x7e,))+event(30,left)+bytes((0x3e,58))
    track_right=event(24,right)+bytes((0x3e,3))+event(0x3d,15-new)+bytes((0xbe,))+event(18,right)+bytes((0x3e,56))
    left_offset=0x16+len(instrument)
    right_offset=left_offset+len(track_left)
    sequence_offset=right_offset+len(track_right)
    module=bytearray(sequence_offset+12)
    module[:8]=b"RMT8"+bytes((64,4,1,1))
    for offset,address in ((8,0x4010),(10,0x4012),(12,0x4014),(14,0x4000+sequence_offset)):
        module[offset:offset+2]=struct.pack("<H",address)
    module[0x10:0x12]=struct.pack("<H",0x4016)
    module[0x12:0x16]=bytes((left_offset,right_offset,0x40,0x40))
    module[0x16:left_offset]=instrument
    module[left_offset:right_offset]=track_left
    module[right_offset:sequence_offset]=track_right
    module[sequence_offset:sequence_offset+8]=bytes((0,255,255,255,1,255,255,255))
    module[sequence_offset+8:]=bytes((0xfe,0,sequence_offset,0x40))
    return b"\xff\xff"+struct.pack("<HH",0x4000,0x4000+len(module)-1)+module


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("--frames",type=int,default=60)
    parser.add_argument("--retrigger",action="store_true",help="use independent retrigger/volume events on both sides")
    args=parser.parse_args()
    if not 1<=args.frames<=1000:
        parser.error("frames must be 1..1000")
    cases=rows=0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-stereo-speed-") as tmp:
        module=Path(tmp)/"fixture.rmt"
        for speed in range(1,5):
            for left in (7,15):
                for right in (5,10):
                    for new in (0,4,15):
                        for slide in (0x18,0x80):
                            data=bytearray(make_retrigger_module(left,right,new,slide) if args.retrigger else
                                           make_module(left,right,new,slide,5))
                            data[6+6]=speed
                            module.write_bytes(data)
                            reference=read_reference(args.asapscan.resolve(),module,args.frames)
                            result=subprocess.run([str(args.dump.resolve()),str(module),str(args.frames)],
                                                  check=True,capture_output=True,text=True)
                            actual=[[int(x,16) for x in line.split()[1:]] for line in result.stdout.splitlines()]
                            if len(actual)!=args.frames:
                                raise RuntimeError("incorrect Sauti trace length")
                            for frame,(a,b) in enumerate(zip(actual,reference)):
                                if len(a)!=18 or len(b)!=18 or a!=b:
                                    raise RuntimeError(f"speed={speed} left={left} right={right} new={new} "
                                                       f"slide={slide} frame={frame}: Sauti={a} ASAP={b}")
                            cases+=1; rows+=args.frames
    print(f"PASS: {cases} stereo multi-speed fixtures, {rows} complete register rows")


if __name__=="__main__":
    main()
