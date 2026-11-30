#!/usr/bin/env python3
"""Compare tempo commands adjacent to early pattern ends with local ASAP."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_filters import fixture as stereo_fixture


def fixture(original, engine_speed, first_channel, tempo, end_first=False, active=False, active_note=False, chain=False, stereo=False, replacement=None):
    module=bytearray(original[6:6+16])
    if stereo:
        module[3]=ord('8')
    module[4:7]=bytes((8,3,engine_speed))
    instrument=bytes(original[6+0x14:6+0x27])
    tracks=[bytes((0x3f,tempo,0xd8,3,0x3e,7)),bytes((0xff,)),
            bytes((0xde,3,0x7e,0xd2,3,0x3e,5))]
    if active:
        tracks[0]=bytes((0xd8,3,0x3f,tempo,0x1e if active_note else 0x7d,3 if active_note else 0,0x3e,6))
        tracks[1]=bytes((0xd2,3,0xff))
    if replacement:
        tracks.append(bytes((0xbd,0,0x3e,7)) if replacement=='volume' else bytes((0x12,2,0x3e,7)))
    inst_addr=0x4000+16+2+2*len(tracks)
    track_addr=inst_addr+len(instrument)
    addresses=[]
    for track in tracks:
        addresses.append(track_addr)
        track_addr+=len(track)
    sequence=track_addr
    module[8:16]=struct.pack('<HHHH',0x4010,0x4012,0x4012+len(tracks),sequence)
    module+=struct.pack('<H',inst_addr)
    module+=bytes(address&255 for address in addresses)
    module+=bytes(address>>8 for address in addresses)
    module+=instrument+b''.join(tracks)
    channels=8 if stereo else 4
    first=[255]*channels
    first[first_channel]=1 if end_first else 0
    first[first_channel+1]=0 if end_first else 1
    second=[255]*channels
    second[0]=2
    if replacement:
        second[first_channel+(1 if end_first else 0)]=3
    target=sequence+channels*(2 if chain else 1)
    module+=bytes(first+(first if chain else [])+second+[0xfe,2 if chain else 1,target&255,target>>8])
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(module)-1)+module


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('fixture',type=Path)
    p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path)
    p.add_argument('--frames',type=int,default=80)
    p.add_argument('--active',action='store_true',help='end a pattern after a sounding row and a volume change')
    p.add_argument('--active-note',action='store_true',help='replace the volume change with a new note')
    p.add_argument('--chain',action='store_true',help='include a second consecutive early-ending pattern')
    p.add_argument('--stereo',action='store_true',help='probe adjacent voices on both POKEYs')
    p.add_argument('--replacement',choices=('volume','note'),help='replace pending event in next pattern')
    args=p.parse_args()
    original=args.fixture.read_bytes()
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-early-end-') as tmp:
        rmt=Path(tmp)/'module.rmt'; sap_path=Path(tmp)/'module.sap'
        rmt.write_bytes(stereo_fixture(1,0,1,0,1,False) if args.stereo else original)
        subprocess.run([str(args.asapscan.with_name('asapconv').resolve()),'-o',str(sap_path),str(rmt)],check=True,capture_output=True)
        sap=sap_path.read_bytes()
        matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
        if len(matches)!=1:
            raise RuntimeError('reference SAP must contain one RMT segment')
        start,end=matches[0]
        count=0
        for engine in range(1,5):
            for channel in range(7 if args.stereo else 3):
                for tempo in (1,2,5,0):
                  for end_first in (False,True):
                    data=fixture(original,engine,channel,tempo,end_first,args.active or args.active_note,args.active_note,args.chain,args.stereo,args.replacement)
                    rmt.write_bytes(data)
                    header,n=re.subn(rb'(?m)^TIME [^\r\n]*',b'TIME 05:00',sap[:start])
                    if n!=1 or header.count(b'TYPE B\r\n')!=1 or b'FASTPLAY ' in header:
                        raise RuntimeError('unexpected SAP header')
                    header=header.replace(b'TYPE B\r\n',b'TYPE B\r\nFASTPLAY '+str(312//engine).encode()+b'\r\n',1)
                    sap_path.write_bytes(header+data[2:]+sap[end:])
                    ref=read_reference(args.asapscan.resolve(),sap_path,args.frames)
                    run=subprocess.run([str(args.dump.resolve()),str(rmt),str(args.frames)],check=True,capture_output=True,text=True)
                    got=[[int(x,16) for x in line.split()[1:]] for line in run.stdout.splitlines()]
                    if len(got)!=args.frames:
                        raise RuntimeError('incorrect trace length')
                    for frame,(a,b) in enumerate(zip(got,ref)):
                        if a!=b:
                            raise RuntimeError(f'engine={engine} channel={channel} tempo={tempo} end_first={end_first} frame={frame} Sauti={a} ASAP={b}')
                    count+=1
    print(f'PASS: {count} early-end cases, {count*args.frames} register rows (active={args.active}, active_note={args.active_note}, chain={args.chain}, stereo={args.stereo})')


if __name__=='__main__':
    main()
