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
    parser.add_argument("--channel",type=int,choices=range(8),default=0,
                        help="POKEY channel to measure (0..7)")
    parser.add_argument("--opposite-envelope",type=int,choices=range(16),
                        help="set the other stereo side to a fixed envelope volume")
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
                opposite=envelope if args.opposite_envelope is None else args.opposite_envelope
                stereo_volume=(opposite<<4)|envelope if args.channel<4 else (envelope<<4)|opposite
                module[6+0x21]=module[6+0x24]=stereo_volume
                module[6+0x22]=module[6+0x25]=0x1a
                module[6+0x23]=module[6+0x26]=60
                module[6+0x2b:6+0x33]=bytes([255]*8)
                module[6+0x2b+args.channel]=0
                path.write_bytes(sap[:start]+module[2:]+sap[end:])
                result=read_reference(args.asapscan.resolve(),path,1)[0]
                if len(result)!=18:
                    raise RuntimeError("expected stereo reference")
                register=(args.channel//4)*9+(args.channel%4)*2+1
                row.append(result[register]&15)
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
        print(f"channel {args.channel}, {name}: {len(different)}/256 differences; examples={different[:5]}")


if __name__=="__main__":
    main()
