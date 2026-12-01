#!/usr/bin/env python3
"""Compare simultaneous synthetic stereo RMT instruments with local ASAP."""
import argparse
import random
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_filters import fixture
from probe_atari8_rmt_tables import v2_fastplay


def retrigger_fixture(speed, switch=False, tempo=False):
    original=fixture(speed,0,1,0,1,False)[6:]
    if tempo:
        track0=bytes((0x3f,2,0xd8,3,0x7e,0x3f,5,0xde,7,0xbf,0))
        track1=bytes((0x3f,3,0xd8,7,0xbe,0x3f,1,0xd2,3,0xbf,0))
    elif switch:
        track0=bytes((0xd8,3,0x7d,1,0xde,7,0x3e,61))
        track1=bytes((0xd8,7,0xbd,2,0xd2,3,0x3e,61))
    else:
        track0=bytes((0xd8,3,0x7e,0xde,3,0x3e,61))
        track1=bytes((0xd8,7,0xbe,0xd2,7,0x3e,60))
    module=bytearray(original[:0x3e]+track0+track1)
    sequence=len(module)
    module[14:16]=struct.pack("<H",0x4000+sequence)
    module[0x14:0x18]=bytes((0x3e,0x3e+len(track0),0x40,0x40))
    module+=bytes((0,1,255,255,0,1,255,255,0xfe,0,sequence,0x40))
    return b"\xff\xff"+struct.pack("<HH",0x4000,0x4000+len(module)-1)+module


def make_case(rng, retrigger=False, switch=False, tempo=False, wide=False):
    speed=rng.randrange(1,5)
    data=bytearray(retrigger_fixture(speed,switch,tempo) if retrigger or switch or tempo else fixture(speed,0,1,0,1,False))
    m=memoryview(data)[6:]
    for base in (0x18,0x2b):
        m[base+4]=rng.choice((0,1,0x40,0x80,0xc0))
        m[base+5]=rng.choice((0,0,0x18,0x80))
        m[base+6]=rng.choice((0,0x18,0x80))
        m[base+8]=rng.choice((0,1,4))
        m[base+9]=rng.randrange(4)
        m[base+10]=rng.choice((0,1,255))
        m[base+12]=rng.choice((0,1,2,254,255))
        for step in (13,16):
            m[base+step]=rng.choice((0x55,0xaa,0xff))
            control=(rng.randrange(8)<<4)|rng.choice((0,2,4,6,8,10,12,14))|rng.randrange(2)
            if rng.randrange(4)==0:
                control|=0x80
            m[base+step+1]=control
            m[base+step+2]=rng.choice((0,1,2,0x12,0x80,0xff))
        if wide:
            m[base+4]=rng.randrange(256)
            m[base+5]=rng.randrange(256)
            m[base+6]=rng.randrange(256)
            m[base+7]=rng.randrange(16)<<4
            m[base+8]=rng.choice((0,1,2,4,16,255))
            m[base+10]=rng.randrange(256)
            m[base+12]=rng.randrange(256)
            for step in (13,16):
                m[base+step]=rng.randrange(256)
                m[base+step+1]=rng.randrange(256)
                m[base+step+2]=rng.randrange(256)
    sequence=int.from_bytes(m[14:16],"little")-0x4000
    for ch in range(8):
        m[sequence+ch]=rng.choice((0,0,1,1,255))
    if tempo:
        m[sequence]=0
        m[sequence+1]=1
    if all(v==255 for v in m[sequence:sequence+8]):
        m[sequence]=0
    return data


def expand_tables(data, rng):
    """Relocate both instruments and tracks while extending their tables."""
    data=bytearray(data)
    lengths=[rng.randint(2,5),rng.randint(2,5)]
    loops=[rng.randrange(length) for length in lengths]
    values=[[rng.choice((0,1,2,254,255)) for _ in range(length)] for length in lengths]
    extras=[length-1 for length in lengths]
    data[6+0x2b+13:6+0x2b+13]=bytes(values[1][1:])
    data[6+0x18+13:6+0x18+13]=bytes(values[0][1:])
    m=memoryview(data)[6:]
    for index,base in enumerate((0x18,0x2b+extras[0])):
        m[base]=12+extras[index]
        m[base+1]=12+loops[index]
        m[base+2]=16+extras[index]
        m[base+3]=13+extras[index]
        m[base+4]=(m[base+4]&0xc0)|rng.choice((0,1,2,4))
        m[base+12]=values[index][0]
    m[0x12:0x14]=struct.pack("<H",0x402b+extras[0])
    m[0x14]=(m[0x14]+sum(extras))&255
    m[0x15]=(m[0x15]+sum(extras))&255
    old_sequence=int.from_bytes(m[14:16],"little")
    sequence=old_sequence+sum(extras)
    m[14:16]=struct.pack("<H",sequence)
    offset=sequence-0x4000
    m[offset+10:offset+12]=struct.pack("<H",sequence)
    data[4:6]=struct.pack("<H",0x4000+len(m)-1)
    return data


def randomize_notes(data, rng, retrigger=False, switch=False, tempo=False):
    """Change encoded note numbers without modifying volume or instruments."""
    data=bytearray(data)
    module=memoryview(data)[6:]
    offsets=(2,7) if tempo else ((0,4) if switch else ((0,3) if retrigger else (0,)))
    for track in range(2):
        address=module[0x14+track]+256*module[0x16+track]-0x4000
        for relative in offsets:
            pos=address+relative
            module[pos]=(module[pos]&0xc0)|rng.randrange(61)
    return data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("dump",type=Path)
    p.add_argument("asapscan",type=Path)
    p.add_argument("--asapconv",type=Path)
    p.add_argument("--cases",type=int,default=200)
    p.add_argument("--frames",type=int,default=16)
    p.add_argument("--seed",type=int,default=20261201)
    p.add_argument("--start-case",type=int,default=0,help="skip earlier generated cases while preserving the random stream")
    p.add_argument("--progress-every",type=int,default=0,help="report progress after this many checked cases (0 disables reporting)")
    modes=p.add_mutually_exclusive_group()
    modes.add_argument("--retrigger",action="store_true",help="add independent note retriggers on both tracks")
    modes.add_argument("--switch",action="store_true",help="change volume and switch instruments on both tracks")
    modes.add_argument("--tempo",action="store_true",help="combine simultaneous speed commands and track jumps")
    p.add_argument("--tables",action="store_true",help="use two multi-entry instrument tables")
    p.add_argument("--wide",action="store_true",help="use unrestricted effect and control bytes")
    p.add_argument("--wide-notes",action="store_true",help="vary all encoded track notes across their full valid range")
    audctl=p.add_mutually_exclusive_group()
    audctl.add_argument("--clear-audctl",action="store_true",help="clear manual AUDCTL in generated instruments")
    audctl.add_argument("--force-audctl",type=lambda value:int(value,0),help="set both manual AUDCTL bytes")
    p.add_argument("--audctl0",type=lambda value:int(value,0),help="override instrument 0 AUDCTL")
    p.add_argument("--audctl1",type=lambda value:int(value,0),help="override instrument 1 AUDCTL")
    p.add_argument("--channel-map",help="override the eight track numbers as 16 hexadecimal digits")
    p.add_argument("--save-case",type=Path,help="save the first selected generated RMT case")
    p.add_argument("--engine-speed",type=int,choices=range(1,9),help="override the generated engine speed")
    p.add_argument("--fastplay",type=int,help="compare v2 FASTPLAY with an equivalent SAP schedule")
    p.add_argument("--ntsc",action="store_true",help="compare v2 NTSC timing (requires --fastplay)")
    p.add_argument("--show-around",type=int,help="print a small trace window for the first selected case")
    p.add_argument("--timed-writes",action="store_true",help="use experimental staggered register writes")
    a=p.parse_args()
    if not 1<=a.cases<=10000 or not 1<=a.frames<=1000 or not 0<=a.start_case<a.cases:
        p.error("invalid case or frame count")
    if a.progress_every<0:
        p.error("progress interval must be nonnegative")
    if any(value is not None and not 0<=value<=255 for value in (a.force_audctl,a.audctl0,a.audctl1)):
        p.error("invalid AUDCTL")
    if a.fastplay is not None and not 1<=a.fastplay<=32767:
        p.error("FASTPLAY must be in 1..32767")
    if a.ntsc and a.fastplay is None:
        p.error("--ntsc requires --fastplay")
    if (a.clear_audctl or a.force_audctl is not None) and (a.audctl0 is not None or a.audctl1 is not None):
        p.error("independent and global AUDCTL overrides cannot be combined")
    if a.channel_map:
        try:
            channel_map=bytes.fromhex(a.channel_map)
        except ValueError:
            p.error("invalid channel map")
        if len(channel_map)!=8 or any(value not in (0,1,255) for value in channel_map):
            p.error("channel map needs eight track bytes (00, 01 or ff)")
    rng=random.Random(a.seed)
    with tempfile.TemporaryDirectory(prefix="sauti-rmt-polyphonic-") as tmp:
        path=Path(tmp)/"fixture.rmt"
        reference_path=Path(tmp)/"reference.sap"
        path.write_bytes(fixture(1,0,1,0,1,False))
        converter=a.asapconv or a.asapscan.with_name("asapconv")
        subprocess.run([str(converter.resolve()),"-o",str(reference_path),str(path)],check=True,capture_output=True)
        sap=reference_path.read_bytes()
        matches=[(start,end) for addr,start,end in segments(sap) if addr==0x4000]
        if len(matches)!=1:
            raise RuntimeError("reference SAP must contain one RMT segment at $4000")
        start,end=matches[0]
        for case in range(a.cases):
            data=make_case(rng,a.retrigger,a.switch,a.tempo,a.wide)
            if a.wide_notes:
                data=randomize_notes(data,rng,a.retrigger,a.switch,a.tempo)
            if a.engine_speed is not None:
                data[12]=a.engine_speed
            if a.clear_audctl:
                data[6+0x18+5]=data[6+0x2b+5]=0
            if a.force_audctl is not None:
                data[6+0x18+5]=data[6+0x2b+5]=a.force_audctl
            if a.audctl0 is not None:
                data[6+0x18+5]=a.audctl0
            if a.audctl1 is not None:
                data[6+0x2b+5]=a.audctl1
            if a.channel_map:
                sequence=int.from_bytes(data[20:22],"little")-0x4000
                data[6+sequence:6+sequence+8]=channel_map
            if a.tables:
                data=expand_tables(data,rng)
            if case<a.start_case:
                continue
            tested_data=v2_fastplay(data,a.fastplay,a.ntsc) if a.fastplay is not None else data
            if a.save_case and case==a.start_case:
                a.save_case.write_bytes(tested_data)
            path.write_bytes(tested_data)
            header,time_count=re.subn(rb"(?m)^TIME [^\r\n]*",b"TIME 05:00",sap[:start])
            if time_count!=1 or header.count(b"TYPE B\r\n")!=1 or b"FASTPLAY " in header:
                raise RuntimeError("unexpected reference SAP timing/header layout")
            fastplay=a.fastplay if a.fastplay is not None else 312//data[12]
            header=header.replace(b"TYPE B\r\n",b"TYPE B\r\nFASTPLAY "+str(fastplay).encode()+b"\r\n",1)
            if a.ntsc:
                header=header.replace(b"TYPE B\r\n",b"NTSC\r\nTYPE B\r\n",1)
            reference_path.write_bytes(header+data[2:]+sap[end:])
            ref=read_reference(a.asapscan.resolve(),reference_path,a.frames)
            command=[str(a.dump.resolve()),str(path),str(a.frames)]
            if a.timed_writes:
                command.append("--timed-writes")
            result=subprocess.run(command,check=True,capture_output=True,text=True)
            actual=[[int(x,16) for x in line.split()[1:]] for line in result.stdout.splitlines()]
            if len(actual)!=a.frames:
                raise RuntimeError("incorrect trace length")
            if a.show_around is not None and case==a.start_case:
                for frame in range(max(0,a.show_around-2),min(a.frames,a.show_around+3)):
                    print(f"frame={frame} Sauti={actual[frame]} ASAP={ref[frame]}",flush=True)
            for frame,(left,right) in enumerate(zip(actual,ref)):
                if len(left)!=18 or left!=right:
                    ins0=int.from_bytes(data[6+0x10:6+0x12],"little")-0x4000
                    ins1=int.from_bytes(data[6+0x12:6+0x14],"little")-0x4000
                    track0=data[6+0x14]+256*data[6+0x16]-0x4000
                    raise RuntimeError(f"seed={a.seed} case={case} frame={frame} speed={data[12]} "
                                       f"instrument0={data[6+ins0:6+ins1].hex()} "
                                       f"instrument1={data[6+ins1:6+track0].hex()} "
                                       f"channels={data[6+int.from_bytes(data[20:22],'little')-0x4000:][:8].hex()} "
                                       f"Sauti={left} ASAP={right}")
            checked=case-a.start_case+1
            if a.progress_every and checked%a.progress_every==0:
                print(f"Checked {checked}/{a.cases-a.start_case} fixtures",flush=True)
    count=a.cases-a.start_case
    print(f"PASS: {count} polyphonic fixtures, {count*a.frames} register rows (retrigger={a.retrigger}, switch={a.switch}, tempo={a.tempo}, tables={a.tables})")


if __name__=="__main__":
    main()
