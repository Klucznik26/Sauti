#!/usr/bin/env python3
"""Compare synthetic 1x–4x RMT register traces with a local ASAP."""
import argparse
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference
from probe_atari8_rmt_pcm_transition import fixture


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dump",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("--frames",type=int,default=80)
    args=parser.parse_args()
    if not 1<=args.frames<=1000:
        parser.error("frames must be 1..1000")
    cases=rows=0
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-multispeed-") as tmp:
        path=Path(tmp)/"fixture.rmt"
        for speed in range(1,5):
            for start in (1,7,25,47):
                for with_events in (False,True):
                    track=None
                    if with_events:
                        # Initial note, pause, volume-only event, pause, new
                        # note, then finish the 64-row pattern.
                        track=bytes((0xc0,3,0x3e,2,0x7d,1,0x3e,2,0xd8,3,0x3e,57))
                    for slide in (0,0x40,0xff):
                        data=bytearray(fixture(12,60,2,start,track=track))
                        data[6+6]=speed
                        data[6+0x1a]=slide
                        path.write_bytes(data)
                        reference=read_reference(args.asapscan.resolve(),path,args.frames)
                        result=subprocess.run([str(args.dump.resolve()),str(path),str(args.frames)],
                                              check=True,capture_output=True,text=True)
                        actual=[[int(x,16) for x in line.split()[1:]] for line in result.stdout.splitlines()]
                        if len(actual)!=args.frames:
                            raise RuntimeError("incorrect Sauti trace length")
                        for frame,(left,right) in enumerate(zip(actual,reference)):
                            if left!=right:
                                raise RuntimeError(f"speed={speed} start={start} events={with_events} slide={slide} "
                                                   f"frame={frame}: Sauti={left} ASAP={right}")
                        cases+=1; rows+=args.frames
    print(f"PASS: {cases} multi-speed fixtures, {rows} complete register rows")


if __name__=="__main__":
    main()
