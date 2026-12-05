#!/usr/bin/env python3
"""Compare generated RMT two-tone PCM with a locally supplied SAP player."""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

from probe_atari8_rmt_driver_tuning import read_reference, segments
from probe_atari8_rmt_stereo_filters import fixture
from probe_atari8_rmt_two_tone import reference_states


def two_tone_fixture(note1,note2,enabled):
    m=bytearray(fixture(1,0,1,0,1,False))
    # The second timer runs silently and modulates the first; right POKEY is silent.
    m[6+0x46:6+0x4e]=bytes((0,1,255,255,255,255,255,255))
    m[6+0x3e]=0xc0|note1; m[6+0x3f]=3
    m[6+0x42]=note2; m[6+0x43]=4
    for offset in (0x26,0x29):
        m[6+offset]=0x7a; m[6+offset+1]=0xfe if enabled else 0xfd
    for offset in (0x39,0x3c):
        m[6+offset]=0x0a; m[6+offset+1]=0
    return m


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('renderer',type=Path); p.add_argument('dump',type=Path)
    p.add_argument('asapscan',type=Path); p.add_argument('reference_sap',type=Path)
    p.add_argument('--seconds',type=int,default=3)
    p.add_argument('--diagnostic-clock',type=int)
    p.add_argument('--diagnostic-delay',type=int,default=0)
    a=p.parse_args()
    if not 1<=a.seconds<=120:
        p.error('seconds must be 1..120')
    sap=a.reference_sap.read_bytes()
    head=sap[:sap.index(b'\xff\xff')]
    if not re.search(rb'(?m)^FASTPLAY 78\r?$',head):
        p.error('expected FASTPLAY 78 reference SAP')
    sap=sap.replace(b'FASTPLAY 78',b'FASTPLAY 312',1)
    matches=[(i,j) for address,i,j in segments(sap) if address==0x4000]
    if len(matches)!=1:
        p.error('reference needs one segment at $4000')
    start,end=matches[0]
    compare=Path(__file__).with_name('compare_atari8_rmt_pcm.py')
    with tempfile.TemporaryDirectory(prefix='sauti-rmt-two-tone-pcm-') as tmp:
        rmt=Path(tmp)/'fixture.rmt'; ref=Path(tmp)/'reference.sap'
        for note1,note2,enabled in ((28,26,True),(32,28,True),(26,28,True),(28,26,False)):
            module=two_tone_fixture(note1,note2,enabled)
            rmt.write_bytes(module); ref.write_bytes(sap[:start]+module[2:]+sap[end:])
            frames=20
            expected=read_reference(a.asapscan.resolve(),ref,frames)
            states=reference_states(a.asapscan.resolve(),ref,frames,1)
            run=subprocess.run([str(a.dump.resolve()),str(rmt),str(frames),'--command7-audctl','--skctl'],
                               check=True,capture_output=True,text=True)
            rows=[row.split() for row in run.stdout.splitlines()]
            if len(rows)!=frames or any(len(row)!=21 for row in rows):
                raise RuntimeError('incomplete stereo register trace')
            for i,(row,reference,state) in enumerate(zip(rows,expected,states)):
                if [int(v,16) for v in row[1:19]]!=reference or tuple(int(v,16) for v in row[19:])!=state:
                    raise RuntimeError(f'note1={note1} note2={note2} enabled={enabled} frame={i}: register mismatch')
            cmd=['python3',str(compare),str(rmt),str(a.renderer.resolve()),str(a.asapscan.with_name('asapconv').resolve()),
                 '--seconds',str(a.seconds),'--reference',str(ref),'--command7-audctl','--tone-diagnostics']
            if a.diagnostic_clock is not None:
                cmd.extend(('--diagnostic-clock',str(a.diagnostic_clock)))
            if a.diagnostic_delay:
                cmd.extend(('--diagnostic-delay',str(a.diagnostic_delay)))
            print(f'notes={note1}/{note2} two-tone={enabled}',flush=True)
            subprocess.run(cmd,check=True)


if __name__=='__main__':
    main()
