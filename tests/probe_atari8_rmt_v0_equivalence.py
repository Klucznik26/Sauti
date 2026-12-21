#!/usr/bin/env python3
"""Diagnostic: compare v1 PCM with a v0 data-layout transplant.

This legacy probe reports differences and exits nonzero when PCM differs.
Historical v0 and v1 intentionally have different startup pipelines, so
this is NOT a v0 conformance gate. Use test_atari8_rmt_v0_playback.py for
original-player register goldens. transplant() remains a layout helper.
"""
import argparse
import subprocess
import tempfile
from pathlib import Path


def transplant(data):
    if len(data)<22 or data[:2]!=b"\xff\xff" or data[6:10] not in (b"RMT4",b"RMT8") or data[13]!=1:
        raise ValueError("expected a version 1 RMT module")
    base=int.from_bytes(data[2:4],"little")
    end=int.from_bytes(data[4:6],"little")
    size=end-base+1
    if end<base or size<16 or len(data)<size+6:
        raise ValueError("invalid first segment")
    original=data[6:6+size]
    segment=bytearray(original)
    table=int.from_bytes(original[8:10],"little")-base
    tracks=int.from_bytes(original[10:12],"little")-base
    if table<16 or tracks<table or tracks>size or (tracks-table)%2 or tracks-table>128:
        raise ValueError("invalid instrument table")
    for slot in range(table,tracks,2):
        address=int.from_bytes(original[slot:slot+2],"little")
        if not address:
            continue
        offset=address-base
        if offset<0 or offset+12>size:
            raise ValueError("instrument header outside module")
        instrument=original[offset:]
        table_end, table_loop, env_end, env_loop=instrument[:4]
        if not (12<=table_loop<=table_end<=19 and table_end+1<=env_loop<=env_end and
                (env_end-table_end-1)%3==0 and (env_loop-table_end-1)%3==0 and
                (env_end-table_end-1)//3<=31 and env_end+3<=len(instrument) and
                not instrument[5]&~0x81 and instrument[9]<=3):
            raise ValueError(f"instrument {(slot-table)//2} cannot be represented in v0")
        old=bytearray(16)
        old[:table_end-11]=instrument[12:table_end+1]
        old[8]=((env_end-table_end-1)//3<<3)|(table_end-12)
        old[9]=((env_loop-table_end-1)//3<<3)|(table_loop-12)
        old[10]=instrument[4]
        old[11]=instrument[6]
        old[12]=(instrument[7]&0xf0)|((instrument[5]&0x80)>>6)|(instrument[5]&1)
        old[13:16]=instrument[8:11]
        old.extend(instrument[table_end+1:env_end+3])
        address=base+len(segment)
        if address+len(old)>65536:
            raise ValueError("transplanted module exceeds address space")
        segment[slot:slot+2]=address.to_bytes(2,"little")
        segment.extend(old)
    segment[7]=0
    return b"\xff\xff"+base.to_bytes(2,"little")+(base+len(segment)-1).to_bytes(2,"little")+segment


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module",type=Path)
    parser.add_argument("renderer",type=Path)
    parser.add_argument("--seconds",type=int,default=1)
    args=parser.parse_args()
    if not 1<=args.seconds<=120:
        parser.error("seconds must be 1..120")
    data=args.module.read_bytes()
    try:
        legacy=transplant(data)
    except ValueError as exc:
        parser.error(str(exc))
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-v0-") as temp:
        temp=Path(temp)
        modern=temp/"modern.rmt"; old=temp/"legacy.rmt"
        modern_pcm=temp/"modern.raw"; old_pcm=temp/"legacy.raw"
        modern.write_bytes(data); old.write_bytes(legacy)
        for module, output in ((modern,modern_pcm),(old,old_pcm)):
            subprocess.run([str(args.renderer.resolve()),str(module),str(output),str(args.seconds)],check=True)
        expected=args.seconds*48000*2*(2 if data[9]==ord("8") else 1)
        if modern_pcm.stat().st_size!=expected or old_pcm.stat().st_size!=expected:
            raise SystemExit("FAIL: unexpected PCM length")
        if modern_pcm.read_bytes()!=old_pcm.read_bytes():
            raise SystemExit("DIFFERENT: v0/v1 PCM differ (expected for historical startup; not a conformance failure)")
    print(f"DIAGNOSTIC: identical transplanted v0/v1 PCM for {args.seconds} seconds: {args.module}")


if __name__=="__main__":
    main()
