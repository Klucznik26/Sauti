#!/usr/bin/env python3
"""Compare randomized multi-pattern stereo sequences with a local ASAP player."""
import argparse
import random
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_polyphonic_effects import make_case
from probe_atari8_rmt_stereo_filters import fixture


def generated(rng, track_count=2, track_jumps=False, instrument_count=2, switch_instruments=False, long_pauses=False, multi_tables=False):
    data=make_case(rng,wide=True)
    m=bytearray(data[6:])
    m[4]=rng.choice((0,8,32,64,128,255)) if long_pauses else rng.randint(3,16)
    m[5]=rng.randint(1,8)
    if track_count==2 and instrument_count==2 and not multi_tables:
        track_start=m[0x14]+256*m[0x16]-0x4000
        m=m[:track_start]
    else:
        instruments=[bytes(m[0x18:0x2b]),bytes(m[0x2b:0x3e])]
        while len(instruments)<instrument_count:
            extra=make_case(rng,wide=True)[6:]
            instruments.extend((bytes(extra[0x18:0x2b]),bytes(extra[0x2b:0x3e])))
        instruments=instruments[:instrument_count]
        if multi_tables:
            expanded=[]
            for source in instruments:
                instrument=bytearray(source)
                length=rng.randint(2,7)
                instrument[0]=11+length
                instrument[1]=12+rng.randrange(length)
                instrument[2]=15+length
                instrument[3]=12+length
                instrument[13:13]=bytes(rng.randrange(256) for _ in range(length-1))
                expanded.append(instrument)
            instruments=expanded
        m=m[:16]
        track_table=0x4010+2*instrument_count
        instrument_start=track_table+2*track_count
        m[8:16]=struct.pack('<HHHH',0x4010,track_table,track_table+track_count,0)
        for instrument in instruments:
            m.extend(struct.pack('<H',instrument_start))
            instrument_start+=len(instrument)
        m.extend(bytes(2*track_count))
        m.extend(b''.join(instruments))
    tracks=[]
    for instrument in range(track_count):
        track=bytearray()
        row_offsets=[]
        for _ in range(rng.randint(2,10)):
            row_offsets.append(len(track))
            if rng.randrange(5)==0:
                track.extend((0x3f,rng.randint(1,8)))
            kind=rng.randrange(3)
            if kind==0:
                selected=rng.randrange(instrument_count) if switch_instruments else instrument%instrument_count
                track.extend(((rng.randrange(4)<<6)|rng.randrange(61),
                              (selected<<2)|rng.randrange(4)))
            elif kind==1:
                track.extend(((rng.randrange(4)<<6)|0x3d,rng.randrange(4)))
            else:
                if long_pauses and rng.randrange(2):
                    track.extend((0x3e,rng.choice((1,3,4,16,63,127,255))))
                else:
                    track.append((rng.randint(1,3)<<6)|0x3e)
        if track_jumps and rng.randrange(2):
            track.extend((0xbf,rng.choice(row_offsets)))
        else:
            track.append(0xff)
        tracks.append(track)
    addresses=[]
    for track in tracks:
        addresses.append(0x4000+len(m))
        m.extend(track)
    table=0x10+2*instrument_count
    m[table:table+2*track_count]=bytes([address&255 for address in addresses]+
                                       [address>>8 for address in addresses])
    sequence=0x4000+len(m)
    m[14:16]=struct.pack('<H',sequence)
    for _ in range(3):
        line=[rng.choice(tuple(range(track_count))+(255,)) for _ in range(8)]
        if all(v==255 for v in line):
            line[0]=0
        m.extend(line)
    target=rng.randrange(3)
    m.extend((0xfe,target,(sequence+target*8)&255,(sequence+target*8)>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--cases',type=int,default=100)
    p.add_argument('--start-case',type=int,default=0,help='skip earlier generated cases while retaining the random sequence')
    p.add_argument('--frames',type=int,default=150)
    p.add_argument('--seed',type=int,default=20261228)
    p.add_argument('--tracks',type=int,default=2,choices=range(2,9),help='number of independently generated tracks')
    p.add_argument('--track-jumps',action='store_true',help='include backward jumps within tracks')
    p.add_argument('--instruments',type=int,default=2,choices=range(2,9),help='number of independently generated instruments')
    p.add_argument('--switch-instruments',action='store_true',help='vary instruments within each track')
    p.add_argument('--long-pauses',action='store_true',help='include extended pauses and long pattern lengths')
    p.add_argument('--multi-tables',action='store_true',help='give each instrument a longer independent table')
    a=p.parse_args()
    if not 1<=a.cases<=10000 or not 0<=a.start_case<a.cases or not 1<=a.frames<=1000:
        p.error('invalid case or frame count')
    rng=random.Random(a.seed)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-patterns-') as tmp:
        rmt=Path(tmp)/'module.rmt'; sap_path=Path(tmp)/'module.sap'
        rmt.write_bytes(fixture(1,0,1,0,1,False))
        subprocess.run([str(a.asapscan.with_name('asapconv').resolve()),'-o',str(sap_path),str(rmt)],check=True,capture_output=True)
        sap=sap_path.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            raise RuntimeError('reference SAP must contain one module segment')
        start,end=matches[0]
        for case in range(a.cases):
            data=generated(rng,a.tracks,a.track_jumps,a.instruments,a.switch_instruments,a.long_pauses,a.multi_tables)
            if case<a.start_case:
                continue
            rmt.write_bytes(data)
            header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',sap[:start])
            if n!=1 or header.count(b'TYPE B\r\n')!=1 or b'FASTPLAY ' in header:
                raise RuntimeError('unexpected SAP header')
            header=header.replace(b'TYPE B\r\n',b'TYPE B\r\nFASTPLAY '+str(312//data[12]).encode()+b'\r\n',1)
            sap_path.write_bytes(header+data[2:]+sap[end:])
            ref=read_reference(a.asapscan.resolve(),sap_path,a.frames)
            run=subprocess.run([str(a.dump.resolve()),str(rmt),str(a.frames)],check=True,capture_output=True,text=True)
            got=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
            if len(got)!=a.frames:
                raise RuntimeError('incorrect trace length')
            for frame,(left,right) in enumerate(zip(got,ref)):
                if left!=right:
                    raise RuntimeError(f'seed={a.seed} case={case} frame={frame} data={data.hex()} Sauti={left} ASAP={right}')
    count=a.cases-a.start_case
    print(f'PASS: {count} randomized pattern cases, {count*a.frames} register rows')


if __name__=='__main__':
    main()
