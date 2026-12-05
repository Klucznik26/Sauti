#!/usr/bin/env python3
"""Compare reproducible mixed synthetic instrument effects with local ASAP."""
import argparse
import random
import re
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments


def make_case(original, rng, wide=False):
    data=bytearray(original)
    m=memoryview(data)[6:]
    speed=rng.choice((1,2,3,4))
    channel=rng.randrange(4)
    m[6]=speed
    m[0x2b:0x2f]=bytes([255]*4)
    m[0x2b+channel]=0
    m[0x27]=0xc0|rng.randrange(10,45)
    m[0x1a]=rng.choice((0,0x18,0x80))
    m[0x1c]=rng.choice((0,1,2,4))
    m[0x1d]=rng.randrange(4)
    m[0x1e]=rng.choice((0,1,255))
    m[0x18]=rng.choice((0,1,0x40,0x80,0xc0))
    m[0x20]=rng.choice((0,1,2,254,255))
    for base in (0x21,0x24):
        distortion=rng.choice((0,2,4,6,8,10,12,14))
        command=rng.randrange(8)
        parameter=rng.choice((0,1,2,0x12,0x80,0xff))
        m[base]=rng.choice((0x55,0xaa,0xff))
        m[base+1]=(command<<4)|distortion|rng.randrange(2)
        m[base+2]=parameter
    if wide:
        m[0x27]=0xc0|rng.randrange(61)
        m[0x18]=rng.randrange(256)
        m[0x1a]=rng.randrange(256)
        m[0x1b]=rng.randrange(16)<<4
        m[0x1c]=rng.choice((0,1,2,4,16,255))
        m[0x1e]=rng.randrange(256)
        m[0x20]=rng.randrange(256)
        for base in (0x21,0x24):
            m[base]=rng.randrange(256)
            m[base+1]=rng.randrange(256)
            m[base+2]=rng.randrange(256)
    return data


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fixture",type=Path)
    parser.add_argument("dump",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("--cases",type=int,default=200)
    parser.add_argument("--frames",type=int,default=16)
    parser.add_argument("--seed",type=int,default=20261130)
    parser.add_argument("--wide",action="store_true",help="use the full encoded parameter and note ranges")
    parser.add_argument("--asapconv",type=Path,help="ASAP converter; defaults to asapconv beside asapscan")
    args=parser.parse_args()
    original=args.fixture.read_bytes()
    if len(original)!=6+0x33 or original[6:10]!=b"RMT4":
        parser.error("expected the generated mono fixture")
    if not 1<=args.cases<=10000 or not 1<=args.frames<=1000:
        parser.error("invalid case or frame count")
    rng=random.Random(args.seed)
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-effects-") as tmp:
        path=Path(tmp)/"fixture.rmt"
        reference_path=Path(tmp)/"reference.sap"
        path.write_bytes(original)
        converter=args.asapconv or args.asapscan.with_name("asapconv")
        subprocess.run([str(converter.resolve()),"-o",str(reference_path),str(path)],check=True,capture_output=True)
        sap=reference_path.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            raise RuntimeError("reference SAP must contain one module segment at $4000")
        segment_start,segment_end=matches[0]
        for case in range(args.cases):
            data=make_case(original,rng,args.wide)
            path.write_bytes(data)
            header=sap[:segment_start]
            header=re.sub(rb"(?m)^TIME [^\r\n]*",b"TIME 05:00",header)
            header=header.replace(b"TYPE B\r\n",b"TYPE B\r\nFASTPLAY "+str(312//data[12]).encode()+b"\r\n",1)
            reference_path.write_bytes(header+data[2:]+sap[segment_end:])
            reference=read_reference(args.asapscan.resolve(),reference_path,args.frames)
            result=subprocess.run([str(args.dump.resolve()),str(path),str(args.frames)],
                                  check=True,capture_output=True,text=True)
            actual=[[int(x,16) for x in line.split()[1:]] for line in result.stdout.splitlines()]
            if len(actual)!=args.frames:
                raise RuntimeError(f"case {case}: incorrect trace length")
            for frame,(left,right) in enumerate(zip(actual,reference)):
                if left!=right:
                    raise RuntimeError(f"seed={args.seed} case={case} frame={frame} "
                                       f"instrument={data[6+0x14:6+0x27].hex()} "
                                       f"track={data[6+0x27:6+0x2f].hex()} speed={data[12]} "
                                       f"Sauti={left} ASAP={right}")
    print(f"PASS: {args.cases} mixed-effect fixtures, {args.cases*args.frames} register rows")


if __name__=="__main__":
    main()
