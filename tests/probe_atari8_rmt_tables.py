#!/usr/bin/env python3
"""Compare multi-entry RMT instrument-table effects with a local ASAP."""
import argparse
import random
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_effect_matrix import make_case


def table_case(original, rng, retrigger=False):
    data=make_case(original,rng)
    length=rng.randint(2,5)
    loop=rng.randrange(length)
    values=[rng.choice((0,1,2,254,255)) for _ in range(length)]
    extra=length-1
    data[6+0x21:6+0x21]=bytes(values[1:])
    m=memoryview(data)[6:]
    m[0x14]=12+extra
    m[0x15]=12+loop
    m[0x16]=16+extra
    m[0x17]=13+extra
    m[0x18]=rng.choice((0,0x40,0x80,0xc0))|rng.choice((0,1,2,4))
    m[0x20]=values[0]
    m[0x12]=0x27+extra
    m[14:16]=struct.pack("<H",0x402b+extra)
    jump=0x2f+extra
    m[jump+2:jump+4]=struct.pack("<H",0x402b+extra)
    data[4:6]=struct.pack("<H",0x4032+extra)
    if retrigger:
        initial=bytes(m[0x27+extra:0x29+extra])
        m.release()
        track=6+0x27+extra
        data[track:track+4]=initial+bytes((0x7e,0xd8,3,0x3e,61))
        m=memoryview(data)[6:]
        sequence=0x2e+extra
        m[14:16]=struct.pack("<H",0x4000+sequence)
        m[sequence+6:sequence+8]=struct.pack("<H",0x4000+sequence)
        data[4:6]=struct.pack("<H",0x4035+extra)
    return data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("fixture",type=Path)
    p.add_argument("dump",type=Path)
    p.add_argument("asapscan",type=Path)
    p.add_argument("--asapconv",type=Path)
    p.add_argument("--cases",type=int,default=200)
    p.add_argument("--frames",type=int,default=50)
    p.add_argument("--seed",type=int,default=20261202)
    p.add_argument("--retrigger",action="store_true",help="restart the instrument on a second note")
    a=p.parse_args()
    original=a.fixture.read_bytes()
    if len(original)!=6+0x33 or original[6:10]!=b"RMT4":
        p.error("expected the generated mono fixture")
    if not 1<=a.cases<=10000 or not 1<=a.frames<=1000:
        p.error("invalid case or frame count")
    rng=random.Random(a.seed)
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-tables-") as tmp:
        path=Path(tmp)/"fixture.rmt"; sap_path=Path(tmp)/"reference.sap"
        path.write_bytes(original)
        converter=a.asapconv or a.asapscan.with_name("asapconv")
        subprocess.run([str(converter.resolve()),"-o",str(sap_path),str(path)],check=True,capture_output=True)
        sap=sap_path.read_bytes()
        matches=[(start,end) for addr,start,end in segments(sap) if addr==0x4000]
        if len(matches)!=1:
            raise RuntimeError("reference SAP must contain one RMT segment at $4000")
        start,end=matches[0]
        for case in range(a.cases):
            data=table_case(original,rng,a.retrigger); path.write_bytes(data)
            header,count=re.subn(rb"(?m)^TIME [^\r\n]*",b"TIME 05:00",sap[:start])
            if count!=1 or header.count(b"TYPE B\r\n")!=1 or b"FASTPLAY " in header:
                raise RuntimeError("unexpected reference SAP timing/header layout")
            header=header.replace(b"TYPE B\r\n",b"TYPE B\r\nFASTPLAY "+str(312//data[12]).encode()+b"\r\n",1)
            sap_path.write_bytes(header+data[2:]+sap[end:])
            reference=read_reference(a.asapscan.resolve(),sap_path,a.frames)
            proc=subprocess.run([str(a.dump.resolve()),str(path),str(a.frames)],check=True,capture_output=True,text=True)
            actual=[[int(x,16) for x in row.split()[1:]] for row in proc.stdout.splitlines()]
            if len(actual)!=a.frames:
                raise RuntimeError("incorrect trace length")
            for frame,(left,right) in enumerate(zip(actual,reference)):
                if len(left)!=9 or left!=right:
                    instrument_end=6+0x14+data[6+0x16]+3
                    raise RuntimeError(f"seed={a.seed} case={case} frame={frame} speed={data[12]} "
                                       f"instrument={data[6+0x14:instrument_end].hex()} "
                                       f"Sauti={left} ASAP={right}")
    print(f"PASS: {a.cases} multi-entry table fixtures, {a.cases*a.frames} register rows (retrigger={a.retrigger})")


if __name__=="__main__":
    main()
