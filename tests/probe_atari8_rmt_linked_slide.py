#!/usr/bin/env python3
"""Compare slide behavior while a joined bass borrows its adjacent voice."""
import argparse
import re
import struct
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_two_tone import reference_states


def note(number,instrument,volume):
    return bytes((((volume&3)<<6)|number,(instrument<<2)|(volume>>2)))


def fixture(slide,volume,hold,pair,speed,dac=False,modern=False,delay=0,alternating=False,alternate_audctl=False,alternate_two_tone=False,low_retrigger=False):
    m=bytearray(b'RMT8'+bytes((64,1,speed,1))+bytes(8))
    m[8:14]=struct.pack('<HHH',0x4010,0x4014,0x4016)
    m.extend(bytes(8))
    def instrument(slide,distortion,parameter=0):
        return bytes((12,12,16,13,0,0,slide,0,0,0,0,0,0,
                      0xff,distortion,parameter,0xff,distortion,parameter))
    ins0=0x4000+len(m)
    low=bytearray(instrument(slide,0x7a if dac else 10,(0xff if modern else 0x80) if dac else 0))
    if alternating:
        low[13:19]=bytes((0xff,0x1a,20,0x55,0x1a,100))
    if alternate_audctl:
        low[13:19]=bytes((0xff,0x7a,0x80,0xff,0x7a,0))
    if alternate_two_tone:
        low[13:19]=bytes((0xff,0x7a,0xfe,0xff,0x7a,0xfd))
    m.extend(low)
    ins1=0x4000+len(m); m.extend(instrument(0,6))
    m[0x10:0x14]=struct.pack('<HH',ins0,ins1)
    track0=0x4000+len(m); m.extend(note(24,0,volume))
    if low_retrigger: m.extend(bytes((0x3e,2))+note(28,0,volume)+bytes((0x3e,60)))
    else: m.extend((0x3e,63))
    track1=0x4000+len(m)
    if delay: m.extend((0x3e,delay))
    m.extend(note(12,1,15)+bytes((0x3e,hold,0x3d,0,0x3e,60-hold-delay)))
    m[0x14:0x18]=bytes((track0&255,track1&255,track0>>8,track1>>8))
    sequence=0x4000+len(m); m[14:16]=struct.pack('<H',sequence)
    line=[255]*8
    for chip in (0,4): line[chip+pair]=0; line[chip+pair+1]=1
    m.extend(line); m.extend((0xfe,0,sequence&255,sequence>>8))
    return b'\xff\xff'+struct.pack('<HH',0x4000,0x4000+len(m)-1)+m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('dump',type=Path); p.add_argument('asapscan',type=Path)
    p.add_argument('reference_sap',type=Path)
    p.add_argument('--profile',choices=('hold','continue'),required=True)
    p.add_argument('--speed',type=int,choices=(1,2,3,4),default=1)
    p.add_argument('--low-dac',action='store_true',help='make the borrowed channel volume-only')
    p.add_argument('--start-delay',type=int,choices=range(16),default=0)
    p.add_argument('--alternating-envelope',action='store_true',help='vary volume and direct frequency on each envelope step')
    p.add_argument('--alternating-audctl',action='store_true',help='vary the borrowed voice AUDCTL')
    p.add_argument('--audctl-a',type=lambda x:int(x,0),choices=range(0xfc),default=0x80)
    p.add_argument('--audctl-b',type=lambda x:int(x,0),choices=range(0xfc),default=0)
    p.add_argument('--alternating-two-tone',action='store_true',help='alternate the borrowed voice two-tone commands')
    p.add_argument('--low-retrigger',action='store_true',help='retrigger the lower voice during the borrow')
    p.add_argument('--low-filter',action='store_true',help='enable the lower voice automatic filter')
    p.add_argument('--high-filter',action='store_true',help='enable the joined voice automatic filter')
    a=p.parse_args()
    if a.low_dac and a.alternating_envelope: p.error('choose DAC or alternating envelope')
    if a.alternating_audctl and (a.profile!='hold' or a.low_dac or a.alternating_envelope):
        p.error('alternating AUDCTL requires hold profile without other envelope modes')
    if a.alternating_two_tone and (a.profile!='hold' or a.low_dac or a.alternating_envelope or a.alternating_audctl):
        p.error('alternating two-tone requires hold profile without other envelope modes')
    sap=a.reference_sap.read_bytes(); head=sap[:sap.index(b'\xff\xff')]
    if not re.search(rb'(?m)^FASTPLAY 78\r?$',head): p.error('expected FASTPLAY 78 reference SAP')
    sap=sap.replace(b'FASTPLAY 78',f'FASTPLAY {312//a.speed}'.encode(),1)
    matches=[(i,j) for address,i,j in segments(sap) if address==0x4000]
    if len(matches)!=1: p.error('reference needs one segment at $4000')
    start,end=matches[0]; cases=0; samples=0
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-linked-slide-') as tmp:
        path=Path(tmp)/'fixture.rmt'; ref=Path(tmp)/'reference.sap'
        for pair in (0,2):
            for slide in (0,0x10,0x40,0x80,0xff):
                for volume in (1,5,10,15):
                    for hold in (1,3,7,10,15):
                        data=fixture(slide,volume,hold,pair,a.speed,a.low_dac,a.profile=='hold',a.start_delay,a.alternating_envelope,a.alternating_audctl,a.alternating_two_tone,a.low_retrigger)
                        if a.alternating_audctl:
                            data=bytearray(data); data[6+0x18+15]=a.audctl_a; data[6+0x18+18]=a.audctl_b
                        if a.low_filter:
                            data=bytearray(data); data[6+0x18+14]|=0x80; data[6+0x18+17]|=0x80
                        if a.high_filter:
                            ins1=int.from_bytes(data[6+0x12:6+0x14],'little')-0x4000
                            data=bytearray(data); data[6+ins1+14]|=0x80; data[6+ins1+17]|=0x80
                        path.write_bytes(data); ref.write_bytes(sap[:start]+data[2:]+sap[end:])
                        frames=40
                        expected=read_reference(a.asapscan.resolve(),ref,frames)
                        cmd=[str(a.dump.resolve()),str(path),str(frames)]
                        if a.profile=='hold': cmd.append('--hold-linked-voice')
                        if a.low_dac and a.profile=='hold': cmd.extend(('--command7-audctl','--mute-linked-dac'))
                        if a.alternating_audctl: cmd.append('--command7-audctl')
                        if a.alternating_two_tone: cmd.extend(('--command7-audctl','--skctl'))
                        if (a.low_filter or a.high_filter) and a.profile=='hold': cmd.append('--linked-filter-priority')
                        run=subprocess.run(cmd,check=True,capture_output=True,text=True)
                        actual=[[int(x,16) for x in row.split()[1:]] for row in run.stdout.splitlines()]
                        if len(actual)!=frames: raise RuntimeError('incomplete stereo trace')
                        if a.alternating_two_tone:
                            expected_skctl=reference_states(a.asapscan.resolve(),ref,frames,a.speed)
                            if [tuple(row[-2:]) for row in actual]!=expected_skctl:
                                observed=[tuple(row[-2:]) for row in actual]
                                differences=[(i,x,y) for i,(x,y) in enumerate(zip(observed,expected_skctl)) if x!=y]
                                raise RuntimeError(f'pair={pair} slide={slide:02x} volume={volume} hold={hold} speed={a.speed}: SKCTL mismatch {differences[:4]}')
                        for frame,(left,right) in enumerate(zip(actual,expected)):
                            for index in (pair*2+1,9+pair*2+1):
                                if left[index]!=right[index]:
                                    raise RuntimeError(f'pair={pair} slide={slide:02x} volume={volume} hold={hold} speed={a.speed} frame={frame} reg={index}: Sauti={left[index]:02x} ASAP={right[index]:02x}')
                                chip=index//9
                                linked_mask=0x10 if pair==0 else 0x08
                                if a.low_filter or a.high_filter:
                                    for extra in (chip*9+8,chip*9+5):
                                        if left[extra]!=right[extra]:
                                            raise RuntimeError(f'pair={pair} slide={slide:02x} volume={volume} hold={hold} speed={a.speed} frame={frame} reg={extra}: Sauti={left[extra]:02x} ASAP={right[extra]:02x}')
                                if a.alternating_audctl and left[chip*9+8]!=right[chip*9+8]:
                                    raise RuntimeError(f'pair={pair} slide={slide:02x} volume={volume} hold={hold} speed={a.speed} frame={frame} AUDCTL: Sauti={left[chip*9+8]:02x} ASAP={right[chip*9+8]:02x}')
                                if a.alternating_envelope and not (right[chip*9+8]&linked_mask) and left[index-1]!=right[index-1]:
                                    raise RuntimeError(f'pair={pair} slide={slide:02x} volume={volume} hold={hold} speed={a.speed} frame={frame} frequency: Sauti={left[index-1]:02x} ASAP={right[index-1]:02x}')
                                samples+=1
                        cases+=1
    print(f'PASS: {cases} linked-slide stereo cases, {samples} volume samples')


if __name__=='__main__':
    main()
