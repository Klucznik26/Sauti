#!/usr/bin/env python3
"""Probe independently placed stereo filter/linked-bass interactions."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def fixture(speed,left_filter,left_bass,right_filter,right_bass,alternate):
    module=bytearray(0x52)
    module[:8]=b"RMT8"+bytes((64,4,speed,1))
    for offset,address in ((8,0x4010),(10,0x4014),(12,0x4016),(14,0x4046)):
        module[offset:offset+2]=struct.pack("<H",address)
    module[0x10:0x18]=bytes((0x18,0x40,0x2b,0x40,0x3e,0x42,0x40,0x40))
    for address in (0x18,0x2b):
        module[address:address+19]=bytes((12,12,16,13,0,0,0,0,0,0,0,0,0,
                                          0xff,0x0a,0,0xff,0x0a,0))
    module[0x26]=0x8a
    module[0x29]=0x0a if alternate else 0x8a
    module[0x39]=module[0x3c]=0x06
    module[0x3e:0x42]=bytes((0xd8,3,0x3e,63))
    module[0x42:0x46]=bytes((0xd8,7,0x3e,63))
    module[0x46:0x4e]=bytes([255]*8)
    module[0x46+left_filter]=0
    module[0x46+left_bass]=1
    module[0x4a+right_filter]=0
    module[0x4a+right_bass]=1
    module[0x4e:]=bytes((0xfe,0,0x46,0x40))
    return b"\xff\xff"+struct.pack("<HH",0x4000,0x4051)+module


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("--reference-sap",type=Path,help="optional local stereo SAP with a standard driver")
    parser.add_argument("--frames",type=int,default=24)
    args=parser.parse_args()
    if not 1<=args.frames<=1000:
        parser.error("frames must be 1..1000")
    cases=0
    sap=None
    if args.reference_sap:
        sap=args.reference_sap.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            parser.error("reference SAP must contain one module segment at $4000")
        segment_start,segment_end=matches[0]
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-stereo-filter-") as tmp:
        path=Path(tmp)/"fixture.rmt"
        for speed in range(1,5):
            for left_filter in (0,1):
                for left_bass in (1,3):
                    if left_filter==left_bass:
                        continue
                    for right_filter in (0,1):
                        for right_bass in (1,3):
                            if right_filter==right_bass:
                                continue
                            for alternate in (False,True):
                                module=fixture(speed,left_filter,left_bass,right_filter,right_bass,alternate)
                                path.write_bytes(module)
                                reference_path=path
                                if sap is not None:
                                    header=sap[:segment_start]
                                    header,count=re.subn(rb"(?m)^FASTPLAY[ \t]+[0-9]+",
                                                        f"FASTPLAY {312//speed}".encode("ascii"),header)
                                    if count!=1:
                                        raise RuntimeError("reference SAP needs exactly one FASTPLAY header")
                                    reference_path=Path(tmp)/"reference.sap"
                                    reference_path.write_bytes(header+module[2:]+sap[segment_end:])
                                try:
                                    ref=read_reference(args.asapscan.resolve(),reference_path,args.frames)
                                except RuntimeError as exc:
                                    raise RuntimeError(f"reference rejected speed={speed} left={left_filter}/{left_bass} "
                                                       f"right={right_filter}/{right_bass} alternate={alternate}") from exc
                                result=subprocess.run([str(args.dump.resolve()),str(path),str(args.frames)],
                                                      check=True,capture_output=True,text=True)
                                actual=[[int(v,16) for v in row.split()[1:]] for row in result.stdout.splitlines()]
                                if len(actual)!=args.frames:
                                    raise RuntimeError("incorrect Sauti trace length")
                                for tick,(a,b) in enumerate(zip(actual,ref)):
                                    if len(a)!=18 or len(b)!=18 or a!=b:
                                        raise RuntimeError(f"speed={speed} left={left_filter}/{left_bass} "
                                                           f"right={right_filter}/{right_bass} alternate={alternate} "
                                                           f"tick={tick}: Sauti={a} ASAP={b}")
                                cases+=1
    print(f"PASS: {cases} stereo filter/bass fixtures, {cases*args.frames} register rows")


if __name__=="__main__":
    main()
