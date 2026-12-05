#!/usr/bin/env python3
"""Compare a supplied mono RMT driver's filter and channel interactions."""
import argparse
import random
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_polyphonic_effects import retrigger_fixture


def make_case(rng, wide=False, commands=False, full_range=False, instrument_audctl=False, all_distortions=False):
    data=bytearray(retrigger_fixture(1,switch=True))
    module=memoryview(data)[6:]
    module[3]=ord('4')
    sequence=int.from_bytes(module[14:16],'little')-0x4000
    for base in (0x18,0x2b):
        for offset in (14,17):
            if commands:
                distortions=(0,2,4,6,8,10,12,14) if all_distortions else (6,10,14)
                module[base+offset]=(rng.randrange(8)<<4)|rng.choice(distortions)|rng.choice((0,0x80))|rng.randrange(2)
            else:
                module[base+offset]=rng.choice((6,10,14,0x86,0x8e,0x16,0x1e,0x26,0x2e))
        if wide:
            module[base+4]=rng.randrange(256) if full_range else rng.choice((0,1,0x40,0x80,0xc0))
            if instrument_audctl:
                module[base+5]=rng.randrange(256)
                module[base+7]=rng.randrange(16)<<4
            module[base+6]=rng.randrange(256) if full_range else rng.choice((0,1,0x18,0x80))
            module[base+8]=rng.randrange(256) if full_range else rng.choice((0,1,4,16))
            module[base+9]=rng.randrange(4)
            module[base+10]=rng.randrange(256) if full_range else rng.choice((0,1,255))
            module[base+12]=rng.randrange(256) if full_range else rng.choice((0,1,2,254,255))
            for offset in (13,16):
                module[base+offset]=rng.randrange(256) if full_range else rng.choice((0x55,0xaa,0xff))
                module[base+offset+2]=rng.randrange(256) if full_range else rng.choice((0,1,2,17,128,255))
    if wide:
        for offset in (0x3e,0x42,0x46,0x4a):
            module[offset]=0xc0|rng.randrange(61)
    tracks=[rng.choice((0,1,255)) for _ in range(4)]
    if all(track==255 for track in tracks):
        tracks[0]=0
    module.release()
    data=data[:6+sequence]+bytes(tracks)+bytes((0xfe,0,sequence&255,0x40))
    data[4:6]=struct.pack('<H',0x4000+len(data)-7)
    return data


def expand_tables(data, rng, full_range=False):
    """Expand both mono instruments and relocate tracks and sequence."""
    data=bytearray(data)
    lengths=[rng.randint(2,5) for _ in range(2)]
    loops=[rng.randrange(length) for length in lengths]
    values=[[rng.randrange(256) if full_range else rng.choice((0,1,2,254,255))
             for _ in range(length)] for length in lengths]
    extras=[length-1 for length in lengths]
    data[6+0x2b+13:6+0x2b+13]=bytes(values[1][1:])
    data[6+0x18+13:6+0x18+13]=bytes(values[0][1:])
    module=memoryview(data)[6:]
    for index,base in enumerate((0x18,0x2b+extras[0])):
        module[base]=12+extras[index]
        module[base+1]=12+loops[index]
        module[base+2]=16+extras[index]
        module[base+3]=13+extras[index]
        module[base+4]=(module[base+4]&0xc0)|rng.choice((0,1,2,4))
        module[base+12]=values[index][0]
    module[0x12:0x14]=struct.pack('<H',0x402b+extras[0])
    for offset in (0x14,0x15):
        module[offset]+=sum(extras)
    sequence=int.from_bytes(module[14:16],'little')+sum(extras)
    module[14:16]=struct.pack('<H',sequence)
    offset=sequence-0x4000
    module[offset+6:offset+8]=struct.pack('<H',sequence)
    module.release()
    data[4:6]=struct.pack('<H',0x4000+len(data)-7)
    return data


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference_sap',type=Path)
    parser.add_argument('tuning',type=Path,help='locally measured diagnostic tuning profile')
    parser.add_argument('dump',type=Path)
    parser.add_argument('asapscan',type=Path)
    parser.add_argument('--cases',type=int,default=200)
    parser.add_argument('--start-case',type=int,default=0,help='skip earlier generated cases while retaining the random sequence')
    parser.add_argument('--frames',type=int,default=150)
    parser.add_argument('--seed',type=int,default=92113)
    parser.add_argument('--wide',action='store_true',help='vary notes, envelopes, tables and effect parameters')
    parser.add_argument('--full-range',action='store_true',help='vary instrument parameters across their full byte range (requires --wide)')
    parser.add_argument('--commands',action='store_true',help='vary all instrument commands and portamento')
    parser.add_argument('--all-distortions',action='store_true',help='vary all eight distortions (requires --commands)')
    parser.add_argument('--tables',action='store_true',help='use multi-entry instrument tables with varying loops')
    parser.add_argument('--instrument-audctl',action='store_true',help='vary manual AUDCTL and two-tone instrument settings (requires --wide)')
    parser.add_argument('--low-unmodulated',type=lambda x:int(x,0),default=0)
    parser.add_argument('--low-invalid-direct',help='mask and eight hexadecimal divider bytes')
    parser.add_argument('--fast-distortions',type=lambda x:int(x,0),default=0)
    parser.add_argument('--filter-odd',type=lambda x:int(x,0),default=0)
    parser.add_argument('--preserve-filter-voice',action='store_true')
    args=parser.parse_args()
    if args.full_range and not args.wide:
        parser.error('--full-range requires --wide')
    if args.instrument_audctl and not args.wide:
        parser.error('--instrument-audctl requires --wide')
    if args.all_distortions and not args.commands:
        parser.error('--all-distortions requires --commands')
    if not 1<=args.cases<=10000 or not 0<=args.start_case<=10000 or not 1<=args.frames<=15000 or not 0<=args.low_unmodulated<=255 or not 0<=args.filter_odd<=255 or not 0<=args.fast_distortions<=255:
        parser.error('invalid case, frame or mask value')
    if args.low_invalid_direct is not None:
        try:
            if len(args.low_invalid_direct)!=18 or len(bytes.fromhex(args.low_invalid_direct))!=9:
                raise ValueError
        except ValueError:
            parser.error('low-invalid-direct must contain exactly 18 hex characters')
    sap=args.reference_sap.read_bytes()
    matches=[(start,end) for address,start,end in segments(sap) if address==0x4000]
    if len(matches)!=1:
        parser.error('reference SAP must contain one RMT segment at $4000')
    start,end=matches[0]
    rng=random.Random(args.seed)
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-variant-filters-') as tmp:
        module=Path(tmp)/'song.rmt'; reference=Path(tmp)/'song.sap'
        for case in range(args.start_case+args.cases):
            data=make_case(rng,args.wide,args.commands,args.full_range,args.instrument_audctl,args.all_distortions)
            if args.tables: data=expand_tables(data,rng,args.full_range)
            if case<args.start_case: continue
            module.write_bytes(data); reference.write_bytes(sap[:start]+data[2:]+sap[end:])
            expected=read_reference(args.asapscan.resolve(),reference,args.frames)
            command=[str(args.dump.resolve()),str(module),str(args.frames),'--tuning',str(args.tuning.resolve()),
                     '--fast-distortions',str(args.fast_distortions),'--low-unmodulated',str(args.low_unmodulated),'--filter-odd',str(args.filter_odd)]
            if args.preserve_filter_voice: command.append('--preserve-filter-voice')
            if args.low_invalid_direct is not None: command.extend(('--low-invalid-direct',args.low_invalid_direct))
            run=subprocess.run(command,capture_output=True,text=True)
            actual=[[int(value,16) for value in line.split()[1:]] for line in run.stdout.splitlines()]
            if run.returncode or len(actual)!=args.frames:
                raise RuntimeError(f'case={case} failed: {run.stderr}')
            for frame,(left,right) in enumerate(zip(actual,expected)):
                if left!=right:
                    raise RuntimeError(f'seed={args.seed} case={case} frame={frame} Sauti={left} ASAP={right}')
    print(f'PASS: {args.cases} multivoice filter cases, {args.cases*args.frames} register rows')


if __name__=='__main__':
    main()
