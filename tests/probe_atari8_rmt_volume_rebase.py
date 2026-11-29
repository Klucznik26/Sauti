#!/usr/bin/env python3
"""Measure the slide accumulator after volume-only track events."""
import argparse
import tempfile
from pathlib import Path
from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_slide_change import make_module


def simulate(initial,new,slide,mode):
    accumulator=initial*256
    phase=128
    volume=initial
    result=[]
    for tick in range(40):
        if mode=="phase":
            if tick>=2 and volume:
                total=phase+slide
                phase=total&255
                if total>=256:
                    volume-=1
            if tick==16:
                volume=new
            result.append(volume)
            continue
        if tick>=2:
            accumulator=max(0,accumulator-slide)
        if tick==16:
            fraction=accumulator&255
            if mode=="preserve":
                accumulator=new*256+fraction
            elif mode=="borrow":
                accumulator=max(0,new*256+fraction-(256 if fraction else 0))
            else:
                accumulator=new*256
        level=min(new if tick>=16 else initial,(accumulator+127)//256)
        result.append(level)
    return result


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("reference_sap",type=Path)
    parser.add_argument("asapscan",type=Path)
    args=parser.parse_args()
    sap=args.reference_sap.read_bytes()
    if b"FASTPLAY 78" not in sap[:sap.index(b"\xff\xff")]:
        parser.error("expected a FASTPLAY 78 reference SAP")
    sap=sap.replace(b"FASTPLAY 78",b"FASTPLAY 312",1)
    matches=[x for x in segments(sap) if x[0]==0x4000]
    if len(matches)!=1:
        parser.error("expected a FASTPLAY 78 SAP with one module segment at $4000")
    _,start,end=matches[0]
    errors={"preserve":0,"borrow":0,"reset":0,"phase":0}
    examples={key:[] for key in errors}
    total=0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-rebase-") as tmp:
        path=Path(tmp)/"probe.sap"
        for initial in (1,4,7,10,15):
            for new in (0,1,4,7,10,15):
                for slide in (0x10,0x18,0x40,0x80,0xff):
                    module=make_module(initial,15,new,slide,15)
                    path.write_bytes(sap[:start]+module[2:]+sap[end:])
                    reference=[r[1]&15 for r in read_reference(args.asapscan.resolve(),path,40)]
                    total+=len(reference)
                    for mode in errors:
                        predicted=simulate(initial,new,slide,mode)
                        for tick,(a,b) in enumerate(zip(predicted,reference)):
                            if a!=b:
                                errors[mode]+=1
                                if len(examples[mode])<5:
                                    examples[mode].append((initial,new,slide,tick,a,b))
    for mode in errors:
        print(f"{mode}: {total-errors[mode]}/{total} equal; "
              f"examples (initial,new,slide,tick,model,reference): {examples[mode]}")


if __name__=="__main__":
    main()
