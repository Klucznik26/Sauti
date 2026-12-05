#!/usr/bin/env python3
"""Compare RMT command-7 two-tone state against a local stereo SAP driver."""
import argparse
import re
import random
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_polyphonic_effects import retrigger_fixture
from probe_atari8_rmt_stereo_filters import fixture
from probe_atari8_rmt_write_timing import direct_write


def reference_states(executable,path,frames,speed):
    proc=subprocess.Popen([str(executable),'-c',str(path)],stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE,text=True)
    writes={0xd20f:[],0xd21f:[]}
    try:
        for line in proc.stdout:
            event=direct_write(line)
            if event and event[2] in writes:
                writes[event[2]].append(event[3])
                if all(len(values)>=frames*speed+1 for values in writes.values()):
                    break
    finally:
        proc.stdout.close()
        if proc.poll() is None:
            proc.terminate()
        proc.wait()
        error=proc.stderr.read(); proc.stderr.close()
    if any(len(values)<frames*speed+1 or values[0]!=3 for values in writes.values()):
        raise RuntimeError(f'incomplete initial SKCTL trace: {writes} {error}')
    return [(writes[0xd20f][(i+1)*speed],writes[0xd21f][(i+1)*speed]) for i in range(frames)]


def random_fixture(rng,switch):
    m=bytearray(retrigger_fixture(1,switch=True) if switch else fixture(1,0,1,0,1,False))
    for offset in (0x26,0x29,0x39,0x3c):
        mode=rng.randrange(5)
        m[6+offset]=0x7a if mode else 0x0a
        m[6+offset+1]=rng.choice((0xfc,0xfd,0xfe,0xff,0x00,0x80)) if mode else 0
    sequence=int.from_bytes(m[20:22],'little')-0x4000
    m[6+sequence:6+sequence+8]=bytes(rng.choice((0,1,0xff)) for _ in range(8))
    if all(track==0xff for track in m[6+sequence:6+sequence+8]):
        m[6+sequence]=0
    return m


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('fixture',type=Path)
    parser.add_argument('dump',type=Path)
    parser.add_argument('asapscan',type=Path)
    parser.add_argument('reference_sap',type=Path)
    parser.add_argument('--random',type=int,default=0,help='add seeded multi-voice fixtures')
    parser.add_argument('--seed',type=int,default=20261201)
    parser.add_argument('--switch',action='store_true',help='include track volume and instrument changes')
    parser.add_argument('--frames',type=int,help='video frames per fixture')
    parser.add_argument('--random-only',action='store_true',help='skip the fixed fixture matrix')
    parser.add_argument('--speed',type=int,choices=(1,2,3,4),default=1)
    args=parser.parse_args()
    if not 0<=args.random<=10000:
        parser.error('random must be 0..10000')
    if args.random_only and not args.random:
        parser.error('--random-only requires --random')
    if args.switch and not args.random:
        parser.error('--switch requires --random')
    if args.frames is not None and not 1<=args.frames<=1000:
        parser.error('frames must be 1..1000')
    base=args.fixture.read_bytes(); sap=args.reference_sap.read_bytes()
    if len(base)!=6+0x37 or base[6:10]!=b'RMT8':
        parser.error('expected stereo RMT player fixture')
    head=sap[:sap.index(b'\xff\xff')]
    if not re.search(rb'(?m)^FASTPLAY 78\r?$',head):
        parser.error('expected FASTPLAY 78 SAP')
    sap=sap.replace(b'FASTPLAY 78',f'FASTPLAY {312//args.speed}'.encode(),1)
    matches=[(i,j) for address,i,j in segments(sap) if address==0x4000]
    if len(matches)!=1:
        parser.error('reference needs one segment at $4000')
    start,end=matches[0]; cases=[]
    for ch in range(8):
        for volume in (0,15):
            for second in (0xfd,0xfc,0xff):
                m=bytearray(base); m[6+0x27]=((volume&3)<<6)|24; m[6+0x28]=volume>>2
                m[6+0x22]=m[6+0x25]=0x7a
                m[6+0x23]=0xfe; m[6+0x26]=second
                m[6+0x2b:6+0x33]=bytes([255]*8); m[6+0x2b+ch]=0
                cases.append((f'channel={ch} volume={volume} second={second:02x}',m))
    for left,right in ((0xfe,0xfd),(0xfd,0xfe)):
        m=bytearray(fixture(1,0,1,0,1,False))
        for offset in (0x26,0x29): m[6+offset]=0x7a; m[6+offset+1]=left
        for offset in (0x39,0x3c): m[6+offset]=0x7a; m[6+offset+1]=right
        cases.append((f'priority={left:02x}/{right:02x}',m))
    if args.random_only:
        cases.clear()
    rng=random.Random(args.seed)
    for number in range(args.random):
        cases.append((f'seed={args.seed} random={number}',random_fixture(rng,args.switch)))
    frames=args.frames if args.frames is not None else (32 if args.switch else 6)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-two-tone-') as tmp:
        path=Path(tmp)/'fixture.rmt'; ref=Path(tmp)/'reference.sap'
        for label,module in cases:
            module[12]=args.speed
            path.write_bytes(module); ref.write_bytes(sap[:start]+module[2:]+sap[end:])
            expected=reference_states(args.asapscan.resolve(),ref,frames,args.speed)
            expected_audctl=[(row[8],row[17]) for row in read_reference(args.asapscan.resolve(),ref,frames)]
            result=subprocess.run([str(args.dump.resolve()),str(path),str(frames),
                                   '--command7-audctl','--skctl'],
                                  capture_output=True,text=True,check=True)
            rows=[line.split() for line in result.stdout.splitlines()]
            if len(rows)!=frames or any(len(row)!=21 for row in rows):
                raise RuntimeError(f'{label}: incomplete stereo trace')
            actual=[tuple(int(x,16) for x in row[-2:]) for row in rows]
            if actual!=expected:
                raise RuntimeError(f'{label}: Sauti={actual} ASAP={expected}')
            actual_audctl=[(int(row[9],16),int(row[18],16)) for row in rows]
            if actual_audctl!=expected_audctl:
                raise RuntimeError(f'{label}: AUDCTL Sauti={actual_audctl} ASAP={expected_audctl}')
    print(f'PASS: {len(cases)} stereo two-tone cases, {len(cases)*frames} SKCTL/AUDCTL pairs')


if __name__=='__main__':
    main()
