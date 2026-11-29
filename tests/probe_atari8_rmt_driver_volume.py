#!/usr/bin/env python3
"""Measure a local SAP driver's volume behavior using generated fixtures."""
import argparse
import tempfile
from pathlib import Path
from probe_atari8_rmt_driver_tuning import read_reference, segments


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("fixture",type=Path)
    parser.add_argument("reference_sap",type=Path)
    parser.add_argument("asapscan",type=Path)
    args=parser.parse_args()
    original=args.fixture.read_bytes()
    if len(original)!=6+0x37 or original[6:10]!=b"RMT8":
        parser.error("expected stereo fixture from test_atari8_rmt_player")
    sap=args.reference_sap.read_bytes()
    load=int.from_bytes(original[2:4],"little")
    matches=[x for x in segments(sap) if x[0]==load]
    if len(matches)!=1:
        parser.error("SAP must contain exactly one segment at the fixture load address")
    _,start,end=matches[0]
    values=[]
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-driver-volume-") as tmp:
        path=Path(tmp)/"probe.sap"
        for track in range(16):
            row=[]
            for envelope in range(16):
                module=bytearray(original)
                module[6+0x27]=((track&3)<<6)|24
                module[6+0x28]=track>>2
                module[6+0x21]=module[6+0x24]=envelope*17
                module[6+0x22]=module[6+0x25]=0x1a
                module[6+0x23]=module[6+0x26]=60
                module[6+0x2b:6+0x33]=bytes([255]*8)
                module[6+0x2b]=0
                path.write_bytes(sap[:start]+module[2:]+sap[end:])
                result=read_reference(args.asapscan.resolve(),path,1)[0]
                if len(result)!=18:
                    raise RuntimeError("expected stereo reference")
                row.append(result[1]&15)
            values.append(row)
    candidates={
        "round(product/15)":lambda v,e:(v*e+7)//15,
        "floor(product/15)":lambda v,e:v*e//15,
        "floor((v+1)*(e+1)/16)":lambda v,e:(v+1)*(e+1)//16,
        "floor(((v+1)*(e+1)-1)/16)":lambda v,e:((v+1)*(e+1)-1)//16,
    }
    for name,formula in candidates.items():
        different=[(v,e,values[v][e],formula(v,e)) for v in range(16) for e in range(16)
                   if values[v][e]!=formula(v,e)]
        print(f"{name}: {len(different)}/256 differences; examples={different[:5]}")


if __name__=="__main__":
    main()
