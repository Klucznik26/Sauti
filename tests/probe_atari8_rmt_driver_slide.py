#!/usr/bin/env python3
"""Compare volume slide against a supplied 4x stereo SAP driver."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from probe_atari8_rmt_driver_tuning import read_reference, segments


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("fixture",type=Path)
    parser.add_argument("reference_sap",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("sauti_dump",type=Path)
    parser.add_argument("--channel",type=int,choices=(0,4),default=0)
    args=parser.parse_args()
    original=args.fixture.read_bytes()
    if len(original)!=6+0x37 or original[6:10]!=b"RMT8":
        parser.error("expected stereo fixture from test_atari8_rmt_player")
    sap=args.reference_sap.read_bytes()
    if not re.search(rb"(?:^|[\r\n])FASTPLAY[ \t]+78(?:[\r\n]|$)",sap[:sap.index(b"\xff\xff")]):
        parser.error("expected a FASTPLAY 78 reference SAP")
    matches=[s for s in segments(sap) if s[0]==int.from_bytes(original[2:4],"little")]
    if len(matches)!=1:
        parser.error("SAP must contain exactly one segment at the fixture load address")
    _,start,end=matches[0]
    total=errors=0
    examples=[]
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-driver-slide-") as tmp:
        path=Path(tmp)/"probe.sap"
        module_path=Path(tmp)/"probe.rmt"
        for slide in (0,0x10,0x40,0x80,0xff):
            for minimum in (0,4,12):
                for track,envelope in ((15,15),(7,15),(15,8),(7,8)):
                    module=bytearray(original)
                    module[6+6]=4
                    module[6+0x1a]=slide
                    module[6+0x1b]=minimum<<4
                    module[6+0x27]=((track&3)<<6)|24
                    module[6+0x28]=track>>2
                    module[6+0x21]=module[6+0x24]=envelope*17
                    module[6+0x22]=module[6+0x25]=0x1a
                    module[6+0x23]=module[6+0x26]=60
                    module[6+0x2b:6+0x33]=bytes([255]*8)
                    module[6+0x2b+args.channel]=0
                    path.write_bytes(sap[:start]+module[2:]+sap[end:])
                    module_path.write_bytes(module)
                    reference=read_reference(args.asapscan.resolve(),path,40)
                    proc=subprocess.run([str(args.sauti_dump.resolve()),str(module_path),"40"],
                                        capture_output=True,text=True,check=True)
                    rows=proc.stdout.splitlines()
                    if len(rows)!=40:
                        raise RuntimeError("missing Sauti rows")
                    for tick,(line,ref) in enumerate(zip(rows,reference)):
                        register=(args.channel//4)*9+1
                        actual=int(line.split()[1+register],16)&15
                        expected=ref[register]&15
                        total+=1
                        if actual!=expected:
                            errors+=1
                            if len(examples)<12:
                                examples.append((slide,minimum,track,envelope,tick,actual,expected))
    print(f"channel {args.channel} slide: {total-errors}/{total} equal; examples "
          f"(slide, minimum, track, envelope, frame, Sauti, reference): {examples}")


if __name__=="__main__":
    main()
