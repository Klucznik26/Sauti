#!/usr/bin/env python3
"""Probe independent stereo slides when one track changes its volume."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path
from probe_atari8_rmt_driver_tuning import read_reference, segments


def make_module(left,right,new,slide,envelope):
    m=bytearray(0x3f)
    m[:16]=b"RMT8"+bytes((64,4,4,1,0x10,0x40,0x12,0x40,0x14,0x40,0x33,0x40))
    m[0x10:0x16]=bytes((0x16,0x40,0x29,0x2f,0x40,0x40))
    m[0x16:0x29]=bytes((12,12,16,13,0,0,slide,0,0,0,0,0,0,
                        envelope*17,0x18,2,envelope*17,0x18,2))
    m[0x29:0x2f]=bytes((((left&3)<<6)|24,left>>2,((new&3)<<6)|0x3d,new>>2,0x3e,62))
    m[0x2f:0x33]=bytes((((right&3)<<6)|24,right>>2,0x3e,63))
    m[0x33:0x3b]=bytes((0,255,255,255,1,255,255,255))
    m[0x3b:0x3f]=bytes((0xfe,0,0x33,0x40))
    return bytes((255,255,0,0x40,0x3e,0x40))+m


def configure_module(module, song_speed, minimum, retrigger, second_envelope,
                     alternate_distortion, pause):
    module=bytearray(module)
    module[6+5]=song_speed
    module[6+0x1d]=minimum<<4
    if retrigger:
        module[6+0x2b]=(module[6+0x2b]&0xc0)|30
    if second_envelope is not None:
        module[6+0x26]=second_envelope*17
    if alternate_distortion:
        module[6+0x24]=0x14
    if pause is not None:
        module[6+0x2b:6+0x2b]=bytes((0x3e,pause))
        module[6+0x13]+=2
        module[6+14]+=2
        module[4]+=2
        module[-2]+=2
    return module


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("reference_sap",type=Path)
    parser.add_argument("asapscan",type=Path)
    parser.add_argument("sauti_dump",type=Path)
    parser.add_argument("--frames",type=int,default=12)
    parser.add_argument("--envelope",type=int,choices=range(16),default=5)
    parser.add_argument("--second-envelope",type=int,choices=range(16),
                        help="use a different volume for the second envelope step")
    parser.add_argument("--minimum",type=int,choices=range(16),default=0)
    parser.add_argument("--retrigger",action="store_true",help="use a note instead of a volume-only event")
    parser.add_argument("--pause",type=int,choices=range(1,63),help="insert an extended pause before the volume change")
    parser.add_argument("--alternate-distortion",action="store_true",help="alternate direct-frequency waveform distortions")
    parser.add_argument("--song-speed",type=int,choices=range(1,256),default=4)
    args=parser.parse_args()
    if not 1<=args.frames<=1000:
        parser.error("frames must be 1..1000")
    sap=args.reference_sap.read_bytes()
    if not re.search(rb"(?:^|[\r\n])FASTPLAY[ \t]+78(?:[\r\n]|$)",sap[:sap.index(b"\xff\xff")]):
        parser.error("expected a FASTPLAY 78 reference SAP")
    matches=[x for x in segments(sap) if x[0]==0x4000]
    if len(matches)!=1:
        parser.error("SAP must have one module segment at $4000")
    _,start,end=matches[0]
    total=errors=0
    by_channel={0:0,4:0}
    examples=[]
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-stereo-slide-") as tmp:
        path=Path(tmp)/"probe.sap"; module_path=Path(tmp)/"probe.rmt"
        for initial in (7,10,15):
            for new in (0,4,10,15):
                for slide in (0x10,0x18,0x40,0x80):
                    module=configure_module(make_module(initial,initial,new,slide,args.envelope),
                                            args.song_speed,args.minimum,args.retrigger,
                                            args.second_envelope,args.alternate_distortion,args.pause)
                    path.write_bytes(sap[:start]+module[2:]+sap[end:])
                    module_path.write_bytes(module)
                    reference=read_reference(args.asapscan.resolve(),path,args.frames)
                    result=subprocess.run([str(args.sauti_dump.resolve()),str(module_path),str(args.frames)],
                                          capture_output=True,text=True,check=True)
                    lines=result.stdout.splitlines()
                    if len(lines)!=args.frames:
                        raise RuntimeError("missing Sauti rows")
                    for tick,(line,ref) in enumerate(zip(lines,reference)):
                        actual=[int(v,16) for v in line.split()[1:]]
                        for ch,index in ((0,1),(4,10)):
                            total+=1
                            if (actual[index]&15)!=(ref[index]&15):
                                errors+=1
                                by_channel[ch]+=1
                                if len(examples)<16:
                                    examples.append((initial,new,slide,tick,ch,actual[index]&15,ref[index]&15))
    print(f"stereo changes: {total-errors}/{total} equal; errors by channel {by_channel}; examples "
          f"(initial, new, slide, frame, channel, Sauti, reference): {examples}")


if __name__=="__main__":
    main()
