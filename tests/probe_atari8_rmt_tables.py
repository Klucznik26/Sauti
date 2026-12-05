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


def long_table_case(original, rng, crossing=False, wide=False):
    """Build an instrument with independently sized table and envelope."""
    base=make_case(original,rng)
    length=rng.choice((242,243)) if crossing else rng.choice((1,2,3,5,16,63,120,200,241,rng.randint(1,220)))
    steps=rng.randint(1,min(20,((258 if crossing else 256)-12-length)//3))
    instrument=bytearray(base[6+0x14:6+0x20])
    instrument[0]=11+length
    instrument[1]=12+rng.randrange(length)
    instrument[2]=12+length+3*(steps-1)
    instrument[3]=12+length+3*rng.randrange(steps)
    instrument[4]=rng.choice((0,0x40,0x80,0xc0))|rng.choice((0,1,2,4,15,31,63))
    instrument.extend(rng.choice((0,1,2,254,255)) for _ in range(length))
    for _ in range(steps):
        instrument.extend(base[6+rng.choice((0x21,0x24)):][:3])
    if wide:
        instrument[6]=rng.randrange(256)
        instrument[7]=rng.randrange(16)<<4
        instrument[8]=rng.choice((0,1,2,3,7,15,31,127,255))
        instrument[9]=rng.randrange(4)
        instrument[10]=rng.randrange(256)
        for offset in range(12+length,len(instrument),3):
            instrument[offset]=rng.randrange(256)
            instrument[offset+1]=rng.randrange(256)
            instrument[offset+2]=rng.randrange(256)
    data=bytearray(base[:6+0x14])+instrument+base[6+0x27:6+0x33]
    module=memoryview(data)[6:]
    track=0x14+len(instrument)
    sequence=track+4
    module[0x12]=track&255
    module[0x13]=(0x4000+track)>>8
    module[14:16]=struct.pack('<H',0x4000+sequence)
    module[sequence+6:sequence+8]=struct.pack('<H',0x4000+sequence)
    data[4:6]=struct.pack('<H',0x4000+len(module)-1)
    return data


def speed_command(data, speed):
    """Insert a speed command before the first track event."""
    if not 0 <= speed <= 255:
        raise ValueError("speed must be in 0..255")
    data=bytearray(data)
    module=memoryview(data)[6:]
    track=module[0x12]+256*module[0x13]-0x4000
    sequence=int.from_bytes(module[14:16],"little")-0x4000
    module.release()
    data[6+track:6+track]=bytes((0x3f,speed))
    sequence+=2
    module=memoryview(data)[6:]
    module[14:16]=struct.pack('<H',0x4000+sequence)
    module[sequence+6:sequence+8]=struct.pack('<H',0x4000+sequence)
    data[4:6]=struct.pack('<H',0x4000+len(module)-1)
    return data


def v2_fastplay(data, fastplay, ntsc=False):
    """Add draft-v2 metadata to a generated v1 fixture."""
    data=bytearray(data)
    data[13]=2
    metadata=b'RMX1\x9b'+(b'NTSC\x9b' if ntsc else b'')+b'FASTPLAY '+str(fastplay).encode()+b'\x9b\x00\x60'
    end=0x2000+len(metadata)-1
    return data+struct.pack('<HH',0x2000,end)+metadata+struct.pack('<HHH',0x02e0,0x02e1,end)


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
    p.add_argument("--long",action="store_true",help="vary table and envelope lengths up to 256 instrument bytes")
    p.add_argument("--crossing",action="store_true",help="probe envelope steps crossing the 8-bit index boundary")
    p.add_argument("--wide",action="store_true",help="vary all effect and envelope byte values in long instruments")
    p.add_argument("--zero-speed",action="store_true",help="test a zero initial song speed")
    p.add_argument("--zero-command",action="store_true",help="test a zero speed-change command")
    p.add_argument("--song-speed",type=int,help="set the initial song speed (0..255)")
    p.add_argument("--command-speed",type=int,help="insert a speed-change command (0..255)")
    p.add_argument("--fastplay",type=int,help="compare v2 FASTPLAY against an equivalent SAP schedule")
    a=p.parse_args()
    if sum((a.long,a.crossing,a.retrigger))>1:
        p.error("--long, --crossing and --retrigger cannot be combined")
    if a.wide and not (a.long or a.crossing):
        p.error("--wide requires --long or --crossing")
    original=a.fixture.read_bytes()
    if len(original)!=6+0x33 or original[6:10]!=b"RMT4":
        p.error("expected the generated mono fixture")
    if not 1<=a.cases<=10000 or not 1<=a.frames<=1000:
        p.error("invalid case or frame count")
    if a.fastplay is not None and not 1<=a.fastplay<=32767:
        p.error("FASTPLAY must be in 1..32767")
    if any(value is not None and not 0<=value<=255 for value in (a.song_speed,a.command_speed)):
        p.error("song and command speeds must be in 0..255")
    if (a.zero_speed and a.song_speed is not None) or (a.zero_command and a.command_speed is not None):
        p.error("use only one option for each speed")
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
            data=long_table_case(original,rng,a.crossing,a.wide) if a.long or a.crossing else table_case(original,rng,a.retrigger)
            if a.zero_speed or a.song_speed is not None:
                data[11]=0 if a.zero_speed else a.song_speed
            if a.zero_command or a.command_speed is not None:
                data=speed_command(data,0 if a.zero_command else a.command_speed)
            path.write_bytes(v2_fastplay(data,a.fastplay) if a.fastplay is not None else data)
            header,count=re.subn(rb"(?m)^TIME [^\r\n]*",b"TIME 05:00",sap[:start])
            if count!=1 or header.count(b"TYPE B\r\n")!=1 or b"FASTPLAY " in header:
                raise RuntimeError("unexpected reference SAP timing/header layout")
            fastplay=a.fastplay if a.fastplay is not None else 312//data[12]
            header=header.replace(b"TYPE B\r\n",b"TYPE B\r\nFASTPLAY "+str(fastplay).encode()+b"\r\n",1)
            sap_path.write_bytes(header+data[2:]+sap[end:])
            reference=read_reference(a.asapscan.resolve(),sap_path,a.frames)
            proc=subprocess.run([str(a.dump.resolve()),str(path),str(a.frames)],capture_output=True,text=True)
            if proc.returncode:
                raise RuntimeError(f"Sauti exit={proc.returncode} {proc.stderr.strip()} reference first rows={reference[:3]}")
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
